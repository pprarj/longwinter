#include "Mapper/SettingsCatalog.h"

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
            return { page, section, key, label, K::Key, def, 0.0f, 255.0f, 1.0f, 0 };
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

        constexpr std::array kPages = { kGeneral, kInterface, kCampPlayer, kModel, kWeather, kActivity, kShelter,
            kCamp, kMagic, kConsequences, kNpcs, kVisual, kMessages, kThermometer, kPerks };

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
                  "Nothing past the damage|Fainting at most|Death where the level allows"),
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
            P(B(kGeneral, "CSF", "bLigado", "Custom Skills perks", "0"),
                "The Survival and Camping skills. Needs Custom Skills Framework and Longwinter_CSF.esp."),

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
            P(B(kInterface, "Visual", "bDesmaioFade", "Fade to black on fainting", "1"),
                "The screen fades to black when the heat knocks you down."),
            P(B(kInterface, "Visual", "bBeber", "Drinking animation", "0"),
                "You raise a bottle and drink when the Chilled Draught takes effect."),
            P(B(kInterface, "Thermometer", "bThermometerEnabled", "Thermometer power", "0"),
                "Gives you the lesser power Check Temperature, which shows your body temperature on screen."),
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
            F(kModel, "Modelo", "fPerdaPorMolhado", "Wet: insulation lost", "0.50", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Modelo", "fVolumeLimiar", "Bulk threshold", "60", 0.0f, 200.0f, 5.0f, 0),
            F(kModel, "Modelo", "fVolumeFator", "Bulk penalty per point", "0.004", 0.0f, 0.05f, 0.001f, 3),
            F(kModel, "Modelo", "fDividaAcumulo", "Exposure debt build-up", "0.02", 0.0f, 0.5f, 0.01f, 2),
            F(kModel, "Modelo", "fDividaDecaimento", "Exposure debt decay", "0.08", 0.0f, 1.0f, 0.01f, 2),
            F(kModel, "Modelo", "fCalorQuedaPorDistancia", "Fire heat falloff", "0.125", 0.0f, 1.0f, 0.005f, 3),
            F(kModel, "Modelo", "fCalorRetidoMaximo", "Heat trapped by clothing, max", "0.5", 0.0f, 2.0f, 0.05f, 2),
            F(kModel, "Modelo", "fCalorRetidoMeia", "Heat trapped, half point", "64", 1.0f, 200.0f, 1.0f, 0),
            F(kModel, "Modelo", "fDescansoBonusAquecer", "Rested: faster warming", "0.5", 0.0f, 2.0f, 0.05f, 2),
            F(kModel, "Modelo", "fDescansoReducaoDivida", "Rested: slower debt", "0.5", 0.0f, 1.0f, 0.05f, 2),
            F(kModel, "Modelo", "fIsolamentoTeto", "Most cold clothing can block", "0.88", 0.0f, 1.0f, 0.01f, 2),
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
            F(kWeather, "Celula", "fInteriorPadrao", "Other interior", "-5", -50.0f, 50.0f, 1.0f, 0),
            F(kWeather, "Celula", "fLuzAmplitude", "Interior light range", "20", 0.0f, 60.0f, 1.0f, 0),
            F(kWeather, "Celula", "fExteriorAmeno", "Mild exterior", "10", -50.0f, 50.0f, 1.0f, 0),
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
            F(kWeather, "Celula", "fCostaFator", "Cold coast: share of the sea", "0.5", 0.0f, 1.0f, 0.05f, 2),
            F(kWeather, "Celula", "fCostaLimiar", "Cold coast from", "-8", -60.0f, 0.0f, 1.0f, 0),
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
            F(kWeather, "Umidade", "fNeveUmidaAcima", "Snow is wet from", "-5", -60.0f, 30.0f, 1.0f, 0),
            F(kWeather, "Umidade", "fNeveSecaAbaixo", "Snow is dry below", "-25", -100.0f, 0.0f, 1.0f, 0),
            F(kWeather, "Umidade", "fNeveSecaFator", "Dry snow wetting left", "0.02", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fNivelUmido", "Damp from", "0.05", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fNivelMolhado", "Wet from", "0.27", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fNivelEncharcado", "Soaked from", "0.73", 0.0f, 1.0f, 0.01f, 2),
            F(kWeather, "Umidade", "fNivelHisterese", "Level drops after", "0.03", 0.0f, 0.5f, 0.01f, 2),

            // Activity & Fire.
            F(kActivity, "Atividade", "fAndar", "Walking warmth", "0", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Atividade", "fCorrer", "Running warmth", "5", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Atividade", "fDisparar", "Sprinting warmth", "12", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Atividade", "fCombate", "Fighting warmth", "8", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Atividade", "fNadar", "Swimming warmth", "2", -20.0f, 40.0f, 1.0f, 0),
            F(kActivity, "Calor", "fGrande", "Large fire", "60", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fMedio", "Medium fire", "40", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fPequeno", "Small fire", "25", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fOutro", "Other heat source", "15", 0.0f, 150.0f, 1.0f, 0),
            F(kActivity, "Calor", "fRaioBuscaMetros", "Heat search radius (m)", "15", 1.0f, 50.0f, 1.0f, 0),

            // Shelter.
            F(kShelter, "Abrigo", "fBasicaPiso", "Basic tent floor", "-80", -150.0f, 50.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fBasicaRaioMetros", "Basic tent radius (m)", "2.0", 0.5f, 10.0f, 0.5f, 1),
            F(kShelter, "Abrigo", "fAvancadaPiso", "Advanced tent floor", "-60", -150.0f, 50.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fAvancadaRaioMetros", "Advanced tent radius (m)", "2.0", 0.5f, 10.0f, 0.5f, 1),
            F(kShelter, "Abrigo", "fEspecialPiso", "Special tent floor", "-37", -150.0f, 50.0f, 1.0f, 0),
            F(kShelter, "Abrigo", "fEspecialRaioMetros", "Special tent radius (m)", "3.5", 0.5f, 10.0f, 0.5f, 1),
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

            // Camp.
            F(kCamp, "Acampamento", "fGrupoRaioMetros", "Followers' materials within (m)", "25", 1.0f, 100.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fLenhaFogueira", "Firewood per campfire", "2", 0.0f, 20.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fRaioMetros", "Camp radius (m)", "15", 1.0f, 100.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fFogueiraFolgaMetros", "Fire distance from tent (m)", "1.0", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fEstacaoFolgaMetros", "Station distance from tent (m)", "1.5", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fEstacaoPassoMetros", "Space between stations (m)", "1.5", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fSemTendaMetros", "Distance with no tent (m)", "1.5", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fBlueprintDistanciaMetros", "Blueprint distance ahead (m)", "2.0", 0.0f, 10.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fBlueprintDistanciaMaximaMetros", "Farthest camp spot (m)", "20", 1.0f, 100.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fPegadaFogueiraMetros", "Campfire footprint (m)", "0.6", 0.0f, 3.0f, 0.1f, 1),
            F(kCamp, "Acampamento", "fPegadaEstacaoMetros", "Station footprint (m)", "0.8", 0.0f, 3.0f, 0.1f, 1),
            F(kCamp, "Acampamento", "fInclinacaoMaximaGraus", "Steepest ground (degrees)", "20", 0.0f, 60.0f, 1.0f, 0),
            F(kCamp, "Acampamento", "fObstaculoMetros", "Tallest obstacle (m)", "0.4", 0.0f, 3.0f, 0.1f, 1),
            F(kCamp, "Acampamento", "fGiroGrausPorSegundo", "Turn speed (degrees/s)", "90", 10.0f, 360.0f, 10.0f, 0),
            F(kCamp, "Acampamento", "fConfortoFogueira", "Campfire comfort", "3", 0.0f, 20.0f, 0.5f, 1),
            F(kCamp, "Acampamento", "fSegundosPorPontoConforto", "Rest seconds per comfort point", "180", 0.0f, 1200.0f, 10.0f, 0),
            F(kCamp, "Acampamento", "fDescansoGanho", "Rest gain per second", "1", 0.0f, 10.0f, 0.1f, 1),

            // Magic.
            F(kMagic, "Magia", "fPeleNovato", "Skin, Novice", "10", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fPeleAprendiz", "Skin, Apprentice", "20", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fPeleAdepto", "Skin, Adept", "30", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fVentoNovato", "Cooling wind, Novice", "10", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fVentoAprendiz", "Cooling wind, Apprentice", "20", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fVentoAdepto", "Cooling wind, Adept", "30", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAlivioNovato", "Soothing relief, Novice", "15", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAlivioAprendiz", "Soothing relief, Apprentice", "25", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAlivioAdepto", "Soothing relief, Adept", "35", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAlivioRebote", "Relief: debt per degree", "1", 0.0f, 5.0f, 0.1f, 1),
            F(kMagic, "Magia", "fBebida", "Cold drink", "20", 0.0f, 100.0f, 1.0f, 0),
            F(kMagic, "Magia", "fAbrigoMenorHoras", "Lesser shelter, game hours", "2", 0.0f, 24.0f, 0.5f, 1),
            F(kMagic, "Magia", "fAbrigoMaiorHoras", "Greater shelter, game hours", "8", 8.0f, 48.0f, 1.0f, 0),
            F(kMagic, "Magia", "fConfortoMaior", "Greater camp comfort", "8", 0.0f, 30.0f, 0.5f, 1),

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
            F(kConsequences, "Consequencias", "fLentidaoCongelando", "Slowness while Freezing", "0.15", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fLentidaoHipotermia", "Slowness in Hypothermia", "0.30", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fLentidaoSuperaquecido", "Slowness while Overheating", "0.15", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fLentidaoExaustao", "Slowness in Heat exhaustion", "0.30", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fLentidaoMorte", "Slowness at Death's door", "0.75", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Consequencias", "fLentidaoDesmaio", "Slowness while Fainting", "0.75", 0.0f, 1.0f, 0.05f, 2),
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
            F(kConsequences, "Desmaio", "fHorasMin", "Hours passed, least", "2", 0.0f, 24.0f, 0.5f, 1),
            F(kConsequences, "Desmaio", "fHorasMax", "Hours passed, most", "6", 0.0f, 24.0f, 0.5f, 1),
            F(kConsequences, "Desmaio", "fCorpoNoLugarFrio", "Wake where you fell, cold body", "-89", -100.0f, 0.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fCorpoNoLugarCalor", "Wake where you fell, hot body", "89", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fCorpoResgatadoFrio", "Rescued from cold, body", "-55", -100.0f, 0.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fCorpoResgatadoCalor", "Rescued from heat, body", "55", 0.0f, 100.0f, 1.0f, 0),
            F(kConsequences, "Desmaio", "fUmidadeAgua", "Wetness waking at the water", "0.5", 0.0f, 1.0f, 0.05f, 2),
            F(kConsequences, "Desmaio", "fIntervaloAposAcordar", "No new faint after waking (s)", "180", 30.0f, 900.0f, 10.0f, 0),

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
            T(kVisual, "Visual", "sDesmaioImod", "Faint fade (Plugin|FormID)", "Skyrim.esm|0F756D"),
            T(kVisual, "Visual", "sBeberIdle", "Drinking idle (Plugin|FormID)", "Skyrim.esm|0D33B0"),

            // Messages.
            T(kMessages, "Visual", "sMensagemMortePiora", "Death, worse", "You are freezing to death. Get warm now."),
            T(kMessages, "Visual", "sMensagemHipotermiaPiora", "Hypothermia, worse", "Hypothermia. Your body is failing in the cold."),
            T(kMessages, "Visual", "sMensagemHipotermiaMelhora", "Hypothermia, better", "You are still dangerously cold."),
            T(kMessages, "Visual", "sMensagemCongelandoPiora", "Freezing, worse", "You are freezing."),
            T(kMessages, "Visual", "sMensagemCongelandoMelhora", "Freezing, better", "The worst of the cold is passing."),
            T(kMessages, "Visual", "sMensagemComFrioPiora", "Cold, worse", "You are cold."),
            T(kMessages, "Visual", "sMensagemComFrioMelhora", "Cold, better", "You are warming up, but still cold."),
            T(kMessages, "Visual", "sMensagemFrescoPiora", "Chilly, worse", "You feel a chill."),
            T(kMessages, "Visual", "sMensagemFrescoMelhora", "Chilly, better", "You are almost warm again."),
            T(kMessages, "Visual", "sMensagemMornoPiora", "Warm, worse", "You feel warm."),
            T(kMessages, "Visual", "sMensagemMornoMelhora", "Warm, better", "You are comfortable again."),
            T(kMessages, "Visual", "sMensagemQuentePiora", "Hot, worse", "You are hot."),
            T(kMessages, "Visual", "sMensagemQuenteMelhora", "Hot, better", "You are cooling down, but still hot."),
            T(kMessages, "Visual", "sMensagemSuperaquecidoPiora", "Overheating, worse", "You are overheating."),
            T(kMessages, "Visual", "sMensagemSuperaquecidoMelhora", "Overheating, better", "The worst of the heat is passing."),
            T(kMessages, "Visual", "sMensagemExaustaoPiora", "Heat exhaustion, worse", "Heat exhaustion. You need to cool down."),
            T(kMessages, "Visual", "sMensagemExaustaoMelhora", "Heat exhaustion, better", "You are still dangerously hot."),
            T(kMessages, "Visual", "sMensagemDesmaioPiora", "Fainting, worse", "You are about to collapse from the heat."),

            // Thermometer.
            F(kThermometer, "Thermometer", "fThermometerUpdateSec", "Seconds between updates", "5.0", 1.0f, 60.0f, 0.5f, 1),

            // Perks (CSF).
            F(kPerks, "CSF", "fPerkTenacidade", "Tenacity perk", "6.0", 0.0f, 20.0f, 0.5f, 1),
            F(kPerks, "CSF", "fPerkVedacaoSurv", "Sealing perk", "0.08", 0.0f, 0.3f, 0.01f, 2),
            F(kPerks, "CSF", "fPerkGoleAquecido", "Warm sip", "8.0", 0.0f, 20.0f, 0.5f, 1),
            F(kPerks, "CSF", "fPerkFogueira", "Hearth perk", "4.0", 0.0f, 12.0f, 0.5f, 1),
            F(kPerks, "CSF", "fPerkDescanso", "Rest perk", "0.06", 0.0f, 0.2f, 0.01f, 2),
            F(kPerks, "CSF", "fPerkAbrigo", "Conjured shelter", "12.0", 0.0f, 24.0f, 1.0f, 1),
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
