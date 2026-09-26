#include "Apply/Visual.h"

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
            { "You feel a chill.", "You are almost warm again." },
            { "You feel warm.", "You are comfortable again." },
            { "You are hot.", "You are cooling down, but still hot." },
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

    bool ShakesIn(Stage stage)
    {
        return stage == Stage::Hipotermia || stage == Stage::Morte || stage == Stage::Exaustao || stage == Stage::Desmaio;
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
}
