#include "Runtime/Hud.h"

#include "Apply/HudFont.h"
#include "Apply/Visual.h"
#include "Engine/Thermal/StageTable.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <exception>
#include <mutex>
#include <set>
#include <string>
#include <string_view>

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
            // D211: the widget, under the same mutex.
            bool widgetOn = false;
            std::string widgetText;
            int widgetSide = 0;
            float widgetX = 0.60f;
            float widgetY = 38.0f;
            float widgetScale = 2.0f;
            // D344: the two bars' places.
            Apply::ThermometerParams bars{};
            // D224: the body widget.
            bool bodyOn = false;
            std::string bodyText;
            int bodySide = 0;
            int bodyPlace = 0;
            float bodyX = 0.60f; // D228
            float bodyY = 72.0f;
            std::string promptAction;
            std::string warmHandsBinding;
            std::string warmHandsPrompt;
        };

        // What one frame draws, copied out of the shared state.
        struct Frame
        {
            bool bar = false;
            float bodyTemp = 0.0f;
            float wetness = 0.0f;
            float marks[3] = { 0.0f, 0.0f, 0.0f };
            bool widget = false;
            std::string text;
            int side = 0;
            float x = 0.60f;
            float y = 38.0f;
            float scale = 2.0f;
            Longwinter::Apply::ThermometerParams bars{}; // D344
            bool body = false;
            std::string bodyText;
            int bodySide = 0;
            int bodyPlace = 0;
            float bodyX = 0.60f; // D228
            float bodyY = 72.0f;
            std::string warmHandsPrompt;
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
        void DrawBar(ID3D11DeviceContext* ctx, float bodyTemp, float wetness, const float (&marks)[3],
            const Longwinter::Apply::ThermometerParams& bars)
        {
            auto& res = R();
            D3D11_VIEWPORT vp{};
            UINT nvp = 1;
            ctx->RSGetViewports(&nvp, &vp);
            const float W = (nvp > 0 && vp.Width > 0.0f) ? vp.Width : 1920.0f;
            const float H = (nvp > 0 && vp.Height > 0.0f) ? vp.Height : 1080.0f;

            // D344: the places from the pure rule.
            const Longwinter::Apply::BarPlacement at = Longwinter::Apply::PlaceBars(bars, W, H);
            const float barW = Longwinter::Apply::kBarWidth;
            const float barH = Longwinter::Apply::kBarHeight;
            const float wetH = Longwinter::Apply::kWetBarHeight;
            const float x0 = at.bar_x;
            const float y = at.bar_y;
            const float cx = x0 + barW * 0.5f;
            const float wx0 = at.wet_x;
            const float wy = at.wet_y;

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
            drawRect(wx0, wy, barW, wetH, DirectX::XMVectorSet(0.10f, 0.10f, 0.10f, 0.65f));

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
                drawRect(wx0, wy, barW * wet, wetH, DirectX::XMVectorSet(0.43f, 0.78f, 1.0f, 0.90f));
            }
            // D160: the level lines - damp, wet, soaked.
            for (const float mark : marks) {
                if (mark > 0.0f && mark < 1.0f) {
                    drawRect(wx0 + barW * mark - 1.0f, wy, 2.0f, wetH, DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 0.60f));
                }
            }

            res.batch->End();
        }

        // D211: the thermometer widget, in its own box beside the bar: a small
        // thermometer in the side's color, then the number and the band word,
        // each font pixel a square of `scale` screen pixels, with a shadow.
        constexpr std::uint8_t kThermoIcon[Longwinter::Apply::kFontRows] = { 0x04, 0x0A, 0x0A, 0x0A, 0x0E, 0x1F, 0x0E };

        // D224: a small figure, the body widget's icon.
        constexpr std::uint8_t kBodyIcon[Longwinter::Apply::kFontRows] = { 0x0E, 0x0E, 0x04, 0x1F, 0x04, 0x0A, 0x11 };

        struct WidgetBox
        {
            float w = 0.0f;
            float h = 0.0f;
        };

        // The size of one widget box for `text` at font scale `s`.
        WidgetBox MeasureWidget(const std::string& text, float s, bool hasIcon = true)
        {
            const float pad = 2.0f * s;
            const float cell = static_cast<float>(Longwinter::Apply::kFontCols + 1) * s;
            const float textW = cell * static_cast<float>(text.size());
            const float iconW = hasIcon ? cell + s : 0.0f;
            return { pad + iconW + textW - s + pad, pad + static_cast<float>(Longwinter::Apply::kFontRows) * s + pad };
        }

        // One widget box at (x0, y0): the icon in the side's color, then the
        // text, each font pixel a square of `s` screen pixels, with a shadow.
        void DrawWidgetBox(float x0, float y0, float s, const std::uint8_t* icon, const std::string& text, int side)
        {
            auto& res = R();
            const WidgetBox box = MeasureWidget(text, s, icon != nullptr);
            const float pad = 2.0f * s;
            const float cell = static_cast<float>(Longwinter::Apply::kFontCols + 1) * s;
            const float iconW = cell + s;

            const DirectX::XMVECTOR cold = DirectX::XMVectorSet(0.55f, 0.78f, 1.0f, 0.98f);
            const DirectX::XMVECTOR mild = DirectX::XMVectorSet(0.95f, 0.95f, 0.92f, 0.98f);
            const DirectX::XMVECTOR hot = DirectX::XMVectorSet(1.0f, 0.62f, 0.30f, 0.98f);
            const DirectX::XMVECTOR color = side < 0 ? cold : (side > 0 ? hot : mild);
            const DirectX::XMVECTOR shadow = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 0.85f);

            auto drawRect = [&](float x, float yy, float w, float h, DirectX::XMVECTOR col) {
                if (w <= 0 || h <= 0) {
                    return;
                }
                RECT r{ static_cast<LONG>(x), static_cast<LONG>(yy), static_cast<LONG>(x + w), static_cast<LONG>(yy + h) };
                res.batch->Draw(res.whiteTex.Get(), r, col);
            };
            auto drawRows = [&](const std::uint8_t* rows, float gx, float gy, DirectX::XMVECTOR col) {
                for (int row = 0; row < Longwinter::Apply::kFontRows; ++row) {
                    for (int c = 0; c < Longwinter::Apply::kFontCols; ++c) {
                        if (rows[row] & (0x10 >> c)) {
                            drawRect(gx + static_cast<float>(c) * s, gy + static_cast<float>(row) * s, s, s, col);
                        }
                    }
                }
            };

            drawRect(x0, y0, box.w, box.h, DirectX::XMVectorSet(0.10f, 0.10f, 0.10f, 0.62f));
            const float gy = y0 + pad;
            float gx = x0 + pad;
            if (icon) {
                drawRows(icon, gx + 1.0f, gy + 1.0f, shadow);
                drawRows(icon, gx, gy, color);
                gx += iconW;
            }
            for (const char ch : text) {
                if (const auto* glyph = Longwinter::Apply::HudGlyph(ch)) {
                    drawRows(glyph->rows.data(), gx + 1.0f, gy + 1.0f, shadow);
                    drawRows(glyph->rows.data(), gx, gy, color);
                }
                gx += cell;
            }
        }

        // D211: the thermometer widget at its place; D224: the body widget
        // below it or beside it, or at the thermometer's place when that one
        // is off. Both clamped to the screen.
        void DrawWidgets(ID3D11DeviceContext* ctx, const Frame& f)
        {
            auto& res = R();
            D3D11_VIEWPORT vp{};
            UINT nvp = 1;
            ctx->RSGetViewports(&nvp, &vp);
            const float W = (nvp > 0 && vp.Width > 0.0f) ? vp.Width : 1920.0f;
            const float H = (nvp > 0 && vp.Height > 0.0f) ? vp.Height : 1080.0f;
            const float s = static_cast<float>((std::max)(1L, std::lround(f.scale)));

            const WidgetBox thermo = MeasureWidget(f.text, s);
            const WidgetBox bodyBox = MeasureWidget(f.bodyText, s);
            // D228: both places from the pure rule (Apply::PlaceWidgets).
            Longwinter::Apply::ThermometerParams place;
            place.widget_x = f.x;
            place.widget_y = f.y;
            place.corpo_widget_lugar = f.bodyPlace;
            place.corpo_widget_x = f.bodyX;
            place.corpo_widget_y = f.bodyY;
            const Longwinter::Apply::WidgetPlacement at = Longwinter::Apply::PlaceWidgets(place, f.widget, W, H,
                { thermo.w, thermo.h }, { bodyBox.w, bodyBox.h }, 2.0f * s);

            res.batch->Begin(DirectX::SpriteSortMode_Deferred, res.states->NonPremultiplied());
            if (f.widget) {
                DrawWidgetBox(at.thermometer.x, at.thermometer.y, s, kThermoIcon, f.text, f.side);
            }
            if (f.body) {
                DrawWidgetBox(at.body.x, at.body.y, s, kBodyIcon, f.bodyText, f.bodySide);
            }
            if (!f.warmHandsPrompt.empty()) {
                const float promptScale = std::clamp(std::round(H / 540.0f), 1.0f, 4.0f);
                const auto prompt = MeasureWidget(f.warmHandsPrompt, promptScale, false);
                const float x = vp.TopLeftX + (std::max)(0.0f, (W - prompt.w) * 0.5f);
                const float y = vp.TopLeftY + H * 0.56f;
                DrawWidgetBox(x, y, promptScale, nullptr, f.warmHandsPrompt, 0);
            }
            res.batch->End();
        }

        // D190: the bar is not drawn while the game hides its own HUD - the
        // loading screen, the fades to black, the menus that take the screen
        // - nor in the rescue's black. The sink keeps the set of those menus
        // open; the render thread reads one flag.
        std::atomic<bool> g_menuHides{ false };
        std::atomic<bool> g_blackout{ false };


        struct HudMenuSink final : RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            std::mutex mutex;
            std::set<std::string> open;

            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (!a_event) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                const char* raw = a_event->menuName.c_str();
                const std::string_view name = raw ? raw : "";
                // D344: any menu by its flags, the game's by name (Apply::MenuHidesHud).
                std::uint32_t flags = 0;
                if (a_event->opening) {
                    if (auto* ui = RE::UI::GetSingleton()) {
                        if (const auto menu = ui->GetMenu(name)) {
                            flags = menu->menuFlags.underlying();
                        }
                    }
                }
                std::lock_guard<std::mutex> lk(mutex);
                bool hides = false;
                if (a_event->opening) {
                    hides = Longwinter::Apply::MenuHidesHud(name, flags);
                    if (hides) {
                        open.insert(std::string(name));
                    }
                } else {
                    hides = open.erase(std::string(name)) > 0;
                }
                const bool before = g_menuHides.load(std::memory_order_relaxed);
                g_menuHides.store(!open.empty(), std::memory_order_relaxed);
                if (name != "Cursor Menu" && name != "HUD Menu") {
                    spdlog::info("HUD menu name='{}' opening={:d} flags=0x{:X} hides={:d} open={} hidden={:d}->{:d}", name,
                        a_event->opening, flags, hides, open.size(), before, !open.empty());
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        HudMenuSink g_hudMenuSink;

        // Auto-hide (the bar only): near neutral and dry for 5 s, the bar
        // goes away; it comes back as soon as either moves. The widget (D211)
        // stays while it is on. Both hide with the game's HUD (D190).
        bool TakeFrame(Frame& f)
        {
            if (g_menuHides.load(std::memory_order_relaxed) || g_blackout.load(std::memory_order_relaxed)) {
                return false;
            }
            std::lock_guard<std::mutex> lk(S().mutex);
            f.warmHandsPrompt = S().warmHandsPrompt;
            if (S().widgetOn && !S().widgetText.empty()) {
                f.widget = true;
                f.text = S().widgetText;
                f.side = S().widgetSide;
                f.x = S().widgetX;
                f.y = S().widgetY;
                f.scale = S().widgetScale;
            }
            f.bars = S().bars; // D344
            if (S().bodyOn && !S().bodyText.empty()) {
                f.body = true;
                f.bodyText = S().bodyText;
                f.bodySide = S().bodySide;
                f.bodyPlace = S().bodyPlace;
                f.bodyX = S().bodyX;
                f.bodyY = S().bodyY;
                f.x = S().widgetX;
                f.y = S().widgetY;
                f.scale = S().widgetScale;
            }
            if (!S().has) {
                return f.widget || f.body || !f.warmHandsPrompt.empty();
            }
            f.bodyTemp = S().bodyTemp;
            f.wetness = S().wetness;
            for (int i = 0; i < 3; ++i) {
                f.marks[i] = S().marks[i];
            }
            static auto lastActive = std::chrono::steady_clock::now();
            const bool active = (std::abs(f.bodyTemp) > 5.0f || f.wetness > 0.05f);
            const auto now = std::chrono::steady_clock::now();
            if (active) {
                lastActive = now;
                f.bar = true;
            } else {
                f.bar = std::chrono::duration_cast<std::chrono::seconds>(now - lastActive).count() <= 5;
            }
            return f.bar || f.widget || f.body || !f.warmHandsPrompt.empty();
        }

        void DrawFrame(REX::W32::IDXGISwapChain* a_swap)
        {
            Frame frame;
            if (!a_swap || g_failed.load(std::memory_order_relaxed) || !TakeFrame(frame)) {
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
                    if (frame.bar) {
                        DrawBar(ctx.Get(), frame.bodyTemp, frame.wetness, frame.marks, frame.bars);
                    }
                    if (frame.widget || frame.body || !frame.warmHandsPrompt.empty()) {
                        DrawWidgets(ctx.Get(), frame);
                    }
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
            spdlog::info("HUD: hooked IDXGISwapChain::Present.");
            return true;
        }
    }

    namespace
    {
        // Lazy hook: the swapchain exists only after the renderer is up.
        void EnsureHook()
        {
            if (g_installed && !g_hooked && !g_gaveUp) {
                g_hooked = TryHook();
                if (!g_hooked && !g_gaveUp && ++g_hookAttempts >= kMaxHookAttempts) {
                    g_gaveUp = true;
                    spdlog::warn("HUD: no swapchain after {} ticks - bar off.", g_hookAttempts);
                }
            }
        }
    }

    void UpdateWidget(bool on, const std::string& text, int side, const Apply::ThermometerParams& params)
    {
        bool changed = false;
        {
            std::lock_guard<std::mutex> lk(S().mutex);
            changed = S().widgetOn != on || S().widgetX != params.widget_x || S().widgetY != params.widget_y; // D228
            S().widgetOn = on;
            S().widgetText = on ? text : std::string{};
            S().widgetSide = side;
            S().widgetX = params.widget_x;
            S().widgetY = params.widget_y;
            S().widgetScale = params.widget_escala;
            S().bars = params; // D344
        }
        if (changed) {
            spdlog::info("HUD widget on={:d} text=\"{}\" x={:.2f} y={:.0f} scale={:.0f}", on, on ? text : std::string{}, params.widget_x,
                params.widget_y, params.widget_escala);
        }
        if (on) {
            EnsureHook();
        }
    }

    void SetPlacement(const Apply::ThermometerParams& params)
    {
        bool changed = false;
        {
            std::lock_guard<std::mutex> lk(S().mutex);
            changed = S().widgetX != params.widget_x || S().widgetY != params.widget_y || S().widgetScale != params.widget_escala
                      || S().bodyPlace != params.corpo_widget_lugar || S().bodyX != params.corpo_widget_x
                      || S().bodyY != params.corpo_widget_y;
            S().widgetX = params.widget_x;
            S().widgetY = params.widget_y;
            S().widgetScale = params.widget_escala;
            S().bodyPlace = params.corpo_widget_lugar;
            S().bodyX = params.corpo_widget_x;
            S().bodyY = params.corpo_widget_y;
            const auto& b = S().bars;
            changed = changed || b.barra_x != params.barra_x || b.barra_y != params.barra_y || b.umidade_lugar != params.umidade_lugar
                      || b.umidade_x != params.umidade_x || b.umidade_y != params.umidade_y;
            S().bars = params; // D344
        }
        if (changed) {
            spdlog::info("HUD placement from settings x={:.2f} y={:.0f} scale={:.0f} body_place={} body_x={:.2f} body_y={:.0f} "
                         "bar_x={:.2f} bar_y={:.0f} wet_own={:d} wet_x={:.2f} wet_y={:.0f}",
                params.widget_x, params.widget_y, params.widget_escala, params.corpo_widget_lugar, params.corpo_widget_x,
                params.corpo_widget_y, params.barra_x, params.barra_y, params.umidade_lugar, params.umidade_x, params.umidade_y);
        }
    }

    void UpdateBodyWidget(bool on, const std::string& text, int side, const Apply::ThermometerParams& params)
    {
        bool changed = false;
        {
            std::lock_guard<std::mutex> lk(S().mutex);
            changed = S().bodyOn != on || S().bodyPlace != params.corpo_widget_lugar || S().bodyX != params.corpo_widget_x
                      || S().bodyY != params.corpo_widget_y;
            S().bodyOn = on;
            S().bodyText = on ? text : std::string{};
            S().bodySide = side;
            S().bodyPlace = params.corpo_widget_lugar;
            S().bodyX = params.corpo_widget_x;
            S().bodyY = params.corpo_widget_y;
            S().widgetX = params.widget_x;
            S().widgetY = params.widget_y;
            S().widgetScale = params.widget_escala;
        }
        if (changed) {
            spdlog::info("HUD body widget on={:d} text=\"{}\" place={} x={:.2f} y={:.0f}", on, on ? text : std::string{},
                params.corpo_widget_lugar, params.corpo_widget_x, params.corpo_widget_y);
        }
        if (on) {
            EnsureHook();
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
        EnsureHook();
    }

    void UpdateContextPrompt(bool on, std::string_view binding, std::string_view action)
    {
        {
            std::lock_guard<std::mutex> lk(S().mutex);
            if (!on) {
                S().warmHandsPrompt.clear();
                S().warmHandsBinding.clear();
                S().promptAction.clear();
            } else if (S().warmHandsPrompt.empty() || S().warmHandsBinding != binding || S().promptAction != action) {
                S().warmHandsPrompt = Apply::WarmHandsPromptText(binding, action);
                S().warmHandsBinding = binding;
                S().promptAction = action;
                spdlog::info("HUD context prompt text='{}'", S().warmHandsPrompt);
            }
        }
        if (on) {
            if (g_installed) {
                EnsureHook();
            } else {
                Install();
            }
        }
    }

    void SetBlackout(bool on)
    {
        g_blackout.store(on, std::memory_order_relaxed);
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
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_hudMenuSink);
            spdlog::info("HUD: MenuOpenCloseEvent sink registered (the bar hides with the game's HUD).");
        }
        g_hooked = TryHook();
        spdlog::info("HUD: installed ({}).", g_hooked ? "hooked" : "deferred hook, retry on tick");
    }
}
