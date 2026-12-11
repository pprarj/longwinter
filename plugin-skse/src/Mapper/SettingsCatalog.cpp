#include "Mapper/SettingsCatalog.h"
#include "Apply/Visual.h"
#include "Mapper/KeyNames.h"

#include <array>
#include <cctype>

namespace Longwinter::Mapper
{
    namespace
    {
        using K = SettingKind;

        constexpr SettingEntry B(std::string_view page, std::string_view section, std::string_view key,
            std::string_view label, std::string_view def)
        {
            return { page, section, key, label, K::Bool, def, 0.0f, 1.0f, 1.0f, 0 };
        }

        constexpr SettingEntry I(std::string_view page, std::string_view section, std::string_view key,
            std::string_view label, std::string_view def, float min, float max)
        {
            return { page, section, key, label, K::Int, def, min, max, 1.0f, 0 };
        }

        constexpr SettingEntry F(std::string_view page, std::string_view section, std::string_view key,
            std::string_view label, std::string_view def, float min, float max, float step, int decimals)
        {
            return { page, section, key, label, K::Float, def, min, max, step, decimals };
        }

        constexpr SettingEntry T(std::string_view page, std::string_view section, std::string_view key,
            std::string_view label, std::string_view def)
        {
            return { page, section, key, label, K::Text, def, 0.0f, 0.0f, 0.0f, 0 };
        }

        // D171: a Choice holds 0..N-1, N = the names split at '|'.
        constexpr float ChoiceMax(std::string_view choices)
        {
            float bars = 0.0f;
            for (const char c : choices) {
                if (c == '|') {
                    bars += 1.0f;
                }
            }
            return bars;
        }

        constexpr SettingEntry C(std::string_view page, std::string_view section, std::string_view key,
            std::string_view label, std::string_view def, std::string_view choices)
        {
            SettingEntry e{ page, section, key, label, K::Choice, def, 0.0f, ChoiceMax(choices), 1.0f, 0 };
            e.choices = choices;
            return e;
        }

        constexpr SettingEntry Key(std::string_view page, std::string_view section, std::string_view key,
            std::string_view label, std::string_view def)
        {
            return { page, section, key, label, K::Key, def, 0.0f, static_cast<float>(kShortcutMax), 1.0f, 0 };
        }

        // D171: an entry for the player pages, with its help line.
        constexpr SettingEntry P(SettingEntry e, std::string_view help)
        {
            e.tier = SettingTier::Player;
            e.help = help;
            return e;
        }

        // D171: page names are never one bare word. A word the VM's string
        // cache already holds in another case comes back in that case
        // (D168), and a whole phrase is not a word anything else interns.
        // Player pages first, then the model's numbers under "Advanced:".
        constexpr std::string_view kGeneral = "General Options";
        constexpr std::string_view kInterface = "Interface Options";
        constexpr std::string_view kCampPlayer = "Camp Options";
        constexpr std::string_view kGuide = "Guide Options"; // Fase 18
        constexpr std::string_view kModel = "Advanced: Model";
        constexpr std::string_view kWeather = "Advanced: Weather";
        constexpr std::string_view kActivity = "Advanced: Activity";
        constexpr std::string_view kShelter = "Advanced: Shelter";
        constexpr std::string_view kCamp = "Advanced: Camp";
        constexpr std::string_view kMagic = "Advanced: Magic";
        constexpr std::string_view kConsequences = "Advanced: Consequences";
        constexpr std::string_view kNpcs = "Advanced: NPCs";
        constexpr std::string_view kVisual = "Advanced: Visual";
        constexpr std::string_view kMessages = "Advanced: Messages";
        constexpr std::string_view kThermometer = "Advanced: Thermometer";
        constexpr std::string_view kPerks = "Advanced: Perks (CSF)";

        constexpr std::array kPages = { kGeneral, kInterface, kCampPlayer, kGuide, kModel, kWeather, kActivity, kShelter,
            kCamp, kMagic, kConsequences, kNpcs, kVisual, kMessages, kThermometer, kPerks };

        // D181: the sentence at the top of each page, its own per page. The
        // advanced pages said the same line on every page, Messages and
        // Visual included, where nothing is a number of the model.
        struct PageIntroEntry
        {
            std::string_view page;
            std::string_view intro;
        };
        constexpr std::array kPageIntros = {
            PageIntroEntry{ kGeneral, "How hard the climate is on you, and the worst it can do." },
            PageIntroEntry{ kInterface, "What Longwinter shows on screen: the bar, the messages, the thermometer." },
            PageIntroEntry{ kCampPlayer, "Pitching a camp: the blueprint and the keys that place it." },
            PageIntroEntry{ kGuide, "The welcome, the guide book and the first-time hints. Each shows once per save." },
            PageIntroEntry{ kModel, "Advanced: how fast the body cools and warms, and what clothing, wetness and debt do to it." },
            PageIntroEntry{ kWeather, "Advanced: how the place, the weather and the hour set the air, the water and the wetting." },
            PageIntroEntry{ kActivity, "Advanced: the warmth of moving and fighting, and of each kind of fire." },
            PageIntroEntry{ kShelter, "Advanced: what each tent keeps out - its floor, its reach, the rain and the sun." },
            PageIntroEntry{ kCamp, "Advanced: how a camp is laid out on the ground, and the comfort and rest it gives." },
            PageIntroEntry{ kMagic, "Advanced: how much each warming and cooling spell, and Chilled Draught affect temperature." },
            PageIntroEntry{ kConsequences, "Advanced: the damage, slowness and regeneration lost in each stage, and how a faint ends." },
            PageIntroEntry{ kNpcs, "Advanced: how many people near you feel the cold, and what it does to a follower." },
            PageIntroEntry{ kVisual, "Advanced: the screen tint, the camera shake and the forms they use." },
            PageIntroEntry{ kMessages, "Advanced: the text of each stage and cause message, and when a cause speaks. Edit a text to translate it; it cannot hold ; or #." },
            PageIntroEntry{ kThermometer, "Advanced: how often the thermometer line updates, and the bands of the reading." },
            PageIntroEntry{ kPerks, "Advanced: what each Survival and Camping perk adds, and how the two skills rise. Needs Custom Skills Framework." },
        };
        static_assert(kPageIntros.size() == kPages.size(), "every page has its sentence");

        // Ranges: wide enough to reach every sensible value, with the
        // default inside; the reader still validates what is written.
        // Defaults are the shipped Longwinter.ini text (banco D149).
        constexpr std::array kEntries = {
            // --- Player pages (D171): what a player changes by taste or
            // difficulty without knowing the model. Every one has a help line.

            // General Options: difficulty, outcomes, modules.
            P(C(kGeneral, "Geral", "iDificuldade", "Difficulty level", "1",
                  "Basic - forgiving|Intermediate - the default|Realistic - harsh"),
                "How hard the climate is on you. Basic: milder weather, half the harm, heat does nothing. "
                "Intermediate: the last stages make you faint. Realistic: harsher weather, more harm, the cold can kill."),
            P(C(kGeneral, "Consequencias", "iDesfechoFrio", "Worst the cold can do", "2",
                  "Only the damage|Fainting at most|Death (lethal level)"),
                "A ceiling on the last cold stage. Death keeps what the difficulty does (only Realistic kills). "
                "Fainting turns that death into a faint. Nothing stops the faint too."),
            P(B(kGeneral, "Consequencias", "bCalorLetal", "Heat can kill (Realistic)", "0"),
                "On the Realistic level the last heat stage can kill. Off, it makes you faint, as on Intermediate."),
            P(B(kGeneral, "Consequencias", "bLigado", "Cold and heat penalties", "1"),
                "Every penalty of cold and heat: damage, slowness, regeneration and casting. "
                "Off, your temperature is still tracked and shown."),
            P(B(kGeneral, "Desmaio", "bResgate", "Rescue after fainting", "1"),
                "After a faint the screen goes black, hours pass, and you wake rescued nearby or where you fell. "
                "Off, a faint is only the fall and a short fade."),
            P(B(kGeneral, "Desmaio", "bAntesDaMorte", "Lethal level: faint before death", "1"),
                "Where the cold or heat can kill, you faint first, and only a failed rescue kills. "
                "Off, the last stage kills on the spot."),
            P(B(kGeneral, "Desmaio", "bCaixaAoAcordar", "On waking: a message box (off: a notification)", "1"),
                "On waking from a faint, a message box tells what happened, the hours that passed and the gold taken. "
                "Off, a notification in the corner."),
            P(B(kGeneral, "NPCs", "bLigado", "NPCs feel the cold", "0"),
                "The people near you and your followers feel the cold too. They never die of it."),
            P(B(kGeneral, "CSF", "bLigado", "Survival and Camping skills", "1"),
                "Two skills that rise as you endure the cold and make camp, with perks to buy. "
                "Needs Custom Skills Framework and Longwinter_CSF.esp; without them the rest of Longwinter runs."),

            // Interface Options: what shows on screen.
            P(B(kInterface, "Visual", "bBarra", "Temperature bar", "1"),
                "The temperature bar at the top of the screen. It hides itself when you are comfortable and dry. "
                "Turn it off if it conflicts with ENB, ReShade or Community Shaders."),
            P(B(kInterface, "Visual", "bEfeitoEstagio", "Stage effect in Active Effects", "1"),
                "The stage you are in shows in Active Effects, with what it is doing to you, and so do frostbite, "
                "wet clothes and exposure debt while they last. It only shows."),
            P(B(kInterface, "Visual", "bMensagem", "Stage messages", "1"),
                "A message in the corner when your stage gets worse or better."),
            P(B(kInterface, "Visual", "bMensagemCor", "Colored messages", "0"),
                "Stage messages in blue for cold and orange for heat. Turn it off if you see raw font tags."),
            P(F(kInterface, "Visual", "fMensagemIntervaloSeg", "Seconds between messages", "30", 0.0f, 300.0f, 5.0f, 0),
                "The same stage is not announced twice within this many seconds."),
            P(B(kInterface, "Visual", "bTela", "Screen tint", "1"),
                "A pale blue or orange tint on the screen in the three deepest stages of each side."),
            P(B(kInterface, "Visual", "bTremor", "Camera shake", "1"),
                "A short camera shake in the two deepest stages of each side."),
            P(B(kInterface, "Visual", "bSomGelo", "Ice sound", "1"),
                "A sound of ice each time the cold screen tint deepens or eases in the deepest stages, with the shake."),
            P(B(kInterface, "Visual", "bSinalFrio", "Cold sign on the body", "1"),
                "In Cold or colder, or wet in a place below zero, your character rubs their arms against the cold now "
                "and then - only standing still with nothing in hand, never in or just after a fight or with an enemy near."),
            P(B(kInterface, "Marcadores", "bMarcadores", "Markers for other mods", "1"),
                "Hidden effects on you that other mods can read: feeling cold, feeling hot, soaked. Animation packs "
                "use them through the optional patches. They show nothing and do nothing by themselves."),
            P(B(kInterface, "Visual", "bDesmaioFade", "Fade to black on fainting", "1"),
                "The screen fades to black when the heat knocks you down."),
            P(B(kInterface, "Visual", "bBeber", "Drinking animation", "1"),
                "You raise an ethereal mug and drink when the Chilled Draught takes effect."),
            P(B(kInterface, "Visual", "bBeberCaneca", "Ethereal mug in the drink", "1"),
                "The drink shows the conjured mug instead of a potion bottle."),
            P(B(kInterface, "Thermometer", "bThermometerWidget", "Thermometer widget", "1"),
                "Beside the temperature bar, the temperature of the place you are in, as your body feels it, and a "
                "word for it. It hides in menus and on loading screens, like the bar."),
            P(B(kInterface, "Thermometer", "bBodyWidget", "Body widget", "1"),
                "Your body temperature and the name of your stage, in a box like the thermometer's. It hides with the bar."),
            P(F(kInterface, "Thermometer", "fThermometerWidgetX", "Thermometer widget: left edge (screen fraction)", "0.60",
                  0.0f, 1.0f, 0.01f, 2),
                "Where the thermometer widget sits across the screen: 0 is the left edge, 1 the right."),
            P(F(kInterface, "Thermometer", "fThermometerWidgetY", "Thermometer widget: top edge (pixels)", "38", 0.0f, 2000.0f,
                  1.0f, 0),
                "How far down from the top of the screen the thermometer widget sits, in pixels."),
            P(C(kInterface, "Thermometer", "iBodyWidgetPlace", "Body widget place", "0",
                  "Below the thermometer|Beside the thermometer|Its own place"),
                "Where the body widget goes. Below or beside the thermometer, it follows it, and with the thermometer widget "
                "off it takes the thermometer's place. Its own place uses the two settings below."),
            P(F(kInterface, "Thermometer", "fBodyWidgetX", "Body widget: left edge (screen fraction)", "0.60", 0.0f, 1.0f, 0.01f, 2),
                "With the body widget in its own place: where it sits across the screen, 0 the left edge, 1 the right."),
            P(F(kInterface, "Thermometer", "fBodyWidgetY", "Body widget: top edge (pixels)", "72", 0.0f, 2000.0f, 1.0f, 0),
                "With the body widget in its own place: how far down from the top of the screen it sits, in pixels."),
            // Conserto rodada 10 C (D344): the cold and heat bar and the wetness bar.
            P(F(kInterface, "Thermometer", "fBarX", "Cold and heat bar: centre (screen fraction)", "0.50", 0.0f, 1.0f, 0.01f, 2),
                "Where the cold and heat bar sits across the screen: its centre, 0 the left edge, 1 the right."),
            P(F(kInterface, "Thermometer", "fBarY", "Cold and heat bar: top edge (pixels)", "40", 0.0f, 2000.0f, 1.0f, 0),
                "How far down from the top of the screen the cold and heat bar sits, in pixels."),
            P(B(kInterface, "Thermometer", "bWetBarOwnPlace", "Wetness bar in its own place", "0"),
                "Off, the wetness bar sits right under the cold and heat bar and moves with it. On, it uses the two "
                "settings below."),
            P(F(kInterface, "Thermometer", "fWetBarX", "Wetness bar: centre (screen fraction)", "0.50", 0.0f, 1.0f, 0.01f, 2),
                "With the wetness bar in its own place: where it sits across the screen, its centre, 0 the left edge, 1 the right."),
            P(F(kInterface, "Thermometer", "fWetBarY", "Wetness bar: top edge (pixels)", "58", 0.0f, 2000.0f, 1.0f, 0),
                "With the wetness bar in its own place: how far down from the top of the screen it sits, in pixels."),
            P(B(kInterface, "Thermometer", "bThermometerEnabled", "Reading power", "1"),
                "Gives you the lesser power Read the Elements: the place and where it is going, your body, your clothes "
                "against cold and wind, the water in them, your shelter and the fire near you."),
            P(Key(kInterface, "Leitura", "iTecla", "Reading key", "0"),
                "A key that shows the same reading as the power. No key by default."),
            P(C(kInterface, "Leitura", "iForma", "Reading shows as", "0", "One message box|A notification per line"),
                "The reading in one box you close (the game waits), or one short notification per line."),
            P(B(kInterface, "Causas", "bVento", "Message: the wind cuts", "1"),
                "A short message when a strong wind cuts through clothes that do not keep it out."),
            P(B(kInterface, "Causas", "bSuor", "Message: sweating", "1"),
                "A short message when too many layers trap the heat in a warm place."),
            P(B(kInterface, "Causas", "bMolhado", "Message: wet clothes freezing", "1"),
                "A short message when wet clothes in the cold, away from a fire, are freezing on you."),
            P(C(kInterface, "Thermometer", "iThermometerMode", "Thermometer shows", "2",
                  "A bar only|A number only|The bar and the number"),
                "What the thermometer line shows: a bar from cold to heat, the number, or both."),
            P(B(kInterface, "Thermometer", "bThermometerAlways", "Thermometer line by itself", "0"),
                "The thermometer line also shows by itself, when your temperature changes."),
            P(B(kInterface, "Thermometer", "bThermometerShowSheltered", "Thermometer when sheltered", "1"),
                "The thermometer also shows while you are sheltered."),

            // Camp Options: the blueprint and its keys.
            P(B(kCampPlayer, "Acampamento", "bBlueprint", "Blueprint before pitching", "1"),
                "The pitch power first shows the camp as a silhouette ahead of you, and builds it only when you confirm. "
                "Off, the camp goes up at once."),
            P(Key(kCampPlayer, "Acampamento", "iTeclaConfirmar", "Confirm key", "18"),
                "Builds the camp where the blueprint stands."),
            P(Key(kCampPlayer, "Acampamento", "iTeclaGirarEsquerda", "Turn left key", "47"),
                "Turns the blueprint to the left."),
            P(Key(kCampPlayer, "Acampamento", "iTeclaGirarDireita", "Turn right key", "48"),
                "Turns the blueprint to the right."),
            P(Key(kCampPlayer, "Acampamento", "iTeclaCancelar", "Cancel key", "14"),
                "Puts the blueprint away. Drawing a weapon, opening a menu or combat also cancel."),
            P(B(kCampPlayer, "Acampamento", "bRoda", "Camp wheel", "1"),
                "A key opens a wheel with the camp kits you and the followers near you carry. "
                "Pick a piece with the mouse and click; Esc or the key again closes it. Needs the SKSE Menu Framework."),
            P(Key(kCampPlayer, "Acampamento", "iTeclaRoda", "Camp wheel key", "37"),
                "Opens and closes the camp wheel."),

            // Guide Options (Fase 18, D317-D323): the first run.
            P(B(kGuide, "Inicio", "bLigado", "First-run messages", "1"),
                "The welcome, the guide book and the first-time hints, each once per save. Off, none shows, and turning it back on later still shows what was not seen."),
            P(B(kGuide, "Inicio", "bBoasVindas", "Welcome message", "1"),
                "On the first load of a save with Longwinter, a short box on what the mod does and where to learn more."),
            P(B(kGuide, "Inicio", "bLivro", "Guide book on the first load", "1"),
                "Puts Notes for the Long Winter in your pack on the first load of a save. The Status page gives another copy."),
            P(B(kGuide, "Inicio", "bAvisos", "First-time hints", "1"),
                "A short hint the first time something happens: the cold, the wet, a fire, a tent, a faint. Off, every hint is off."),
            P(C(kGuide, "Inicio", "iForma", "How a hint shows", "0", "A message box|A notification"),
                "A message box waits for you to read it. A notification shows in the corner and goes."),
            P(B(kGuide, "Inicio", "bAvisoDano", "Warn when the cold starts to wound", "1"),
                "When the cold starts to take your health, a warning in the same form as the hints. Not a first-time hint: it comes back."),
            P(F(kGuide, "Inicio", "fAvisoDanoIntervaloSeg", "Cold wound warning: seconds between", "120", 0.0f, 3600.0f, 10.0f, 0),
                "The least time between two cold wound warnings."),
            P(B(kGuide, "Inicio", "bAvisoFrio", "Hint: first real cold", "1"),
                "The first time you get cold, a hint on getting warm again."),
            P(B(kGuide, "Inicio", "bAvisoMolhado", "Hint: first time wet", "1"),
                "The first time your clothes are wet, a hint on drying off."),
            P(B(kGuide, "Inicio", "bAvisoAbrigo", "Hint: first time out of the weather", "1"),
                "The first time you are under a roof or in a tent, a hint on shelter."),
            P(B(kGuide, "Inicio", "bAvisoFogueira", "Hint: first campfire", "1"),
                "The first campfire you light, a hint on fire and the cooking pot."),
            P(B(kGuide, "Inicio", "bAvisoTenda", "Hint: first camp pitched", "1"),
                "The first camp you pitch with a tent, a hint on comfort and packing up."),
            P(B(kGuide, "Inicio", "bAvisoDesmaio", "Hint: first faint", "1"),
                "After your first faint, a hint on what happened."),
            P(B(kGuide, "Inicio", "bAvisoPericia", "Hint: first skill perk", "1"),
                "The first perk point of a Longwinter skill, a hint on opening its tree."),
            P(B(kGuide, "Inicio", "bAvisoCalor", "Hint: first overheating", "1"),
                "The first time you are too warm, a hint on shedding a layer."),
            P(B(kGuide, "Inicio", "bAvisoKit", "Hint: first camp kit", "1"),
                "The first camp kit in your pack, a box on how to make camp."),
            P(F(kGuide, "Inicio", "fEsperaAposCargaSeg", "Seconds after loading before a message", "8", 0.0f, 120.0f, 1.0f, 0),
                "After a load, the first-run messages wait this many seconds of play."),
            P(F(kGuide, "Inicio", "fIntervaloSeg", "Seconds between two hints", "45", 0.0f, 600.0f, 5.0f, 0),
                "Two hints never show closer than this, so they do not pile up."),

            // --- Advanced pages: the model's numbers.

            // Advanced: Model (clothing weights, model rates, the tick).
            F(kModel, "Tique", "fSegundos", "Seconds between updates", "3", 0.5f, 10.0f, 0.5f, 1),
            F(kModel, "Roupa", "fPesoCorpo", "Body zone weight", "0.50", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Roupa", "fPesoCabeca", "Head zone weight", "0.15", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Roupa", "fPesoMaos", "Hands zone weight", "0.15", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Roupa", "fPesoPes", "Feet zone weight", "0.20", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Modelo", "fTaxaEsfriar", "Cooling rate", "0.022", 0.0f, 0.2f, 0.001f, 3),
            F(kModel, "Modelo", "fTaxaAquecer", "Warming rate (back to comfort)", "0.035", 0.0f, 0.2f, 0.001f, 3),
            F(kModel, "Modelo", "fTaxaCalor", "Warming rate (into the heat)", "0.019", 0.0f, 0.2f, 0.001f, 3),
            F(kModel, "Modelo", "fAgravoMolhado", "Wet: extra cold", "0.55", 0.0f, 2.0f, 0.05f, 2),
            F(kModel, "Modelo", "fPerdaPorMolhado", "Wet: insulation lost", "1.0", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Modelo", "fPerdaMolhadoCurva", "Wet: loss curve exponent", "1.5", 0.5f, 4.0f, 0.1f, 1),
            F(kModel, "Modelo", "fMolhadoResfriaCalor", "Wet: cooling in the warm", "0.30", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Modelo", "fRoupaNaAgua", "In water: insulation kept", "0.00", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Modelo", "fVolumeLimiar", "Bulk threshold", "60", 0.0f, 200.0f, 5.0f, 0),
            F(kModel, "Modelo", "fVolumeFator", "Bulk penalty per point", "0.004", 0.0f, 0.05f, 0.001f, 3),
            F(kModel, "Modelo", "fDividaAcumulo", "Exposure debt build-up", "0.02", 0.0f, 0.5f, 0.01f, 2),
            F(kModel, "Modelo", "fDividaDecaimento", "Exposure debt decay", "0.08", 0.0f, 1.0f, 0.01f, 2),
            F(kModel, "Modelo", "fCalorQuedaPorDistancia", "Fire heat falloff", "0.125", 0.0f, 1.0f, 0.005f, 3),
            F(kModel, "Modelo", "fTetoFogo", "Fire warmth ceiling", "36", 0.0f, 90.0f, 1.0f, 1),
            F(kModel, "Modelo", "fCalorRetidoMaximo", "Heat trapped by clothing, max", "0.75", 0.0f, 2.0f, 0.05f, 2),
            F(kModel, "Modelo", "fCalorRetidoMeia", "Heat trapped, half point", "128", 1.0f, 200.0f, 1.0f, 0),
            F(kModel, "Modelo", "fDescansoBonusAquecer", "Rested: faster warming", "0.5", 0.0f, 2.0f, 0.05f, 2),
            F(kModel, "Modelo", "fDescansoReducaoDivida", "Rested: slower debt", "0.5", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Modelo", "fIsolamentoTeto", "Most cold clothing can block", "0.88", 0.0f, 1.0f, 0.01f, 2),
            F(kModel, "Modelo", "fExtremoInicio", "Extreme cold in the open from", "-58", -200.0f, 0.0f, 1.0f, 0),
            F(kModel, "Modelo", "fExtremoPleno", "Extreme cold whole at", "-68", -200.0f, 0.0f, 1.0f, 0),
            F(kModel, "Modelo", "fExtremoAlvo", "Extreme cold pulls the body to", "-100", -100.0f, 0.0f, 1.0f, 0),
            F(kModel, "Modelo", "fExtremoFreio", "Extreme cold: how much clothing slows it", "6", 0.0f, 30.0f, 0.5f, 1),
            F(kModel, "Modelo", "fMolhadoSemRecuperar", "Wet: no warming from", "0.30", 0.0f, 2.0f, 0.05f, 2),
            F(kModel, "Modelo", "fMolhadoFrioLimiar", "Wet: cold below", "0", -50.0f, 30.0f, 1.0f, 0),
            F(kModel, "Modelo", "fMolhadoCalorLimiar", "Wet: heat that lets you warm", "5", 0.0f, 50.0f, 1.0f, 0),
            F(kModel, "Modelo", "fCustoSecarMaximo", "Drying: most body heat it costs", "30", 0.0f, 100.0f, 1.0f, 0),
            F(kModel, "Modelo", "fCustoSecarMeia", "Drying: rate per minute paying half the cost", "0.048", 0.0f, 0.6f, 0.002f, 3),
            F(kModel, "Modelo", "fChoqueNado", "Cold water: shock on the target", "22", 0.0f, 60.0f, 1.0f, 0),
            F(kModel, "Modelo", "fEsfriarAguaGelida", "Cold water: cooling, soaked", "3", 1.0f, 10.0f, 0.5f, 1),
            F(kModel, "Modelo", "fEsfriarAguaGelidaPlena", "Cold water: cooling, frigid", "6", 1.0f, 15.0f, 0.5f, 1),

            // Weather & Water.
            F(kWeather, "Celula", "fInteriorHabitado", "Inhabited interior", "0", -50.0f, 50.0f, 1.0f, 0),
            F(kWeather, "Celula", "fInteriorBrando", "Mild interior", "-5", -50.0f, 50.0f, 1.0f, 0),
            F(kWeather, "Celula", "fInteriorFrio", "Cold interior", "-15", -50.0f, 50.0f, 1.0f, 0),
            F(kWeather, "Celula", "fInteriorMinaQuente", "Hot mine interior", "76", 0.0f, 120.0f, 1.0f, 0),
            F(kWeather, "Celula", "fInteriorPadrao", "Other interior", "-5", -50.0f, 50.0f, 1.0f, 0),
            F(kWeather, "Celula", "fLuzAmplitude", "Interior light range", "20", 0.0f, 60.0f, 1.0f, 0),
            F(kWeather, "Celula", "fExteriorAmeno", "Mild exterior", "10", -50.0f, 50.0f, 1.0f, 0),
            F(kWeather, "Celula", "fCalorRegiaoVulcanica", "Volcanic region warmth", "34", 0.0f, 100.0f, 1.0f, 0),
            F(kWeather, "Celula", "fCalorTermas", "Hot spring air warmth", "30", 0.0f, 100.0f, 1.0f, 0),
            F(kWeather, "Celula", "fEscalaCalorRegional", "Regional heat multiplier", "1", 0.0f, 2.0f, 0.05f, 0),
            F(kWeather, "Celula", "fAguaVulcanica", "Volcanic water temperature", "35", 0.0f, 80.0f, 1.0f, 0),
            F(kWeather, "Celula", "fExteriorAmplitudeNeve", "Cold per snow share", "59.74", 0.0f, 120.0f, 0.5f, 2),
            F(kWeather, "Celula", "fTempoNeve", "Snowy weather", "-43", -100.0f, 20.0f, 1.0f, 0),
            F(kWeather, "Celula", "fTempoChuva", "Rainy weather", "-8", -50.0f, 20.0f, 1.0f, 0),
            F(kWeather, "Celula", "fTempoAgradavel", "Pleasant weather", "3", -20.0f, 30.0f, 1.0f, 0),
            F(kWeather, "Celula", "fNoite", "Night, cloudy", "-20", -60.0f, 0.0f, 1.0f, 0),
            F(kWeather, "Celula", "fNoiteLimpa", "Night, clear sky", "-28", -60.0f, 0.0f, 1.0f, 0),
            F(kWeather, "Celula", "fHoraNoiteInicio", "Night starts (hour)", "20", 0.0f, 24.0f, 0.5f, 1),
            F(kWeather, "Celula", "fHoraNoiteFim", "Night ends (hour)", "6", 0.0f, 24.0f, 0.5f, 1),
            F(kWeather, "Celula", "fVentoMax", "Strongest wind", "75", 0.0f, 150.0f, 1.0f, 0),
            F(kWeather, "Celula", "fSolDia", "Sun on a clear day", "8", 0.0f, 30.0f, 1.0f, 0),
            F(kWeather, "Celula", "fSolVentoAnula", "Wind that cancels the sun", "0.6", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fTetoNeve", "Snow holds the place under", "-55", -150.0f, 100.0f, 1.0f, 0),
            F(kWeather, "Celula", "fTetoNeveRegiao", "Snowy region: snow holds the place under", "-75", -150.0f, 100.0f, 1.0f, 0),
            F(kWeather, "Celula", "fTetoNeveRegiaoFracao", "Snowy region from share", "0.45", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fTetoChuva", "Rain holds the place under", "-28", -150.0f, 100.0f, 1.0f, 0),
            F(kWeather, "Celula", "fChuvaAmenaFracao", "Mild region: snow share under", "0.30", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fChuvaAmenaMinutos", "Mild region: minutes of rain to full cold", "15", 0.0f, 120.0f, 1.0f, 0),
            F(kWeather, "Celula", "fTetoChuvaAmeno", "Mild region: rain first holds the place under", "0", -150.0f, 100.0f, 1.0f, 0),
            F(kWeather, "Celula", "fUmidadeAmenaPeso", "Mild region: wetness felt when just wet", "0.0", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fAguaInteiraInicio", "Water wetness whole from (place)", "-15", -100.0f, 50.0f, 1.0f, 0), // D337
            F(kWeather, "Celula", "fAguaInteiraPlena", "Water wetness whole at (place)", "-25", -100.0f, 50.0f, 1.0f, 0),
            F(kWeather, "Celula", "fNeveChaoTeto", "Snowy ground: place cold down to", "-39", -60.0f, 0.0f, 1.0f, 0),
            F(kWeather, "Celula", "fNeveChaoInicio", "Snowy ground: share where it starts", "0.10", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fNeveChaoCheio", "Snowy ground: share where it is full", "0.70", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fMarGeladoTeto", "Cold sea: place cold down to", "-30", -60.0f, 0.0f, 1.0f, 0),
            F(kWeather, "Celula", "fMarAbertoInicio", "Cold sea: open water share where it starts", "0.20", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fMarAbertoCheio", "Cold sea: open water share where it is full", "0.70", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fGeloFlutuanteCheio", "Cold sea: ice pieces nearby for full cold", "24", 1.0f, 200.0f, 1.0f, 0),
            F(kWeather, "Celula", "fGeloFlutuanteRaioMetros", "Cold sea: ice counted within (m)", "58.5", 0.0f, 150.0f, 0.5f, 1),
            F(kWeather, "Celula", "fRelaxamentoPorSegundo", "Place temperature drift per second", "0", 0.0f, 5.0f, 0.05f, 2),
            F(kWeather, "Agua", "fAguaBase", "Water temperature", "-12", -100.0f, 20.0f, 1.0f, 0),
            F(kWeather, "Agua", "fAguaAmplitudeNeve", "Water cold per snow share", "-70", -150.0f, 0.0f, 1.0f, 0),
            F(kWeather, "Umidade", "fMolharChuva", "Wetting in rain", "0.020", 0.0f, 0.1f, 0.001f, 3),
            F(kWeather, "Umidade", "fMolharNeve", "Wetting in wet snow", "0.016", 0.0f, 0.05f, 0.001f, 3),
            F(kWeather, "Umidade", "fSecar", "Drying rate", "0.004", 0.0f, 0.05f, 0.001f, 3),
            F(kWeather, "Umidade", "fSecarVedacaoFreio", "Sealed clothing dries slower", "0.6", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fSecarPorCalor", "Drying by heat", "0.10", 0.0f, 0.5f, 0.01f, 2),
            F(kWeather, "Umidade", "fSecarFrioInicio", "Cold slows drying from", "0", -50.0f, 30.0f, 1.0f, 0),
            F(kWeather, "Umidade", "fSecarFrioPleno", "Cold drying slowest at", "-25", -100.0f, 0.0f, 1.0f, 0),
            F(kWeather, "Umidade", "fSecarFrioMinimo", "Drying left in deep cold", "0.15", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fSecarVento", "Wind speeds drying", "2", 0.0f, 10.0f, 0.1f, 1),
            F(kWeather, "Umidade", "fSecarSol", "Sun speeds drying", "0.35", 0.0f, 2.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fSecarInterior", "Drying indoors", "0.55", 0.0f, 2.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fSecarChuvaAr", "Drying in the rain air", "0", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fSecarNeveAr", "Drying in the snow air", "0.15", 0.0f, 1.0f, 0.05f, 2),
            B(kWeather, "Umidade", "bMolhandoNaoSeca", "No drying while getting wet", "1"),
            F(kWeather, "Umidade", "fFogoSeca", "Fire damage dries (share per hit)", "0.35", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fFogoSecaPiso", "Fire never dries below", "0", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fFogoSecaTrava", "Fire drying: seconds between hits", "4", 0.0f, 60.0f, 1.0f, 0),
            F(kWeather, "Umidade", "fNeveUmidaAcima", "Snow is wet from", "-5", -60.0f, 30.0f, 1.0f, 0),
            F(kWeather, "Umidade", "fNeveSecaAbaixo", "Snow is dry below", "-25", -100.0f, 0.0f, 1.0f, 0),
            F(kWeather, "Umidade", "fNeveSecaFator", "Dry snow wetting left", "0.02", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fTetoNeveMolhado", "Snow wets up to", "0.60", 0.0f, 1.0f, 0.01f, 2), // D342
            F(kWeather, "Umidade", "fNivelUmido", "Damp from", "0.05", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fNivelMolhado", "Wet from", "0.27", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fNivelEncharcado", "Soaked from", "0.73", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fNivelHisterese", "Level drops after", "0.03", 0.0f, 0.5f, 0.01f, 2),
            F(kWeather, "Umidade", "fAguaPesFundo", "Water at the feet from (m)", "0.05", 0.0f, 3.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fAguaPernasFundo", "Water at the legs from (m)", "0.25", 0.0f, 3.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fAguaTroncoFundo", "Water at the torso from (m)", "0.90", 0.0f, 3.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fAguaCabecaFundo", "Water at the head from (m)", "1.55", 0.0f, 3.0f, 0.05f, 2),
            F(kWeather, "Umidade", "fAguaPesTeto", "Feet in water wet up to", "0.10", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fAguaPernasTeto", "Legs in water wet up to", "0.35", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fAguaTroncoTeto", "Torso in water wet up to", "0.75", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fAguaCabecaTeto", "Head in water wet up to", "1.0", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fAguaPesTaxa", "Feet in water wetting", "0.005", 0.0f, 0.1f, 0.001f, 3),
            F(kWeather, "Umidade", "fAguaPernasTaxa", "Legs in water wetting", "0.010", 0.0f, 0.1f, 0.001f, 3),
            F(kWeather, "Umidade", "fAguaTroncoTaxa", "Torso in water wetting", "0.020", 0.0f, 0.1f, 0.001f, 3),
            F(kWeather, "Umidade", "fAguaCabecaTaxa", "Head in water wetting", "0.050", 0.0f, 0.2f, 0.001f, 3),

            // Activity & Fire.
            F(kActivity, "Atividade", "fAndar", "Walking warmth", "0", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Atividade", "fCorrer", "Running warmth", "5", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Atividade", "fDisparar", "Sprinting warmth", "12", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Atividade", "fCombate", "Fighting warmth", "8", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Atividade", "fNadar", "Swimming warmth", "2", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Calor", "fGrande", "Large fire", "60", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fLava", "Nearby lava warmth", "54", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fMedio", "Medium fire", "40", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fPequeno", "Small fire", "25", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fOutro", "Other heat source", "15", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fRaioBuscaMetros", "Heat search radius (m)", "15", 1.0f, 50.0f, 1.0f, 0),

            // Shelter.
            F(kShelter, "Abrigo", "fImprovisadaPiso", "Makeshift tent floor", "-80", -150.0f, 50.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fImprovisadaRaioMetros", "Makeshift tent radius (m)", "2.0", 0.5f, 10.0f, 0.25f, 2),
            F(kShelter, "Abrigo", "fImprovisadaFrenteMetros", "Makeshift tent front (m)", "2.0", 0.0f, 10.0f, 0.25f, 2),
            F(kShelter, "Abrigo", "fImprovisadaLadoMetros", "Makeshift tent: stations outside at (m)", "1.95", 0.5f, 12.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fBasicaPiso", "Small tent floor", "-80", -150.0f, 50.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fBasicaRaioMetros", "Small tent radius (m)", "3.25", 0.5f, 10.0f, 0.25f, 2),
            F(kShelter, "Abrigo", "fBasicaFrenteMetros", "Small tent front (m)", "2.5", 0.0f, 10.0f, 0.25f, 2),
            F(kShelter, "Abrigo", "fBasicaLadoMetros", "Small tent: stations outside at (m)", "4.2", 0.5f, 12.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fAvancadaPiso", "Medium tent floor", "-60", -150.0f, 50.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fAvancadaRaioMetros", "Medium tent radius (m)", "4.0", 0.5f, 10.0f, 0.25f, 2),
            F(kShelter, "Abrigo", "fAvancadaFrenteMetros", "Medium tent front (m)", "3.25", 0.0f, 10.0f, 0.25f, 2),
            F(kShelter, "Abrigo", "fAvancadaLadoMetros", "Medium tent: stations outside at (m)", "5.5", 0.5f, 12.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fEspecialPiso", "Large tent floor", "-37", -150.0f, 50.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fEspecialRaioMetros", "Large tent radius (m)", "4.5", 0.5f, 10.0f, 0.25f, 2),
            F(kShelter, "Abrigo", "fEspecialFrenteMetros", "Large tent front (m)", "3.75", 0.0f, 10.0f, 0.25f, 2),
            F(kShelter, "Abrigo", "fEspecialLadoMetros", "Large tent: stations outside at (m)", "6.3", 0.5f, 12.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fEnceradaDeslocaPiso", "Waxed: floor shift", "-2", -20.0f, 20.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fEnceradaBarraChuva", "Waxed: rain kept out", "1.0", 0.0f, 1.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fEnceradaSecar", "Waxed: drying", "0.004", 0.0f, 0.05f, 0.001f, 3),
            F(kShelter, "Abrigo", "fForradaDeslocaPiso", "Lined: floor shift", "2", -20.0f, 20.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fForradaBarraChuva", "Lined: rain kept out", "0.0", 0.0f, 1.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fForradaSecar", "Lined: drying", "0.002", 0.0f, 0.05f, 0.001f, 3),
            F(kShelter, "Abrigo", "fSolBasico", "Sun on tents, Basic level", "0", 0.0f, 60.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fSolIntermediario", "Sun on tents, Intermediate level", "0", 0.0f, 60.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fSolRealista", "Sun on tents, Realistic level", "20", 0.0f, 60.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fEnceradaRetemSol", "Waxed: sun held", "0", 0.0f, 1.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fForradaRetemSol", "Lined: sun held", "1", 0.0f, 1.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fSimplesDeslocaPiso", "Plain: floor shift", "-3", -20.0f, 20.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fSimplesBarraChuva", "Plain: rain kept out", "0.0", 0.0f, 1.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fSimplesSecar", "Plain: drying", "0.002", 0.0f, 0.05f, 0.001f, 3),
            F(kShelter, "Abrigo", "fSimplesRetemSol", "Plain: sun held", "0", 0.0f, 1.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fEnceradaVedaVento", "Waxed: wind kept out", "1.0", 0.0f, 1.0f, 0.05f, 2),
            F(kShelter, "Abrigo", "fForradaVedaVento", "Lined: wind kept out", "1.0", 0.0f, 1.0f, 0.01f, 2),
            F(kShelter, "Abrigo", "fSimplesVedaVento", "Plain: wind kept out", "0.93", 0.0f, 1.0f, 0.01f, 2),
            B(kShelter, "Abrigo", "bEnceradaSoltaMolhado", "Waxed: wet clothes warm inside", "0"),
            B(kShelter, "Abrigo", "bForradaSoltaMolhado", "Lined: wet clothes warm inside", "1"),
            B(kShelter, "Abrigo", "bSimplesSoltaMolhado", "Plain: wet clothes warm inside", "0"),

            // Camp.
            F(kCamp, "Acampamento", "fGrupoRaioMetros", "Followers' materials within (m)", "25", 1.0f, 100.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fLenhaFogueira", "Firewood to build a campfire", "2", 0.0f, 20.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fLenhaAcender", "Firewood to light a campfire", "4", 0.0f, 20.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fFogueiraQueimaHoras", "Campfire burns (game hours)", "8", 0.0f, 48.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fFogueiraSomeDias", "Unlit campfire lasts (game days)", "3", 0.0f, 30.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fPanelaRaioFogueira", "Cooking pot reaches a fire within (m)", "3", 0.5f, 15.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fFogueiraExistenteMetros", "A fire within (m) stands for the camp fire", "10", 0.0f, 50.0f, 1.0f, 0), // D328
            F(kCamp, "Acampamento", "fRaioMetros", "Camp radius (m)", "15", 1.0f, 100.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fFogueiraFolgaMetros", "Fire distance from tent (m)", "1.0", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fEstacaoFolgaMetros", "Station distance from tent (m)", "1.5", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fPanelaRecolherMetros", "Cooking pot taken back within (m)", "1.0", 0.0f, 5.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fPanelaRecuoMetros", "Cooking pot distance from the fire (m)", "1.7", 0.0f, 5.0f, 0.1f, 1), // D301
            B(kCamp, "Acampamento", "bLuzNaTenda", "Lantern inside the tent", "1"),
            C(kCamp, "Acampamento", "iModeloTenda", "Tent model", "1", "Nordic tents|Longwinter tents"), // D278, D352
            F(kCamp, "Acampamento", "fLuzAlturaMetros", "Lantern light height (m)", "0.4", 0.0f, 2.0f, 0.1f, 1),
            F(kCamp, "Acampamento", "fEstacaoPassoMetros", "Space between stations (m)", "1.5", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fSemTendaMetros", "Distance with no tent (m)", "1.5", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fBlueprintDistanciaMetros", "Blueprint distance ahead (m)", "2.0", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fRodaRaio", "Camp wheel radius (pixels at 1080p)", "230", 120.0f, 400.0f, 10.0f, 0),
            F(kCamp, "Acampamento", "fBlueprintDistanciaMaximaMetros", "Farthest camp spot (m)", "20", 1.0f, 100.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fPegadaFogueiraMetros", "Campfire footprint (m)", "0.6", 0.0f, 3.0f, 0.1f, 1),
            F(kCamp, "Acampamento", "fPegadaEstacaoMetros", "Station footprint (m)", "0.8", 0.0f, 3.0f, 0.1f, 1),
            F(kCamp, "Acampamento", "fInclinacaoMaximaGraus", "Steepest ground (degrees)", "20", 0.0f, 60.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fObstaculoMetros", "Tallest obstacle (m)", "0.4", 0.0f, 3.0f, 0.1f, 1),
            F(kCamp, "Acampamento", "fPortaDesnivelMetros", "Tent door above or below its center (m)", "0.3", 0.0f, 3.0f, 0.1f, 1), // D305
            F(kCamp, "Acampamento", "fGiroGrausPorSegundo", "Turn speed (degrees/s)", "90", 10.0f, 360.0f, 10.0f, 0),
            F(kCamp, "Acampamento", "fConfortoFogueira", "Campfire comfort", "3", 0.0f, 20.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fSegundosPorPontoConforto", "Rest seconds per comfort point", "1440", 0.0f, 3600.0f, 60.0f, 0),
            F(kCamp, "Acampamento", "fDescansoGanho", "Rest gain per second", "1", 0.0f, 10.0f, 0.1f, 1),

            // Magic.
            F(kMagic, "Magia", "fPeleNovato", "Skin, Novice", "10", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fPeleAprendiz", "Skin, Apprentice", "20", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fPeleAdepto", "Skin, Adept", "30", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fVentoNovato", "Cooling wind, Novice", "10", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fVentoAprendiz", "Cooling wind, Apprentice", "20", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fVentoAdepto", "Cooling wind, Adept", "30", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fVentoSeguraNovato", "Cooling wind hold share, Novice", "0.40", 0.0f, 1.0f, 0.05f, 2),
            F(kMagic, "Magia", "fVentoSeguraAprendiz", "Cooling wind hold share, Apprentice", "0.70", 0.0f, 1.0f, 0.05f, 2),
            F(kMagic, "Magia", "fVentoSeguraAdepto", "Cooling wind hold share, Adept", "1.00", 0.0f, 1.0f, 0.05f, 2),
            F(kMagic, "Magia", "fAlivioNovato", "Soothing relief, Novice", "15", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAlivioAprendiz", "Soothing relief, Apprentice", "25", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAlivioAdepto", "Soothing relief, Adept", "35", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAlivioRebote", "Relief: debt per degree", "1", 0.0f, 5.0f, 0.1f, 1),
            F(kMagic, "Magia", "fAlivioRecarga", "Relief: seconds before it works again", "60", 0.0f, 600.0f, 5.0f, 0),
            F(kMagic, "Magia", "fBebida", "Cold drink", "20", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAbrigoMenorHoras", "Lesser shelter, game hours", "2", 0.0f, 24.0f, 0.5f, 1),
            F(kMagic, "Magia", "fAbrigoMaiorHoras", "Greater shelter, game hours", "8", 8.0f, 48.0f, 1.0f, 0),
            F(kMagic, "Magia", "fConjuradoDistanciaMetros", "Conjured shelter, meters ahead", "1", 0.0f, 10.0f, 0.5f, 1), // D331
            F(kMagic, "Magia", "fConfortoMaior", "Greater camp comfort", "8", 0.0f, 30.0f, 0.5f, 1),
            // Fase 16 (D286-D290).
            F(kMagic, "Magia", "fProtecaoAgua", "Rainward: share of the wetting stopped", "0.75", 0.0f, 1.0f, 0.05f, 2),
            F(kMagic, "Magia", "fSecarCusto", "Steam Dry: degrees per full soak", "15", 0.0f, 60.0f, 1.0f, 0),
            B(kMagic, "Magia", "bVentoSegura", "Cooling wind holds the body near fire", "1"),
            F(kMagic, "Magia", "fResistFrioGraus", "Resist Frost: degrees per 100%", "40", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fResistFrioTeto", "Resist Frost: highest percent counted", "85", 0.0f, 100.0f, 5.0f, 0),
            // Fase 15 (D280-D284): hot food and drink.
            B(kMagic, "Comida", "bLigado", "Hot food and drink warm you", "1"),
            B(kMagic, "Comida", "bNoBasico", "Hot food and drink at the Basic level", "0"),
            F(kMagic, "Comida", "fComidaCalor", "Hot food: warmth", "10", 0.0f, 50.0f, 1.0f, 0),
            F(kMagic, "Comida", "fComidaHoras", "Hot food: game hours", "2", 0.0f, 24.0f, 0.25f, 2),
            F(kMagic, "Comida", "fComidaTetoHoras", "Hot food: most hours after eating again", "2", 0.0f, 48.0f, 0.25f, 2),
            F(kMagic, "Comida", "fBebidaCalor", "Hot drink: warmth", "5", 0.0f, 50.0f, 1.0f, 0),
            F(kMagic, "Comida", "fBebidaHoras", "Hot drink: game hours", "1", 0.0f, 24.0f, 0.25f, 2),
            F(kMagic, "Comida", "fBebidaTetoHoras", "Hot drink: most hours after drinking again", "1", 0.0f, 48.0f, 0.25f, 2),
            T(kMagic, "Comida", "sComidas", "Hot foods (Plugin|FormID list)", "Skyrim.esm|0EBA01, Skyrim.esm|0F4314, Skyrim.esm|0F4315, Skyrim.esm|0F431B, Skyrim.esm|0F431C, Skyrim.esm|0F431D, Skyrim.esm|0F431E, Skyrim.esm|0F4320, Skyrim.esm|0EBA02, HearthFires.esm|00353D, HearthFires.esm|00353E, Dragonborn.esm|03CD5B"),
            T(kMagic, "Comida", "sBebidas", "Hot drinks (Plugin|FormID list)", "Longwinter_Core.esp|000929"),
            T(kMagic, "Comida", "sBebidasAlcoolicas", "Additional alcoholic drinks (Plugin|FormID list)", ""),
            B(kMagic, "Comida", "bImpulsoLigado", "Immediate food and drink effects", "1"),
            B(kMagic, "Comida", "bCartaoCalor", "Show Longwinter warmth in the SkyUI inventory", "1"),
            F(kMagic, "Comida", "fImpulsoComidaQuente", "Hot food: immediate warming", "4", 0.0f, 20.0f, 0.5f, 1),
            F(kMagic, "Comida", "fImpulsoBebidaQuente", "Hot drink: immediate warming", "3", 0.0f, 20.0f, 0.5f, 1),
            F(kMagic, "Comida", "fImpulsoAlcool", "Alcohol: immediate warming", "2", 0.0f, 10.0f, 0.5f, 1),
            F(kMagic, "Comida", "fImpulsoRefrescante", "Refreshing food: immediate cooling", "2", 0.0f, 5.0f, 0.5f, 1),
            F(kMagic, "Comida", "fImpulsoTetoCalor", "Food and drink: warming ceiling", "64", 0.0f, 69.0f, 1.0f, 0),
            F(kMagic, "Comida", "fImpulsoPisoRefrescante", "Refreshing food: cooling floor", "25", 0.0f, 50.0f, 1.0f, 0),
            T(kMagic, "Comida", "sRefrescantes", "Refreshing items (Plugin|FormID list)", "HearthFires.esm|003534, HearthFires.esm|00353B"),

            // Consequences.
            F(kConsequences, "Consequencias", "fDanoCongelando", "Damage while Freezing", "0.002", 0.0f, 0.05f, 0.001f, 3),
            F(kConsequences, "Consequencias", "fDanoHipotermia", "Damage in Hypothermia", "0.008", 0.0f, 0.05f, 0.001f, 3),
            F(kConsequences, "Consequencias", "fDanoPisoVida", "Cold damage health floor", "0.10", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fDanoPisoMargem", "No health regen this close to the floor", "0.02", 0.0f, 0.5f, 0.01f, 2),
            F(kConsequences, "Consequencias", "fCongelamentoPenalidadeVida", "Frostbite health lost", "0.15", 0.0f, 0.9f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fMagickaFrioInicio", "Magicka: cold starts at", "25", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fMagickaFrioPleno", "Magicka: cold full at", "90", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fMagickaFrioMaximo", "Magicka regen lost at full", "0.5", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fStaminaFrioInicio", "Stamina: cold starts at", "25", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fStaminaFrioPleno", "Stamina: cold full at", "90", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fStaminaFrioMaximo", "Stamina regen lost at full", "0.5", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fConjuracaoCalorInicio", "Casting delay: heat starts at", "50", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fConjuracaoCalorPleno", "Casting delay: heat full at", "100", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fConjuracaoCalorMaximo", "Casting delay at full (s)", "0.5", 0.0f, 3.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fDividaReferencia", "Debt that halves recovery", "100", 1.0f, 500.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fDividaPisoRecuperacao", "Slowest recovery", "0.4", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fDividaAvisoLeve", "Debt warning, light", "25", 0.0f, 500.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fDividaAvisoPesada", "Debt warning, heavy", "100", 0.0f, 500.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fDesmaioIntervalo", "Seconds between faints", "30", 5.0f, 300.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fVolumeTeto", "Bulk penalty cap", "0.5", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fLentidaoFrioInicio", "Cold slowness starts at", "50", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fLentidaoFrioPleno", "Cold slowness full at", "90", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fLentidaoFrioMaximo", "Cold slowness at full", "0.79", 0.0f, 1.0f, 0.01f, 2),
            F(kConsequences, "Consequencias", "fLentidaoCalorInicio", "Heat slowness starts at", "50", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fLentidaoCalorPleno", "Heat slowness full at", "90", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Consequencias", "fLentidaoCalorMaximo", "Heat slowness at full", "0.79", 0.0f, 1.0f, 0.01f, 2),
            B(kConsequences, "Consequencias", "bCombateSuspende", "Fights hold the penalties back", "1"),
            F(kConsequences, "Consequencias", "fArcoEscala", "Bow draw penalty scale", "1.0", 0.0f, 3.0f, 0.1f, 1),
            B(kConsequences, "Consequencias", "bRefrescarVelocidade", "Refresh speed with a weight nudge", "1"),
            F(kConsequences, "Consequencias", "fDesmaioEmpurrao", "Faint push", "0.0", 0.0f, 100.0f, 1.0f, 1),
            F(kConsequences, "Desmaio", "fAldeiaChance", "Cold: settlement rescue chance", "0.60", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fAldeiaAlcance", "Cold: settlement reach (m)", "1000", 0.0f, 5000.0f, 50.0f, 0),
            F(kConsequences, "Desmaio", "fEstradaChance", "Cold: road rescue chance", "0.35", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fEstradaAlcance", "Cold: road reach (m)", "40", 0.0f, 200.0f, 5.0f, 0),
            F(kConsequences, "Desmaio", "fSeguidorChance", "Follower standing: added chance", "0.30", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fSeguidorAlcance", "Follower reach (m)", "30", 0.0f, 200.0f, 5.0f, 0),
            F(kConsequences, "Desmaio", "fChanceTeto", "Rescue chance cap", "0.95", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fRouboChance", "Robbed when not rescued on a road", "1.0", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fRouboOuroMin", "Gold taken, least", "0.25", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fRouboOuroMax", "Gold taken, most", "0.60", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fMorteChance", "Death when not rescued (lethal level)", "0.35", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fCalorChance", "Heat: rescue chance near shade, water or exit", "0.70", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fCalorAguaAlcance", "Heat: water reach (m)", "60", 0.0f, 300.0f, 5.0f, 0),
            F(kConsequences, "Desmaio", "fCalorSombraAlcance", "Heat: shade reach (m)", "40", 0.0f, 300.0f, 5.0f, 0),
            F(kConsequences, "Desmaio", "fCalorSaidaAlcance", "Heat: exit door reach (m)", "150", 0.0f, 1000.0f, 10.0f, 0),
            F(kConsequences, "Desmaio", "fCalorSeguidorAlcance", "Heat: follower carries reach x", "2.0", 1.0f, 5.0f, 0.5f, 1),
            F(kConsequences, "Desmaio", "fTelaPreta", "Black screen (s)", "6", 1.0f, 30.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fQueda", "Fall before the black (s)", "3", 0.0f, 15.0f, 0.5f, 1),
            F(kConsequences, "Desmaio", "fVoltaDoPreto", "Fade back from black (s)", "3", 0.0f, 15.0f, 0.5f, 1),
            // Fase 14: the blackout (D260), the stage skills (D256), frostbite (D257).
            B(kConsequences, "Desmaio", "bBlackoutPrimeiraPessoa", "First person: fade to black, no fall", "1"),
            B(kConsequences, "Desmaio", "bQuedaAnimada", "Third person: the fall animation", "1"), // D315
            F(kConsequences, "Desmaio", "fBlackout", "First person: fade to black (s)", "3", 0.5f, 15.0f, 0.5f, 1),
            F(kConsequences, "Consequencias", "fRegenVidaComFrio", "Health regeneration lost in Cold", "0.10", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fPericiaCombateCongelando", "Combat and magic skills lost, Freezing", "10", 0.0f, 100.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fPericiaCombateHipotermia", "Combat and magic skills lost, Hypothermia", "30", 0.0f, 100.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fPericiaCombateMorte", "Combat and magic skills lost, Dying of cold", "60", 0.0f, 100.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fPericiaLadinoCongelando", "Lockpicking and pickpocket lost, Freezing", "30", 0.0f, 100.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fPericiaLadinoHipotermia", "Lockpicking and pickpocket lost, Hypothermia", "60", 0.0f, 100.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fPericiaLadinoMorte", "Lockpicking and pickpocket lost, Dying of cold", "100", 0.0f, 100.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fPericiaFurtividadeFalaHipotermia", "Sneak and speech lost, Hypothermia", "30", 0.0f, 100.0f, 5.0f, 0),
            F(kConsequences, "Consequencias", "fPericiaFurtividadeFalaMorte", "Sneak and speech lost, Dying of cold", "60", 0.0f, 100.0f, 5.0f, 0),
            B(kConsequences, "Ulceracao", "bLigado", "Frostbite by body part", "1"),
            I(kConsequences, "Ulceracao", "iTeto", "Frostbite: highest grade", "3", 1.0f, 10.0f),
            F(kConsequences, "Ulceracao", "fLimiar", "Frostbite: cold depth where it can strike", "70", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Ulceracao", "fIntervalo", "Frostbite: seconds between draws", "60", 5.0f, 600.0f, 5.0f, 0),
            F(kConsequences, "Ulceracao", "fChance", "Frostbite: chance per bare part, per draw", "0.10", 0.0f, 1.0f, 0.01f, 2),
            F(kConsequences, "Ulceracao", "fChanceResgate", "Frostbite: chance on a cold faint", "0.50", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Ulceracao", "fCuraSegundos", "Frostbite: warm seconds to heal a grade", "300", 0.0f, 3600.0f, 30.0f, 0),
            F(kConsequences, "Ulceracao", "fCuraLimiar", "Frostbite: heals while the cold is under", "25", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Ulceracao", "fCorpoRegen", "Frostbite, body: regeneration lost per grade", "0.15", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Ulceracao", "fCabecaFala", "Frostbite, head: speech lost per grade", "10", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Ulceracao", "fCabecaMagia", "Frostbite, head: magic skills lost per grade", "10", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Ulceracao", "fMaosArmas", "Frostbite, hands: combat skills lost per grade", "10", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Ulceracao", "fMaosLadino", "Frostbite, hands: lockpicking and pickpocket lost per grade", "20", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Ulceracao", "fMaosArco", "Frostbite, hands: bow draw lost per grade", "0.05", 0.0f, 1.0f, 0.01f, 2),
            F(kConsequences, "Ulceracao", "fMaosConjuracao", "Frostbite, hands: casting delay per grade (s)", "0.15", 0.0f, 2.0f, 0.05f, 2),
            F(kConsequences, "Ulceracao", "fPesVelocidade", "Frostbite, feet: movement lost per grade", "0.10", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Ulceracao", "fPesFurtividade", "Frostbite, feet: sneak lost per grade", "10", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fHorasMin", "Hours passed, least", "2", 0.0f, 24.0f, 0.5f, 1),
            F(kConsequences, "Desmaio", "fHorasMax", "Hours passed, most", "6", 0.0f, 24.0f, 0.5f, 1),
            F(kConsequences, "Desmaio", "fCorpoNoLugarFrio", "Wake where you fell, cold body", "-89", -100.0f, 0.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fCorpoNoLugarCalor", "Wake where you fell, hot body", "89", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fCorpoResgatadoFrio", "Rescued from cold, body", "-55", -100.0f, 0.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fCorpoResgatadoCalor", "Rescued from heat, body", "55", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fUmidadeAgua", "Wetness waking at the water", "0.5", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fIntervaloAposAcordar", "No new faint after waking (s)", "60", 30.0f, 900.0f, 10.0f, 0),
            F(kConsequences, "Desmaio", "fIntervaloAposAcordarNaAgua", "...in the water (s)", "0", 0.0f, 900.0f, 10.0f, 0),
            F(kConsequences, "Desmaio", "fQuedaAckEspera", "Fall clip: wait for it (s)", "2", 0.5f, 5.0f, 0.5f, 1),
            F(kConsequences, "Desmaio", "fQuedaSomJoelhos", "Fall clip: knees sound at (s)", "2.35", 0.0f, 6.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fQuedaVolumeJoelhos", "Fall clip: knees volume", "0.25", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fQuedaSomCorpo", "Fall clip: body sound at (s)", "4.08", 0.0f, 6.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fQuedaVolumeCorpo", "Fall clip: body volume", "0.80", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fQuedaSomAtraso", "Fall clip: late sound dropped (s)", "0.45", 0.0f, 2.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fQuedaEscuro", "Fall clip: black at (s)", "5", 1.0f, 6.0f, 0.25f, 2),
            F(kConsequences, "Desmaio", "fSecoAlcance", "Faint in water: dry ground reach (m)", "150", 10.0f, 500.0f, 10.0f, 0),
            F(kConsequences, "Desmaio", "fSorteioRaio", "Rescue draw: settlements within (m)", "1500", 0.0f, 20000.0f, 100.0f, 0),
            I(kConsequences, "Desmaio", "iSorteioQuantos", "Rescue draw: settlements at most", "3", 1.0f, 10.0f),
            F(kConsequences, "Desmaio", "fSorteioEscala", "Rescue draw: distance scale (m)", "1000", 0.0f, 10000.0f, 50.0f, 0),
            F(kConsequences, "Desmaio", "fPesoEstalagem", "Rescue draw: inn weight", "2.0", 0.0f, 10.0f, 0.5f, 1),
            F(kConsequences, "Desmaio", "fPesoTemplo", "Rescue draw: temple weight", "1.5", 0.0f, 10.0f, 0.5f, 1), // D347
            T(kConsequences, "Desmaio", "sInterioresResgate", "Rescue interiors (location keywords)",
                "LocTypeInn, LocTypeHouse, LocTypeTemple"),
            T(kConsequences, "Desmaio", "sInterioresFora", "Rescue interiors left out (keywords)",
                "LocTypePlayerHouse, LocTypeCemetery, LocTypeJail, LocTypeDungeon, LocTypeCastle"),
            T(kConsequences, "Desmaio", "sLugaresFechados", "Places closed to a rescue (Place>Key)",
                "Skyrim.esm|076F3A>Skyrim.esm|01F259, Skyrim.esm|019429>Skyrim.esm|01BDB3, Skyrim.esm|03444E>Skyrim.esm|01BDB3, Skyrim.esm|0130E9>Skyrim.esm|024029, Skyrim.esm|0130E9>Skyrim.esm|013747, Skyrim.esm|0130E9>Skyrim.esm|0A82B9, HearthFires.esm|004D57, HearthFires.esm|00308A>HearthFires.esm|00305E@100, HearthFires.esm|005209>HearthFires.esm|00BE09@100, HearthFires.esm|00520A>HearthFires.esm|010BEE@100"),

            // NPCs.
            I(kNpcs, "NPCs", "iTetoAtores", "Most NPCs at once", "40", 0.0f, 200.0f),
            I(kNpcs, "NPCs", "iSeguidorBleedout", "Follower at Death stage (0-2)", "1", 0.0f, 2.0f),

            // Visual.
            F(kVisual, "Visual", "fTelaForca1", "Tint strength, stage 1", "0.33", 0.0f, 1.0f, 0.01f, 2),
            F(kVisual, "Visual", "fTelaForca2", "Tint strength, stage 2", "0.66", 0.0f, 1.0f, 0.01f, 2),
            F(kVisual, "Visual", "fTelaForca3", "Tint strength, stage 3", "1.0", 0.0f, 1.0f, 0.01f, 2),
            T(kVisual, "Visual", "sTelaFrio", "Cold tint (Plugin|FormID)", "Skyrim.esm|0B79F8"),
            T(kVisual, "Visual", "sTelaCalor", "Heat tint (Plugin|FormID)", "Skyrim.esm|0B3466"),
            F(kVisual, "Visual", "fTremorForca", "Shake strength", "0.2", 0.0f, 1.0f, 0.05f, 2),
            F(kVisual, "Visual", "fTremorDuracaoSeg", "Shake duration (s)", "1.5", 0.1f, 5.0f, 0.1f, 1),
            F(kVisual, "Visual", "fTremorIntervaloSeg", "Seconds between shakes", "15", 1.0f, 120.0f, 1.0f, 0),
            I(kVisual, "Visual", "iSomGeloNivel", "Ice sound from tint level (2 = Hypothermia)", "2", 1.0f, 3.0f),
            F(kVisual, "Visual", "fSomGeloVolume", "Ice sound volume", "0.8", 0.0f, 1.0f, 0.05f, 2),
            T(kVisual, "Visual", "sSomGelo", "Ice sound (Plugin|FormID)", "Skyrim.esm|03E5CC"),
            T(kVisual, "Visual", "sDesmaioImod", "Faint fade (Plugin|FormID)", "Skyrim.esm|0F756D"),
            T(kVisual, "Visual", "sBeberIdle", "Drinking idle (Plugin|FormID)", "Skyrim.esm|0D33B0"),
            T(kVisual, "Visual", "sBeberObjeto", "Drinking object (Plugin|FormID)", "Skyrim.esm|0D36C8"), // D291
            F(kVisual, "Visual", "fBeberCanecaSeg", "Ethereal mug: seconds it stays", "8", 0.0f, 60.0f, 1.0f, 0), // D291
            F(kVisual, "Visual", "fBeberGuardarSeg", "Drink: wait for the hands down (s)", "3", 0.0f, 10.0f, 0.5f, 1), // D311
            F(kVisual, "Visual", "fBeberIdleSeg", "Drink: idle let go after (s)", "5.7", 0.5f, 10.0f, 0.05f, 2),   // D311, D345
            F(kVisual, "Visual", "fSinalFrioIntervaloSeg", "Seconds between cold signs", "120", 5.0f, 600.0f, 5.0f, 0),
            F(kVisual, "Visual", "fSinalFrioDepoisLutaSeg", "Cold sign: seconds after a fight", "30", 0.0f, 300.0f, 5.0f, 0),
            F(kVisual, "Visual", "fSinalFrioPerigoMetros", "Cold sign: enemy within (m)", "30", 0.0f, 200.0f, 5.0f, 0),
            F(kVisual, "Visual", "fSinalFrioParadoSeg", "Cold sign: seconds standing still", "3", 0.0f, 30.0f, 0.5f, 1),
            F(kVisual, "Visual", "fSinalFrioMaosParadoSeg", "Warm hands: seconds after stopping", "6", 5.0f, 10.0f, 0.5f, 1),
            F(kVisual, "Visual", "fSinalFrioCarenciaSeg", "Cold sign: grace after a door, load or menu", "10", 0.0f, 120.0f, 1.0f, 0),
            F(kVisual, "Visual", "fSinalFrioGestoSeg", "Cold sign: seconds a step can break it", "15", 0.0f, 60.0f, 1.0f, 0),
            B(kVisual, "Visual", "bSinalCalor", "Experimental heat gesture (restart to enable)", "0"),
            B(kVisual, "Visual", "bSinalCalorEmMovimento", "Brow wipe during movement (restart to enable)", "0"),
            F(kVisual, "Visual", "fSinalCalorIntervaloSeg", "Seconds between heat gestures", "30",
                Apply::kHeatGestureIntervalMin, Apply::kHeatGestureIntervalMax, 1.0f, 0),
            F(kVisual, "Marcadores", "fFrioTermometro", "Marker: feels cold at or below", "-10", -200.0f, 200.0f, 1.0f, 0),
            F(kVisual, "Marcadores", "fCalorTermometro", "Marker: feels hot at or above", "25", -200.0f, 200.0f, 1.0f, 0),
            F(kVisual, "Marcadores", "fHistereseTermometro", "Marker: thermometer margin", "3", 0.0f, 50.0f, 0.5f, 1),
            F(kVisual, "Marcadores", "fHistereseCorpo", "Marker: body margin (cold off)", "2", 0.0f, 50.0f, 0.5f, 1),
            F(kVisual, "Marcadores", "fEncharcado", "Marker: soaked from wetness", "0.73", 0.0f, 1.0f, 0.01f, 2),
            F(kVisual, "Marcadores", "fHistereseUmidade", "Marker: wetness margin", "0.05", 0.0f, 0.5f, 0.01f, 2),
            T(kVisual, "Visual", "sSinalFrioIdle", "Cold sign idle (Plugin|FormID)", "Skyrim.esm|019793"),
            T(kVisual, "Visual", "sSinalFrioIdleFogo", "Cold sign idle by a fire (Plugin|FormID)", "Skyrim.esm|0E8642"), // D306

            // Messages.
            T(kMessages, "Visual", "sMensagemMortePiora", "Dying of cold, worse", "You are freezing to death. Get warm now."),
            T(kMessages, "Visual", "sMensagemHipotermiaPiora", "Hypothermia, worse", "Hypothermia. Your body is failing in the cold."),
            T(kMessages, "Visual", "sMensagemHipotermiaMelhora", "Hypothermia, better", "You are still dangerously cold."),
            T(kMessages, "Visual", "sMensagemCongelandoPiora", "Freezing, worse", "You are freezing."),
            T(kMessages, "Visual", "sMensagemCongelandoMelhora", "Freezing, better", "The worst of the cold is passing."),
            T(kMessages, "Visual", "sMensagemComFrioPiora", "Cold, worse", "You are cold."),
            T(kMessages, "Visual", "sMensagemComFrioMelhora", "Cold, better", "You are warming up, but still cold."),
            T(kMessages, "Visual", "sMensagemFrescoPiora", "Chilly, worse", "You feel a chill."),
            T(kMessages, "Visual", "sMensagemFrescoMelhora", "Chilly, better", "You are almost comfortable again."),
            T(kMessages, "Visual", "sMensagemMornoPiora", "Comfortable, worse", "You feel comfortable."),
            T(kMessages, "Visual", "sMensagemMornoMelhora", "Comfortable, better", "You are comfortable again."),
            T(kMessages, "Visual", "sMensagemQuentePiora", "Warm, worse", "You are warm."),
            T(kMessages, "Visual", "sMensagemQuenteMelhora", "Warm, better", "You are cooling down, but still warm."),
            T(kMessages, "Visual", "sMensagemSuperaquecidoPiora", "Overheated, worse", "You are overheating."),
            T(kMessages, "Visual", "sMensagemSuperaquecidoMelhora", "Overheated, better", "The worst of the heat is passing."),
            T(kMessages, "Visual", "sMensagemExaustaoPiora", "Heat exhaustion, worse", "Heat exhaustion. You need to cool down."),
            T(kMessages, "Visual", "sMensagemExaustaoMelhora", "Heat exhaustion, better", "You are still dangerously hot."),
            T(kMessages, "Visual", "sMensagemDesmaioPiora", "Fainting, worse", "You are about to collapse from the heat."),
            // Fase 13 (D254): the three cause messages and their lock.
            T(kMessages, "Causas", "sVento", "Cause: the wind cuts", "The wind cuts through your clothes."),
            T(kMessages, "Causas", "sSuor", "Cause: sweating", "You are sweating under too many layers."),
            T(kMessages, "Causas", "sMolhado", "Cause: wet clothes freezing", "Your wet clothes are freezing on you."),
            F(kMessages, "Causas", "fIntervaloSeg", "Cause message: seconds before it repeats", "180", 0.0f, 3600.0f, 10.0f, 0),
            F(kMessages, "Causas", "fVentoForte", "Cause: strong wind (raw wind)", "30", 0.0f, 200.0f, 1.0f, 0),
            F(kMessages, "Causas", "fVedacaoBaixa", "Cause: sealing that lets the wind in", "0.50", 0.0f, 1.0f, 0.05f, 2),
            F(kMessages, "Causas", "fSuorExtra", "Cause: heat trapped that is sweat", "5", 0.0f, 100.0f, 0.5f, 1),
            T(kMessages, "Inicio", "sLivro", "Guide book added", "Notes for the Long Winter has been added to your pack."),
            T(kMessages, "Inicio", "sBoasVindas", "Welcome text", "Longwinter\\n\\nFrom now on the cold, the wind and the wet are part of the road. Dress in layers, keep dry, and find a roof or make camp before the night takes your warmth. Too many clothes in the heat work against you too.\\n\\nNotes for the Long Winter, in your pack, tells you how it all works. Your camping powers are in the Powers menu, and Read the Elements tells you what the weather is doing to you."),
            T(kMessages, "Inicio", "sAvisoFrio", "Hint: cold", "You are cold. Warm clothes, a fire or a roof will bring your warmth back. The longer you stay cold, the longer it takes to recover. Read the Elements, in your Powers, shows what is chilling you."),
            T(kMessages, "Inicio", "sAvisoDano", "Warning: the cold wounds", "The cold is wounding you. Get to a fire or under a roof, or it will bring you down."),
            T(kMessages, "Inicio", "sAvisoMolhado", "Hint: wet", "You are wet. Wet clothes lose much of their warmth, and in the cold they freeze. Dry off by a fire or under a roof. An outer layer that keeps out the wind keeps out the rain too."),
            T(kMessages, "Inicio", "sAvisoAbrigo", "Hint: out of the weather", "You are out of the weather. Under a roof the wind, the rain and the snow cannot reach you, and your clothes start to dry. A tent of your own does the same wherever you camp."),
            T(kMessages, "Inicio", "sAvisoFogueira", "Hint: campfire", "Your campfire is lit. Stand close to warm up and dry off. It burns for some hours and then goes out. Put a cooking pot over it to cook hot food and drinks that ease the cold for a while."),
            T(kMessages, "Inicio", "sAvisoTenda", "Hint: camp", "Your camp is up. Time spent in it leaves you with Camp Comfort, and while it lasts you warm up faster. A fire and stations beside the tent add to it. Use Pack Up Camp, or activate the tent, to take it down."),
            T(kMessages, "Inicio", "sAvisoDesmaio", "Hint: faint", "You fainted. When the cold or the heat is too much, your body gives out, and you wake hours later, weak, where you fell or wherever someone carried you. Mind your warmth before it comes to that."),
            T(kMessages, "Inicio", "sAvisoPericia", "Hint: skill perk", "You can choose a Longwinter perk. Cast Survival Skill or Camping Skill, in your Powers, to open its tree."),
            T(kMessages, "Inicio", "sAvisoCalor", "Hint: too warm", "You are too warm. The clothes that save you in the snow hold heat by a fire or in the sun. Take a layer off, find shade or get into the water."),

            // Thermometer.
            F(kThermometer, "Thermometer", "fThermometerUpdateSec", "Seconds between updates", "5.0", 1.0f, 60.0f, 0.5f, 1),
            F(kThermometer, "Thermometer", "fThermometerWidgetScale", "Widget letter size", "2", 1.0f, 6.0f, 1.0f, 0),
            // Fase 13 (D252, D253): the reading's trend and bands.
            F(kThermometer, "Leitura", "fTendenciaSeg", "Reading: seconds the trend looks back", "30", 3.0f, 600.0f, 3.0f, 0),
            F(kThermometer, "Leitura", "fTendenciaPasso", "Reading: change that is a trend", "2.0", 0.1f, 50.0f, 0.5f, 1),
            F(kThermometer, "Leitura", "fAqueceLeve", "Reading: insulation, lightly warm", "15", 0.0f, 200.0f, 1.0f, 0),
            F(kThermometer, "Leitura", "fAqueceMedio", "Reading: insulation, warm", "35", 0.0f, 200.0f, 1.0f, 0),
            F(kThermometer, "Leitura", "fAqueceMuito", "Reading: insulation, very warm", "55", 0.0f, 200.0f, 1.0f, 0),
            F(kThermometer, "Leitura", "fVedaPouco", "Reading: sealing, a little wind", "0.20", 0.0f, 1.0f, 0.05f, 2),
            F(kThermometer, "Leitura", "fVedaMetade", "Reading: sealing, about half", "0.40", 0.0f, 1.0f, 0.05f, 2),
            F(kThermometer, "Leitura", "fVedaMuito", "Reading: sealing, most wind", "0.60", 0.0f, 1.0f, 0.05f, 2),

            // Perks (CSF).
            F(kPerks, "CSF", "fPerkTenacidade", "Tenacity perk", "6.0", 0.0f, 20.0f, 0.5f, 1),
            F(kPerks, "CSF", "fPerkVedacaoSurv", "Sealing perk", "0.08", 0.0f, 0.3f, 0.01f, 2),
            F(kPerks, "CSF", "fPerkGoleAquecido", "Warm Sip: extra warmth from hot drinks", "8.0", 0.0f, 20.0f, 0.5f, 1),
            F(kPerks, "CSF", "fPerkFogueira", "Hearth perk", "4.0", 0.0f, 12.0f, 0.5f, 1),
            F(kPerks, "CSF", "fPerkDescanso", "Rest perk", "0.06", 0.0f, 0.2f, 0.01f, 2),
            F(kPerks, "CSF", "fPerkAbrigo", "Conjured shelter", "12.0", 0.0f, 24.0f, 1.0f, 1),
            F(kPerks, "CSF", "fPerkRainwise", "Rainwise: share of rain stopped", "0.15", 0.0f, 1.0f, 0.01f, 2),
            F(kPerks, "CSF", "fPerkTrailCook", "Trail Cook: extra immediate warmth from food", "0.25", 0.0f, 1.0f, 0.01f, 2),
            F(kPerks, "CSF", "fPerkDryGear", "Dry Gear: extra drying from your campfire", "0.25", 0.0f, 1.0f, 0.01f, 2),
            F(kPerks, "CSF", "fPerkSeasonedRest", "Seasoned Rest: extra duration after sleep", "0.20", 0.0f, 0.2f, 0.01f, 2),
            // Fase 17 (D294-D297): how the skills rise.
            B(kPerks, "CSF", "bAvisoNivel", "Show the skill level-up message", "1"),
            I(kPerks, "CSF", "iNivelInicial", "Skill: starting level", "15", 0.0f, 99.0f),
            I(kPerks, "CSF", "iNivelMaximo", "Skill: top level", "100", 1.0f, 100.0f),
            I(kPerks, "CSF", "iNiveisPorPonto", "Skill: levels per perk point", "25", 1.0f, 100.0f),
            F(kPerks, "CSF", "fXpPorNivel", "Skill: experience per level", "1.0", 0.1f, 20.0f, 0.1f, 1),
            F(kPerks, "CSF", "fXpPorNivelPasso", "Skill: extra experience per level gained", "0.0", 0.0f, 2.0f, 0.01f, 2),
            F(kPerks, "CSF", "fXpFrioPorMinuto", "Survival: experience per minute in the cold", "0.5", 0.0f, 10.0f, 0.1f, 1),
            F(kPerks, "CSF", "fXpFrioTetoDia", "Survival: most cold experience per game day", "10.0", 0.0f, 100.0f, 1.0f, 0),
            F(kPerks, "CSF", "fXpMontar", "Camping: experience for pitching a camp", "3.0", 0.0f, 20.0f, 0.5f, 1),
            F(kPerks, "CSF", "fTravaMontarHoras", "Camping: game hours between paid camps", "12.0", 0.0f, 72.0f, 1.0f, 0),
            F(kPerks, "CSF", "fXpFogueira", "Camping: experience for lighting a fire", "3.0", 0.0f, 20.0f, 0.5f, 1),
            F(kPerks, "CSF", "fTravaFogueiraHoras", "Camping: game hours between paid fires", "6.0", 0.0f, 72.0f, 1.0f, 0),
            F(kPerks, "CSF", "fXpDormir", "Camping: experience for a night in your tent", "3.0", 0.0f, 20.0f, 0.5f, 1),
        };

        constexpr std::array kExcluded = {
            ExcludedSetting{ "Debug", "*",
                "diagnostic logging and test-harness hooks (bDumpTick, bScanNearby, bLogCost, "
                "iCustoACadaTiques, iNivel, sMarca, sAcampamento)" },
            ExcludedSetting{ "NPCs", "iSeguidorRefresco", "value 2 is for testing and can leave the nudge on a follower" },
            ExcludedSetting{ "Tique", "fDeltaMaximo", "numerical guard: a stall longer than this counts as this" },
            ExcludedSetting{ "Consequencias", "fPassoMinimo", "write granularity of the penalties, not a balance value" },
            ExcludedSetting{ "Consequencias", "fRefrescoCarga", "size of the speed-refresh nudge, an engine workaround" },
            ExcludedSetting{ "Material", "*", "free-form override table (Name = insulation, sealing, volume)" },
        };

        bool SameName(std::string_view a, std::string_view b)
        {
            if (a.size() != b.size()) {
                return false;
            }
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
                    return false;
                }
            }
            return true;
        }
    }

    std::span<const std::string_view> SettingsPages()
    {
        return kPages;
    }

    std::span<const SettingEntry> SettingsCatalog()
    {
        return kEntries;
    }

    std::span<const ExcludedSetting> ExcludedSettings()
    {
        return kExcluded;
    }

    bool IsExcludedSetting(std::string_view section, std::string_view key)
    {
        for (const auto& excluded : kExcluded) {
            if (SameName(excluded.section, section) && (excluded.key == "*" || SameName(excluded.key, key))) {
                return true;
            }
        }
        return false;
    }

    std::string_view PageIntro(std::string_view page)
    {
        for (const auto& intro : kPageIntros) {
            if (SameName(intro.page, page)) {
                return intro.intro;
            }
        }
        return {};
    }

    SettingTier PageTier(std::string_view page)
    {
        for (const auto& entry : kEntries) {
            if (SameName(entry.page, page)) {
                return entry.tier;
            }
        }
        return SettingTier::Advanced;
    }

    std::vector<std::string_view> SettingChoices(const SettingEntry& entry)
    {
        std::vector<std::string_view> out;
        if (entry.kind != SettingKind::Choice || entry.choices.empty()) {
            return out;
        }
        std::string_view rest = entry.choices;
        while (true) {
            const auto bar = rest.find('|');
            out.push_back(rest.substr(0, bar));
            if (bar == std::string_view::npos) {
                break;
            }
            rest.remove_prefix(bar + 1);
        }
        return out;
    }

    std::vector<std::int32_t> PageEntryIndices(std::string_view page)
    {
        std::vector<std::int32_t> out;
        for (std::size_t i = 0; i < kEntries.size(); ++i) {
            if (SameName(kEntries[i].page, page)) {
                out.push_back(static_cast<std::int32_t>(i));
            }
        }
        return out;
    }

    const SettingEntry* FindSetting(std::string_view section, std::string_view key)
    {
        for (const auto& entry : kEntries) {
            if (SameName(entry.section, section) && SameName(entry.key, key)) {
                return &entry;
            }
        }
        return nullptr;
    }
}
