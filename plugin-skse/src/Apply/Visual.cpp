#include "Apply/Visual.h"
#include "Apply/HudFont.h"

#include <cmath>

#include <algorithm>

#include <cctype>
#include <charconv>

namespace Longwinter::Apply
{
    using Engine::Thermal::Stage;
    using Engine::Thermal::StageDirection;

    namespace
    {
        std::string_view Trim(std::string_view text)
        {
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
                text.remove_prefix(1);
            }
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
                text.remove_suffix(1);
            }
            return text;
        }

        // The stage names as the log writes them (Mapper/Dump.cpp); repeated
        // here because Apply sits below Mapper and cannot include it.
        constexpr std::array<std::string_view, kStageCount> kStageNames = {
            "Morte", "Hipotermia", "Congelando", "ComFrio", "Fresco",
            "Morno", "Quente", "Superaquecido", "Exaustao", "Desmaio"
        };

        // [stage][trend]. Player-facing, so English, like every other text
        // the plugin shows.
        constexpr std::array<std::array<std::string_view, 2>, kStageCount> kDefaultText = { {
            { "You are freezing to death. Get warm now.", "You are freezing to death. Get warm now." },
            { "Hypothermia. Your body is failing in the cold.", "You are still dangerously cold." },
            { "You are freezing.", "The worst of the cold is passing." },
            { "You are cold.", "You are warming up, but still cold." },
            { "You feel a chill.", "You are almost comfortable again." },
            { "You feel comfortable.", "You are comfortable again." },
            { "You are warm.", "You are cooling down, but still warm." },
            { "You are overheating.", "The worst of the heat is passing." },
            { "Heat exhaustion. You need to cool down.", "You are still dangerously hot." },
            { "You are about to collapse from the heat.", "You are about to collapse from the heat." },
        } };

        constexpr std::string_view kColdColor = "#8EC8F0";
        constexpr std::string_view kHotColor = "#F0A050";

        std::size_t Index(Stage stage)
        {
            return static_cast<std::size_t>(stage);
        }

        std::size_t Index(MessageTrend trend)
        {
            return trend == MessageTrend::Worse ? 0 : 1;
        }
    }

    std::optional<FormRef> ParseFormRef(std::string_view text)
    {
        const auto bar = text.find('|');
        if (bar == std::string_view::npos) {
            return std::nullopt;
        }
        const std::string_view plugin = Trim(text.substr(0, bar));
        std::string_view id = Trim(text.substr(bar + 1));
        if (plugin.empty() || id.empty()) {
            return std::nullopt;
        }
        if (id.size() > 2 && id[0] == '0' && (id[1] == 'x' || id[1] == 'X')) {
            id.remove_prefix(2);
        }
        std::uint32_t value = 0;
        const auto [ptr, ec] = std::from_chars(id.data(), id.data() + id.size(), value, 16);
        if (ec != std::errc{} || ptr != id.data() + id.size() || value == 0 || value > 0xFFFFFF) {
            return std::nullopt;
        }
        return FormRef{ std::string(plugin), value };
    }

    const char* ToString(VisualSide side)
    {
        switch (side) {
        case VisualSide::None: return "none";
        case VisualSide::Cold: return "cold";
        case VisualSide::Hot: return "hot";
        }
        return "?";
    }

    const char* ToString(MessageTrend trend)
    {
        return trend == MessageTrend::Worse ? "piora" : "melhora";
    }

    const char* ToString(MessageGate::Verdict verdict)
    {
        return verdict == MessageGate::Verdict::Show ? "shown" : "held";
    }

    VisualSide SideOf(Stage stage)
    {
        return Index(stage) <= Index(Stage::Fresco) ? VisualSide::Cold : VisualSide::Hot;
    }

    MessageTrend TrendOf(Stage stage, StageDirection direction)
    {
        const bool cold = SideOf(stage) == VisualSide::Cold;
        switch (direction) {
        case StageDirection::Esfriando: return cold ? MessageTrend::Worse : MessageTrend::Better;
        case StageDirection::Aquecendo: return cold ? MessageTrend::Better : MessageTrend::Worse;
        default: return MessageTrend::Worse;
        }
    }

    std::string MessageKey(Stage stage, MessageTrend trend)
    {
        std::string key = "sMensagem";
        key += kStageNames[Index(stage)];
        key += trend == MessageTrend::Worse ? "Piora" : "Melhora";
        return key;
    }

    MessageTable DefaultMessages()
    {
        MessageTable table;
        for (std::size_t i = 0; i < kStageCount; ++i) {
            table[i][0] = std::string(kDefaultText[i][0]);
            table[i][1] = std::string(kDefaultText[i][1]);
        }
        return table;
    }

    std::string_view DefaultMessage(Stage stage, MessageTrend trend)
    {
        return kDefaultText[Index(stage)][Index(trend)];
    }

    std::string MessageText(Stage stage, MessageTrend trend, const VisualParams& params)
    {
        const std::string& custom = params.mensagem_texto[Index(stage)][Index(trend)];
        const std::string_view body = custom.empty() ? DefaultMessage(stage, trend) : std::string_view(custom);
        if (!params.mensagem_cor) {
            return std::string(body);
        }
        std::string out = "<font color='";
        out += SideOf(stage) == VisualSide::Cold ? kColdColor : kHotColor;
        out += "'>";
        out += body;
        out += "</font>";
        return out;
    }

    MessageGate::Verdict MessageGate::Decide(Stage stage, double now, float interval_seconds)
    {
        auto& last = _last[Index(stage)];
        if (last && now - *last < static_cast<double>(interval_seconds)) {
            return Verdict::Held;
        }
        last = now;
        return Verdict::Show;
    }

    void MessageGate::Clear()
    {
        _last = {};
    }

    ScreenTarget ScreenFor(Stage stage, const VisualParams& params)
    {
        int level = 0;
        switch (stage) {
        case Stage::Congelando:
        case Stage::Superaquecido:
            level = 1;
            break;
        case Stage::Hipotermia:
        case Stage::Exaustao:
            level = 2;
            break;
        case Stage::Morte:
        case Stage::Desmaio:
            level = 3;
            break;
        default:
            return {};
        }
        const float strengths[] = { params.tela_forca_1, params.tela_forca_2, params.tela_forca_3 };
        return { SideOf(stage), level, strengths[level - 1] };
    }

    bool IceSoundOn(const ScreenTarget& before, const ScreenTarget& after, const VisualParams& params)
    {
        if (!params.som_gelo_ligado || after.side != VisualSide::Cold) {
            return false;
        }
        if (after.level < std::max(1, params.som_gelo_nivel)) {
            return false;
        }
        return !(before == after);
    }

    bool ShakesIn(Stage stage)
    {
        // D218: the heat does not shake the camera; its two deepest stages
        // keep the tint. Only the cold's two deepest shake.
        return stage == Stage::Hipotermia || stage == Stage::Morte;
    }

    bool ShakeTimer::Advance(bool active, float elapsed, float interval_seconds)
    {
        if (!active) {
            _active = false;
            _since = 0.0f;
            return false;
        }
        if (!_active) {
            _active = true;
            _since = 0.0f;
            return true;
        }
        _since += elapsed > 0.0f ? elapsed : 0.0f;
        if (_since >= interval_seconds) {
            _since = 0.0f;
            return true;
        }
        return false;
    }

    void ShakeTimer::Clear()
    {
        _active = false;
        _since = 0.0f;
    }

    const char* ToString(ColdSignReason reason)
    {
        switch (reason) {
        case ColdSignReason::None: return "none";
        case ColdSignReason::Off: return "off";
        case ColdSignReason::Combat: return "combat";
        case ColdSignReason::Danger: return "danger";
        case ColdSignReason::Stage: return "stage";
        case ColdSignReason::Wet: return "wet";
        case ColdSignReason::Fire: return "fire";
        }
        return "?";
    }

    static ColdSignReason ColdSignBlocker(const ColdSignInput& in, const VisualParams& params)
    {
        if (!params.sinal_frio_ligado) {
            return ColdSignReason::Off;
        }
        // D221: never in a fight, nor in the moment after one (the rodada 5
        // sign played 3 s after a fight ended), nor with an enemy close.
        if (in.in_combat || !(in.since_combat_seconds >= params.sinal_frio_depois_luta_segundos)) {
            return ColdSignReason::Combat;
        }
        if (in.enemy_near) {
            return ColdSignReason::Danger;
        }
        return ColdSignReason::None;
    }

    ColdSignReason ColdSignWanted(const ColdSignInput& in, const VisualParams& params)
    {
        const bool cold_stage = Index(in.stage) <= Index(Stage::ComFrio);
        const bool wet_below_zero = in.wetness >= in.wet_level && in.place_ambient < 0.0f;
        if (params.sinal_frio_ligado && !cold_stage && !wet_below_zero) {
            return ColdSignReason::None;
        }
        const auto blocker = ColdSignBlocker(in, params);
        return blocker != ColdSignReason::None ? blocker : cold_stage ? ColdSignReason::Stage : ColdSignReason::Wet;
    }

    ColdSignReason WarmHandsWanted(const ColdSignInput& in, const VisualParams& params)
    {
        if (!in.near_heat || Index(in.stage) >= Index(Stage::Quente)) {
            return ColdSignReason::None;
        }
        const auto blocker = ColdSignBlocker(in, params);
        return blocker != ColdSignReason::None ? blocker : ColdSignReason::Fire;
    }

    bool ColdSignTimer::Advance(bool wanted, float elapsed, float interval_seconds)
    {
        if (!wanted) {
            Clear();
            return false;
        }
        if (!_active) {
            _active = true;
            _due = true;
            _since = 0.0f;
            return true;
        }
        if (!_due) {
            _since += elapsed > 0.0f ? elapsed : 0.0f;
            if (_since >= interval_seconds) {
                _due = true;
            }
        }
        return _due;
    }

    void ColdSignTimer::Played()
    {
        _due = false;
        _since = 0.0f;
    }

    void ColdSignTimer::Clear()
    {
        _active = false;
        _due = false;
        _since = 0.0f;
    }

    void WarmHandsRest::Observe(bool moved, bool new_context)
    {
        if (moved || new_context) {
            _used = false;
        }
    }

    bool WarmHandsRest::Due(float still_seconds, const VisualParams& params) const
    {
        const float wait = std::clamp(params.sinal_frio_maos_parado_segundos, 5.0f, 10.0f);
        return !_used && still_seconds >= wait;
    }

    HeatGestureMode HeatGestureCandidate(const HeatGestureLocomotion& locomotion)
    {
        if (locomotion.moving && locomotion.walking_or_running && locomotion.displaced &&
            HeatGestureContinues(HeatGestureMode::Moving, locomotion)) {
            return HeatGestureMode::Moving;
        }
        return HeatGestureContinues(HeatGestureMode::Stationary, locomotion) ? HeatGestureMode::Stationary : HeatGestureMode::None;
    }

    bool HeatGestureContinues(HeatGestureMode playing, const HeatGestureLocomotion& locomotion)
    {
        switch (playing) {
        case HeatGestureMode::Moving:
            // The overlay follows the live pose through an ordinary stop.
            return locomotion.moving_enabled && !locomotion.sprinting;
        case HeatGestureMode::Stationary:
            return locomotion.stationary_enabled && !locomotion.moving && !locomotion.input;
        default:
            return false;
        }
    }

    void HeatGestureCadence::Advance(float elapsed)
    {
        if (_since_start) {
            *_since_start += elapsed;
        }
        _retry = (std::max)(0.0, _retry - elapsed);
    }

    bool HeatGestureCadence::Ready(HeatGestureMode eligible, float elapsed, float interval)
    {
        if (eligible != _mode) {
            _mode = eligible;
            _eligible = 0.0;
        }
        if (eligible == HeatGestureMode::None) {
            return false;
        }
        _eligible += elapsed;
        return _eligible >= 3.0 && _retry <= 0.0 && (!_since_start || *_since_start >= interval);
    }

    void HeatGestureCadence::Attempted(bool accepted)
    {
        InterruptEligibility();
        if (accepted) {
            _since_start = 0.0;
        } else {
            _retry = kRetrySeconds;
        }
    }

    void HeatGestureCadence::InterruptEligibility()
    {
        _mode = HeatGestureMode::None;
        _eligible = 0.0;
    }

    const char* WarmHandsFrameStop(const WarmHandsFrame& frame)
    {
        if (frame.cell_changed) return "cell_change";
        if (frame.teleported) return "teleport";
        if (frame.menu_open) return "menu";
        if (frame.frame_gap) return "frame_gap";
        if (frame.airborne) return "airborne";
        if (frame.moving) return "movement";
        if (frame.combat) return "combat";
        if (frame.superseded) return "superseded";
        return nullptr;
    }

    bool WarmHandsPromptVisible(bool warming, bool aimed_at_target, float camera_forward_z)
    {
        constexpr float kLookDown = -0.422618f; // 25 degrees below the horizon
        return warming && !aimed_at_target && std::isfinite(camera_forward_z) && camera_forward_z <= kLookDown;
    }

    std::string WarmHandsPromptText(std::string_view binding, std::string_view action)
    {
        std::string key;
        if (!binding.empty() && binding.size() <= 20) {
            for (char ch : binding) {
                const char upper = ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 'a' + 'A') : ch;
                if (!HudGlyph(upper)) {
                    key.clear();
                    break;
                }
                key += upper;
            }
        }
        if (key.find_first_not_of(' ') == std::string::npos) {
            key = "ACTIVATE";
        }
        key += " - ";
        key += action;
        return key;
    }

    bool WarmHandsActivatePress::Consume(std::uint32_t device, std::uint32_t key, bool down, bool pressed, bool stopped)
    {
        const Button button{ device, key };
        if (down) {
            if (stopped) {
                _press = button;
            } else if (_press == button) {
                Clear(); // A fresh press is normal even if the game missed the old release.
            }
            return stopped;
        }
        if (_press != button) {
            return false;
        }
        if (!pressed) {
            Clear();
        }
        return true;
    }

    void ColdSignQuiet::Frame(float real_dt, bool moving, bool interrupted)
    {
        const float dt = std::isfinite(real_dt) && real_dt > 0.0f ? real_dt : 0.0f;
        if (interrupted || dt > kColdSignFrameGapSeconds) {
            Interrupt();
            return;
        }
        _calm = (std::min)(_calm + dt, 1.0e9f);
        _still = moving ? 0.0f : (std::min)(_still + dt, 1.0e9f);
    }

    void ColdSignQuiet::Interrupt()
    {
        _still = 0.0f;
        _calm = 0.0f;
    }

    DrinkPlan PlanDrink(bool hands_out, bool in_combat)
    {
        if (!hands_out) {
            return DrinkPlan::Play;
        }
        return in_combat ? DrinkPlan::Skip : DrinkPlan::SheatheFirst;
    }

    const char* ToString(DrinkPlan plan)
    {
        switch (plan) {
        case DrinkPlan::Play:
            return "play";
        case DrinkPlan::SheatheFirst:
            return "sheathe_first";
        case DrinkPlan::Skip:
            return "combat_drawn";
        }
        return "?";
    }

    bool MoveIntent(float x, float y)
    {
        if (!std::isfinite(x) || !std::isfinite(y)) {
            return false;
        }
        constexpr float kDeadZone = 0.2f;
        return x * x + y * y > kDeadZone * kDeadZone;
    }

    void ColdSignGesture::Started()
    {
        _armed = true;
        _age = 0.0f;
    }

    bool ColdSignGesture::Frame(float real_dt, bool wants_to_move, float window_seconds)
    {
        if (!_armed) {
            return false;
        }
        _age += std::isfinite(real_dt) && real_dt > 0.0f ? real_dt : 0.0f;
        if (wants_to_move) {
            _armed = false;
            return true;
        }
        if (!(_age < window_seconds)) {
            _armed = false;
        }
        return false;
    }

    void ColdSignGesture::Clear()
    {
        _armed = false;
        _age = 0.0f;
    }
}
