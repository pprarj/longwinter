// Intro.cpp
// Longwinter - Apply (pure, Fase 18, D317-D323). See Intro.h.

#include "Apply/Intro.h"
#include <cmath>
#include <algorithm>

namespace Longwinter::Apply
{
    namespace
    {
        constexpr std::size_t Index(IntroEvent event)
        {
            return static_cast<std::size_t>(event);
        }

        constexpr std::uint32_t Bit(IntroEvent event)
        {
            return 1u << static_cast<std::uint32_t>(event);
        }

        // The texts a player reads. Plain words, no number of the model, and
        // never ; or # (the .ini would cut them there).
        constexpr std::array<std::string_view, kIntroEventCount> kDefaultTexts = {
            // Book
            "Notes for the Long Winter has been added to your pack.",
            // Welcome
            "Longwinter\n\n"
            "From now on the cold, the wind and the wet are part of the road. Dress in layers, keep dry, "
            "and find a roof or make camp before the night takes your warmth. Too many clothes in the heat "
            "work against you too.\n\n"
            "Notes for the Long Winter, in your pack, tells you how it all works. Your camping powers are in "
            "the Powers menu, and Read the Elements tells you what the weather is doing to you.",
            // Cold
            "You are cold. Warm clothes, a fire or a roof will bring your warmth back. The longer you stay "
            "cold, the longer it takes to recover. Read the Elements, in your Powers, shows what is chilling you.",
            // Wet
            "You are wet. Wet clothes lose much of their warmth, and in the cold they freeze. Dry off by a "
            "fire or under a roof. An outer layer that keeps out the wind keeps out the rain too.",
            // Shelter
            "You are out of the weather. Under a roof the wind, the rain and the snow cannot reach you, and "
            "your clothes start to dry. A tent of your own does the same wherever you camp.",
            // Campfire
            "Your campfire is lit. Stand close to warm up and dry off. It burns for some hours and then goes "
            "out. Put a cooking pot over it to cook hot food and drinks that ease the cold for a while.",
            // Tent
            "Your camp is up. Time spent in it leaves you with Camp Comfort, and while it lasts you warm up "
            "faster. A fire and stations beside the tent add to it. Use Pack Up Camp, or activate the tent, "
            "to take it down.",
            // Faint
            "You fainted. When the cold or the heat is too much, your body gives out, and you wake hours "
            "later, weak, where you fell or wherever someone carried you. Mind your warmth before it comes to that.",
            // SkillPoint
            "You can choose a Longwinter perk. Cast Survival Skill or Camping Skill, in your Powers, to open "
            "its tree.",
            // Heat
            "You are too warm. The clothes that save you in the snow hold heat by a fire or in the sun. Take "
            "a layer off, find shade or get into the water.",
        };

        constexpr std::array<std::string_view, kIntroEventCount> kNames = {
            "book", "welcome", "cold", "wet", "shelter", "campfire", "tent", "faint", "skill_point", "heat",
        };

        constexpr std::array<std::string_view, kIntroEventCount> kSuffixes = {
            "Livro", "BoasVindas", "Frio", "Molhado", "Abrigo", "Fogueira", "Tenda", "Desmaio", "Pericia", "Calor",
        };
    }

    std::string_view ToString(IntroEvent event)
    {
        return Index(event) < kIntroEventCount ? kNames[Index(event)] : std::string_view{ "?" };
    }

    std::string_view IntroIniSuffix(IntroEvent event)
    {
        return Index(event) < kIntroEventCount ? kSuffixes[Index(event)] : std::string_view{};
    }

    bool IsIntroHint(IntroEvent event)
    {
        return event != IntroEvent::Book && event != IntroEvent::Welcome && Index(event) < kIntroEventCount;
    }

    std::string_view DefaultIntroText(IntroEvent event)
    {
        return Index(event) < kIntroEventCount ? kDefaultTexts[Index(event)] : std::string_view{};
    }

    IntroParams::IntroParams()
    {
        for (std::size_t i = 0; i < kIntroEventCount; ++i) {
            texto[i] = std::string(kDefaultTexts[i]);
        }
    }

    std::string_view ToString(IntroReason reason)
    {
        switch (reason) {
        case IntroReason::None:
            return "none";
        case IntroReason::AlreadyShown:
            return "already_shown";
        case IntroReason::ModOff:
            return "intro_off";
        case IntroReason::PartOff:
            return "part_off";
        case IntroReason::HintsOff:
            return "hints_off";
        case IntroReason::EventOff:
            return "event_off";
        case IntroReason::Loading:
            return "loading";
        case IntroReason::Combat:
            return "combat";
        case IntroReason::Menu:
            return "menu";
        case IntroReason::Refused:
            return "refused";
        case IntroReason::Controls:
            return "controls";
        case IntroReason::Busy:
            return "busy";
        case IntroReason::Spacing:
            return "spacing";
        }
        return "?";
    }

    std::string_view ToString(IntroVerdict verdict)
    {
        switch (verdict) {
        case IntroVerdict::Show:
            return "show";
        case IntroVerdict::Wait:
            return "wait";
        case IntroVerdict::Skip:
            return "skip";
        }
        return "?";
    }

    bool IntroEnabled(IntroEvent event, const IntroParams& params)
    {
        if (!params.ligado || Index(event) >= kIntroEventCount) {
            return false;
        }
        if (event == IntroEvent::Book) {
            return params.livro;
        }
        if (event == IntroEvent::Welcome) {
            return params.boas_vindas;
        }
        return params.avisos && params.aviso[Index(event)];
    }

    IntroDecision DecideIntro(IntroEvent event, bool shown, const IntroParams& params, const IntroMoment& moment)
    {
        if (shown) {
            return { IntroVerdict::Skip, IntroReason::AlreadyShown };
        }
        if (params.recusado) {
            return { IntroVerdict::Skip, IntroReason::Refused }; // D343
        }
        if (!params.ligado) {
            return { IntroVerdict::Skip, IntroReason::ModOff };
        }
        if (!IntroEnabled(event, params)) {
            if (event == IntroEvent::Book || event == IntroEvent::Welcome) {
                return { IntroVerdict::Skip, IntroReason::PartOff };
            }
            return { IntroVerdict::Skip, params.avisos ? IntroReason::EventOff : IntroReason::HintsOff };
        }
        if (moment.seconds_since_load < params.espera_apos_carga_segundos) {
            return { IntroVerdict::Wait, IntroReason::Loading };
        }
        if (moment.in_combat) {
            return { IntroVerdict::Wait, IntroReason::Combat };
        }
        if (moment.menu_open) {
            return { IntroVerdict::Wait, IntroReason::Menu };
        }
        if (moment.controls_locked) {
            return { IntroVerdict::Wait, IntroReason::Controls };
        }
        if (moment.busy) {
            return { IntroVerdict::Wait, IntroReason::Busy };
        }
        if (event != IntroEvent::Book && moment.seconds_since_last < params.intervalo_segundos) {
            return { IntroVerdict::Wait, IntroReason::Spacing };
        }
        return { IntroVerdict::Show, IntroReason::None };
    }

    void IntroQueue::Note(IntroEvent event)
    {
        if (Index(event) < kIntroEventCount) {
            pending |= Bit(event);
        }
    }

    bool IntroQueue::Has(IntroEvent event) const
    {
        return Index(event) < kIntroEventCount && (pending & Bit(event)) != 0;
    }

    void IntroQueue::Drop(IntroEvent event)
    {
        if (Index(event) < kIntroEventCount) {
            pending &= ~Bit(event);
        }
    }

    IntroStep StepIntro(IntroQueue& queue, const std::array<bool, kIntroEventCount>& shown, const IntroParams& params,
        const IntroMoment& moment)
    {
        IntroStep step;
        for (std::size_t i = 0; i < kIntroEventCount; ++i) {
            const auto event = static_cast<IntroEvent>(i);
            if (!queue.Has(event)) {
                continue;
            }
            const IntroDecision d = DecideIntro(event, shown[i], params, moment);
            if (d.verdict == IntroVerdict::Skip) {
                if (step.dropped) {
                    continue; // one drop per step; this one goes on the next
                }
                queue.Drop(event);
                step.dropped = event;
                step.dropped_reason = d.reason;
                continue;
            }
            if (d.verdict == IntroVerdict::Wait) {
                if (!step.waiting) {
                    step.waiting = event;
                    step.waiting_reason = d.reason;
                }
                // The spacing holds the hints but not the book; every other
                // wait is the moment's, and holds them all.
                if (d.reason != IntroReason::Spacing) {
                    break;
                }
                continue;
            }
            queue.Drop(event);
            step.show = event;
            break;
        }
        return step;
    }

    std::optional<IntroEvent> IntroStageEvent(int stage_index)
    {
        if (stage_index >= 0 && stage_index <= 3) {
            return IntroEvent::Cold;
        }
        if (stage_index == 7 || stage_index == 8) {
            return IntroEvent::Heat;
        }
        return std::nullopt;
    }

    bool StepDamageWarning(DamageWarningState& state, bool damaging, float delta_seconds, const IntroParams& params)
    {
        const float dt = (std::isfinite(delta_seconds) && delta_seconds > 0.0f) ? delta_seconds : 0.0f;
        state.since_shown = std::min(state.since_shown + dt, 1.0e9f);
        const bool starts = damaging && !state.damaging;
        state.damaging = damaging;
        if (!starts || !params.aviso_dano || params.texto_dano.empty()) {
            return false;
        }
        const float gap = std::isfinite(params.aviso_dano_intervalo_segundos) ? std::max(0.0f, params.aviso_dano_intervalo_segundos) : 0.0f;
        if (state.since_shown < gap) {
            return false;
        }
        state.since_shown = 0.0f;
        return true;
    }
}
