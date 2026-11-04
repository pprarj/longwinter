#include "Runtime/Hud.h"

#include "Engine/Thermal/StageTable.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <exception>
#include <mutex>

#include <SpriteBatch.h>
#include <CommonStates.h>

#include "RE/R/Renderer.h"

#include <wrl/client.h>
#include <d3d11.h>

// The temperature bar (D131 route A, D132 shape, D144 switch). The DLL draws
// two rectangles with DirectXTK SpriteBatch from a hook on
// IDXGISwapChain::Present.
//
// Threads: Update/Reset/Install run on the game thread (the player tick);
// HookPresent runs on the render thread. The mutex covers the numbers the
// two share; the D3D resources are touched only by the render thread.
//
// Failure is silent by design: anything that goes wrong in the render path
// (no swapchain, a wrapped swapchain from ENB/ReShade/Community Shaders that
// refuses something, a DirectXTK exception) turns the bar off for the session
// and passes Present through untouched. The bar never takes the game down.

using namespace DirectX;
using Microsoft::WRL::ComPtr;

namespace Longwinter::Runtime::Hud
{
    namespace
    {
        struct HudState
        {
            float bodyTemp = 0.0f;
            float wetness = 0.0f;
            float marks[3] = { 0.0f, 0.0f, 0.0f };
            std::mutex mutex;
            bool has = false;
        };

        HudState& S()
        {
            static HudState s;
            return s;
        }

        // Render-thread only. Allocated once and never freed on purpose: at
        // process exit d3d11 may already be gone, and releasing COM objects
        // from a static destructor then is a crash on quit.
        struct DrawResources
        {
            ComPtr<ID3D11Device> device;
            std::unique_ptr<DirectX::SpriteBatch> batch;
            std::unique_ptr<DirectX::CommonStates> states;
            ComPtr<ID3D11ShaderResourceView> whiteTex;
            bool ready = false;
        };

        DrawResources& R()
        {
            static auto* r = new DrawResources();
            return *r;
        }

        // Set once on any render-path failure; the hook then only forwards.
        std::atomic<bool> g_failed{ false };

        bool g_installed = false;  // game thread
        bool g_hooked = false;     // game thread
        bool g_gaveUp = false;     // game thread
        int g_hookAttempts = 0;    // game thread
        constexpr int kMaxHookAttempts = 600;  // ticks; the swapchain exists long before

        using Present_t = HRESULT(WINAPI*)(REX::W32::IDXGISwapChain*, std::uint32_t, std::uint32_t);
        std::atomic<Present_t> g_origPresent{ nullptr };

        void FailOnce(const char* what)
        {
            if (!g_failed.exchange(true)) {
                spdlog::warn("HUD: {} - bar off for this session, Present passes through.", what);
            }
        }

        REX::W32::IDXGISwapChain* FindSwapChain()
        {
            auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
            if (!data) {
                return nullptr;
            }
            // main window = index 0
            return data->renderWindows[0].swapChain;
        }

        // What SpriteBatch::End changes on the context, saved before and put
        // back after, so the renderer's own state cache stays true.
        struct StateBackup
        {
            ComPtr<ID3D11BlendState> blend;
            float blendFactor[4]{};
            UINT sampleMask = 0;
            ComPtr<ID3D11DepthStencilState> depth;
            UINT stencilRef = 0;
            ComPtr<ID3D11RasterizerState> raster;
            ComPtr<ID3D11SamplerState> psSampler;
            ComPtr<ID3D11ShaderResourceView> psSrv;
            ComPtr<ID3D11VertexShader> vs;
            ComPtr<ID3D11PixelShader> ps;
            ComPtr<ID3D11Buffer> vsCb;
            ComPtr<ID3D11InputLayout> layout;
            D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
            ComPtr<ID3D11Buffer> vb;
            UINT vbStride = 0;
            UINT vbOffset = 0;
            ComPtr<ID3D11Buffer> ib;
            DXGI_FORMAT ibFormat = DXGI_FORMAT_UNKNOWN;
            UINT ibOffset = 0;

            void Save(ID3D11DeviceContext* ctx)
            {
                ctx->OMGetBlendState(blend.GetAddressOf(), blendFactor, &sampleMask);
                ctx->OMGetDepthStencilState(depth.GetAddressOf(), &stencilRef);
                ctx->RSGetState(raster.GetAddressOf());
                ctx->PSGetSamplers(0, 1, psSampler.GetAddressOf());
                ctx->PSGetShaderResources(0, 1, psSrv.GetAddressOf());
                ctx->VSGetShader(vs.GetAddressOf(), nullptr, nullptr);
                ctx->PSGetShader(ps.GetAddressOf(), nullptr, nullptr);
                ctx->VSGetConstantBuffers(0, 1, vsCb.GetAddressOf());
                ctx->IAGetInputLayout(layout.GetAddressOf());
                ctx->IAGetPrimitiveTopology(&topology);
                ctx->IAGetVertexBuffers(0, 1, vb.GetAddressOf(), &vbStride, &vbOffset);
                ctx->IAGetIndexBuffer(ib.GetAddressOf(), &ibFormat, &ibOffset);
            }

            void Restore(ID3D11DeviceContext* ctx)
            {
                ctx->OMSetBlendState(blend.Get(), blendFactor, sampleMask);
                ctx->OMSetDepthStencilState(depth.Get(), stencilRef);
                ctx->RSSetState(raster.Get());
                ID3D11SamplerState* sampler = psSampler.Get();
                ctx->PSSetSamplers(0, 1, &sampler);
                ID3D11ShaderResourceView* srv = psSrv.Get();
                ctx->PSSetShaderResources(0, 1, &srv);
                ctx->VSSetShader(vs.Get(), nullptr, 0);
                ctx->PSSetShader(ps.Get(), nullptr, 0);
                ID3D11Buffer* cb = vsCb.Get();
                ctx->VSSetConstantBuffers(0, 1, &cb);
                ctx->IASetInputLayout(layout.Get());
                ctx->IASetPrimitiveTopology(topology);
                ID3D11Buffer* vbuf = vb.Get();
                ctx->IASetVertexBuffers(0, 1, &vbuf, &vbStride, &vbOffset);
                ctx->IASetIndexBuffer(ib.Get(), ibFormat, ibOffset);
            }
        };

        bool EnsureResources(ID3D11Device* dev, ID3D11DeviceContext* ctx)
        {
            auto& res = R();
            if (res.ready && res.device.Get() == dev) {
                return true;
            }
            // First frame, or the device changed under us: rebuild.
            res.batch.reset();
            res.states.reset();
            res.whiteTex.Reset();
            res.ready = false;
            res.device = dev;

            res.states = std::make_unique<DirectX::CommonStates>(dev);  // throws on failure
            res.batch = std::make_unique<DirectX::SpriteBatch>(ctx);    // throws on failure

            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = 1;
            desc.Height = 1;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            const std::uint32_t white = 0xFFFFFFFFu;
            D3D11_SUBRESOURCE_DATA init{};
            init.pSysMem = &white;
            init.SysMemPitch = 4;
            ComPtr<ID3D11Texture2D> tex;
            if (FAILED(dev->CreateTexture2D(&desc, &init, tex.GetAddressOf()))) {
                FailOnce("CreateTexture2D failed");
                return false;
            }
            D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
            srvDesc.Format = desc.Format;
            srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Texture2D.MipLevels = 1;
            if (FAILED(dev->CreateShaderResourceView(tex.Get(), &srvDesc, res.whiteTex.GetAddressOf()))) {
                FailOnce("CreateShaderResourceView failed");
                return false;
            }
            res.ready = true;
            spdlog::info("HUD: draw resources ready.");
            return true;
        }

        // D132: one bar, neutral centre, cold grows blue to the left, heat
        // grows orange to the right; wetness is a thin bar underneath.
        void DrawBar(ID3D11DeviceContext* ctx, float bodyTemp, float wetness, const float (&marks)[3])
        {
            auto& res = R();
            D3D11_VIEWPORT vp{};
            UINT nvp = 1;
            ctx->RSGetViewports(&nvp, &vp);
            const float W = (nvp > 0 && vp.Width > 0.0f) ? vp.Width : 1920.0f;

            const float barW = 300.0f;
            const float barH = 14.0f;
            const float wetH = 6.0f;
            const float gap = 4.0f;
            const float cx = W * 0.5f;
            const float y = 40.0f;
            const float x0 = cx - barW * 0.5f;

            res.batch->Begin(DirectX::SpriteSortMode_Deferred, res.states->NonPremultiplied());

            auto drawRect = [&](float x, float yy, float w, float h, DirectX::XMVECTOR col) {
                if (w <= 0 || h <= 0) {
                    return;
                }
                RECT r{ static_cast<LONG>(x), static_cast<LONG>(yy), static_cast<LONG>(x + w), static_cast<LONG>(yy + h) };
                res.batch->Draw(res.whiteTex.Get(), r, col);
            };

            // backgrounds
            drawRect(x0, y, barW, barH, DirectX::XMVectorSet(0.12f, 0.12f, 0.12f, 0.78f));
            drawRect(x0, y + barH + gap, barW, wetH, DirectX::XMVectorSet(0.10f, 0.10f, 0.10f, 0.65f));

            const float t = std::clamp(bodyTemp, -100.0f, 100.0f);
            if (t < -0.5f) {
                const float w = (barW * 0.5f) * std::clamp(-t / 100.0f, 0.0f, 1.0f);
                drawRect(cx - w, y + 1.0f, w, barH - 2.0f, DirectX::XMVectorSet(0.23f, 0.48f, 1.0f, 0.95f));
            } else if (t > 0.5f) {
                const float w = (barW * 0.5f) * std::clamp(t / 100.0f, 0.0f, 1.0f);
                drawRect(cx, y + 1.0f, w, barH - 2.0f, DirectX::XMVectorSet(1.0f, 0.48f, 0.18f, 0.95f));
            }
            drawRect(cx - 1.0f, y, 2.0f, barH, DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 0.55f));
            // D165: the stage borders on both sides, the same line as the
            // wetness bar's levels, read from the stage table.
            for (const float border : Longwinter::Engine::Thermal::StageBorders()) {
                const float f = Longwinter::Engine::Thermal::ThermalBarFraction(border);
                drawRect(x0 + barW * f - 1.0f, y, 2.0f, barH, DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 0.60f));
            }

            const float wet = std::clamp(wetness, 0.0f, 1.0f);
            if (wet > 0.01f) {
                drawRect(x0, y + barH + gap, barW * wet, wetH, DirectX::XMVectorSet(0.43f, 0.78f, 1.0f, 0.90f));
            }
            // D160: the level lines - damp, wet, soaked.
            for (const float mark : marks) {
                if (mark > 0.0f && mark < 1.0f) {
                    drawRect(x0 + barW * mark - 1.0f, y + barH + gap, 2.0f, wetH, DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 0.60f));
                }
            }

            res.batch->End();
        }

        // Auto-hide: near neutral and dry for 5 s, the bar goes away; it
        // comes back as soon as either moves. Returns the numbers to draw.
        bool TakeFrame(float& bodyTemp, float& wetness, float (&marks)[3])
        {
            std::lock_guard<std::mutex> lk(S().mutex);
            if (!S().has) {
                return false;
            }
            bodyTemp = S().bodyTemp;
            wetness = S().wetness;
            for (int i = 0; i < 3; ++i) {
                marks[i] = S().marks[i];
            }
            static auto lastActive = std::chrono::steady_clock::now();
            const bool active = (std::abs(bodyTemp) > 5.0f || wetness > 0.05f);
            const auto now = std::chrono::steady_clock::now();
            if (active) {
                lastActive = now;
                return true;
            }
            return std::chrono::duration_cast<std::chrono::seconds>(now - lastActive).count() <= 5;
        }

        void DrawFrame(REX::W32::IDXGISwapChain* a_swap)
        {
            float bodyTemp = 0.0f;
            float wetness = 0.0f;
            float marks[3] = { 0.0f, 0.0f, 0.0f };
            if (!a_swap || g_failed.load(std::memory_order_relaxed) || !TakeFrame(bodyTemp, wetness, marks)) {
                return;
            }
            auto* raw = reinterpret_cast<IDXGISwapChain*>(a_swap);
            ComPtr<ID3D11Device> dev;
            if (FAILED(raw->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(dev.GetAddressOf()))) || !dev) {
                FailOnce("swapchain has no D3D11 device");
                return;
            }
            ComPtr<ID3D11DeviceContext> ctx;
            dev->GetImmediateContext(ctx.GetAddressOf());
            if (!ctx) {
                FailOnce("no immediate context");
                return;
            }
            StateBackup backup;
            backup.Save(ctx.Get());
            try {
                if (EnsureResources(dev.Get(), ctx.Get())) {
                    DrawBar(ctx.Get(), bodyTemp, wetness, marks);
                }
            } catch (const std::exception& e) {
                spdlog::warn("HUD: exception in draw: {}", e.what());
                FailOnce("draw threw");
            } catch (...) {
                FailOnce("draw threw (unknown)");
            }
            backup.Restore(ctx.Get());
        }

        HRESULT WINAPI HookPresent(REX::W32::IDXGISwapChain* a_swap, std::uint32_t a_sync, std::uint32_t a_flags)
        {
            DrawFrame(a_swap);
            return g_origPresent.load(std::memory_order_acquire)(a_swap, a_sync, a_flags);
        }

        // vtable slot 8: IUnknown (3) + IDXGIObject (4) + IDXGIDeviceSubObject (1).
        constexpr std::size_t kPresentSlot = 8;

        bool TryHook()
        {
            auto* swap = FindSwapChain();
            if (!swap) {
                return false;
            }
            void** vtable = *reinterpret_cast<void***>(swap);
            void* target = vtable[kPresentSlot];
            if (!target) {
                return false;
            }
            if (target == reinterpret_cast<void*>(&HookPresent)) {
                return g_origPresent.load() != nullptr;
            }
            DWORD old = 0;
            if (!VirtualProtect(&vtable[kPresentSlot], sizeof(void*), PAGE_EXECUTE_READWRITE, &old)) {
                g_gaveUp = true;
                spdlog::warn("HUD: VirtualProtect failed for the Present hook - bar off.");
                return false;
            }
            // Original first, then the slot: the render thread may call the
            // hook the instant the slot changes.
            g_origPresent.store(reinterpret_cast<Present_t>(target), std::memory_order_release);
            InterlockedExchangePointer(&vtable[kPresentSlot], reinterpret_cast<void*>(&HookPresent));
            VirtualProtect(&vtable[kPresentSlot], sizeof(void*), old, &old);
            spdlog::info("HUD: hooked IDXGISwapChain::Present (D132 bar + wetness).");
            return true;
        }
    }

    void Update(float bodyTemp, float wetness, float markDamp, float markWet, float markSoaked)
    {
        {
            std::lock_guard<std::mutex> lk(S().mutex);
            S().bodyTemp = bodyTemp;
            S().wetness = wetness;
            S().marks[0] = markDamp;
            S().marks[1] = markWet;
            S().marks[2] = markSoaked;
            S().has = true;
        }
        // Lazy hook: the swapchain exists only after the renderer is up.
        if (g_installed && !g_hooked && !g_gaveUp) {
            g_hooked = TryHook();
            if (!g_hooked && !g_gaveUp && ++g_hookAttempts >= kMaxHookAttempts) {
                g_gaveUp = true;
                spdlog::warn("HUD: no swapchain after {} ticks - bar off.", g_hookAttempts);
            }
        }
    }

    void Reset()
    {
        std::lock_guard<std::mutex> lk(S().mutex);
        S().has = false;
        S().bodyTemp = 0.0f;
        S().wetness = 0.0f;
    }

    void Install()
    {
        if (g_installed) {
            return;
        }
        g_installed = true;
        g_hooked = TryHook();
        spdlog::info("HUD: installed ({}).", g_hooked ? "hooked" : "deferred hook, retry on tick");
    }
}
