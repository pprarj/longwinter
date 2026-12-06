#include "Apply/Faint.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

namespace Longwinter::Apply
{
    ClosedPlaceList ParseClosedPlaces(std::string_view text)
    {
        ClosedPlaceList out;
        const auto trim = [](std::string_view s) {
            while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
                s.remove_prefix(1);
            }
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
                s.remove_suffix(1);
            }
            return s;
        };
        while (!text.empty()) {
            const auto comma = text.find(',');
            const std::string_view item = trim(text.substr(0, comma));
            text = comma == std::string_view::npos ? std::string_view{} : text.substr(comma + 1);
            if (item.empty()) {
                continue;
            }
            const auto arrow = item.find('>');
            if (arrow == std::string_view::npos) {
                // D193: a place with no key - closed unless another entry opens it.
                const auto place = ParseFormRef(item);
                if (!place) {
                    ++out.rejected;
                    continue;
                }
                ClosedPlace entry;
                entry.place = *place;
                entry.has_key = false;
                out.places.push_back(entry);
                continue;
            }
            std::string_view key = trim(item.substr(arrow + 1));
            int stage = -1;
            if (const auto at = key.find('@'); at != std::string_view::npos) {
                const std::string_view digits = trim(key.substr(at + 1));
                key = trim(key.substr(0, at));
                int value = 0;
                const auto [ptr, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), value);
                if (digits.empty() || ec != std::errc{} || ptr != digits.data() + digits.size() || value < 0 || value > 65535) {
                    ++out.rejected;
                    continue;
                }
                stage = value;
            }
            const auto place = ParseFormRef(trim(item.substr(0, arrow)));
            const auto gate = ParseFormRef(key);
            if (!place || !gate) {
                ++out.rejected;
                continue;
            }
            out.places.push_back({ *place, *gate, stage });
        }
        return out;
    }

    namespace
    {
        float Finite(float value, float fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        float Clamp01(float value)
        {
            return std::clamp(Finite(value, 0.0f), 0.0f, 1.0f);
        }

        // [0, 1): a roll of exactly 1 (or garbage) reads as just under 1.
        float Roll(float value)
        {
            const float v = Finite(value, 0.0f);
            return std::clamp(v, 0.0f, 0.99999f);
        }

        // Full at distance 0, nothing at the reach, linear between. A
        // negative distance is "the reader found nothing".
        float Falloff(float chance, float distance_m, float reach_m)
        {
            const float d = Finite(distance_m, -1.0f);
            const float reach = Finite(reach_m, 0.0f);
            if (d < 0.0f || reach <= 0.0f || d > reach) {
                return 0.0f;
            }
            return Clamp01(chance) * (1.0f - d / reach);
        }

        bool Within(float distance_m, float reach_m)
        {
            const float d = Finite(distance_m, -1.0f);
            const float reach = Finite(reach_m, 0.0f);
            return d >= 0.0f && reach > 0.0f && d <= reach;
        }

        float Lerp(float low, float high, float t)
        {
            const float a = Finite(low, 0.0f);
            const float b = Finite(high, a);
            const float lo = std::min(a, b);
            const float hi = std::max(a, b);
            return lo + (hi - lo) * Roll(t);
        }

        bool OnRoad(const FaintWorld& world, const ConsequenceParams& params)
        {
            return world.road_reader && Within(world.road_m, params.resgate_estrada_alcance_m);
        }

        // Horas, ouro e o estado ao acordar, pela mesma regra para o sorteio e
        // para a ordem do harness.
        void Finish(FaintDecision& d, const FaintWorld& world, const ConsequenceParams& params, const FaintRolls& rolls)
        {
            const bool cold = d.side == FaintSide::Frio;
            const float wet = Clamp01(world.wetness);
            d.moves = false;
            d.follower_goes = false;
            d.hours = 0.0f;
            d.gold_fraction = 0.0f;
            d.wetness = wet;

            switch (d.outcome) {
            case FaintOutcome::Morte:
                // Sem horas: a morte e o fim do caminho, o jogo carrega o save.
                d.body_temp = cold ? Finite(params.resgate_corpo_no_lugar_frio, -89.0f)
                                   : Finite(params.resgate_corpo_no_lugar_calor, 89.0f);
                return;
            case FaintOutcome::NoLugar:
            case FaintOutcome::Roubado:
                // A: onde caiu, no fundo do estagio. Molhado continua molhado:
                // deitado na neve nada secou.
                d.body_temp = cold ? Finite(params.resgate_corpo_no_lugar_frio, -89.0f)
                                   : Finite(params.resgate_corpo_no_lugar_calor, 89.0f);
                break;
            case FaintOutcome::Aldeia:
            case FaintOutcome::Seguidor:
                // Horas perto do fogo: a roupa secou.
                d.body_temp = Finite(params.resgate_corpo_resgatado_frio, -55.0f);
                d.wetness = 0.0f;
                d.moves = d.outcome == FaintOutcome::Aldeia;
                d.follower_goes = d.moves && world.follower_standing;
                break;
            case FaintOutcome::Agua:
                d.body_temp = Finite(params.resgate_corpo_resgatado_calor, 55.0f);
                d.wetness = std::max(wet, Clamp01(params.resgate_umidade_agua));
                d.moves = true;
                d.follower_goes = world.follower_standing;
                break;
            case FaintOutcome::Sombra:
            case FaintOutcome::Saida:
            case FaintOutcome::Dentro:
                d.body_temp = Finite(params.resgate_corpo_resgatado_calor, 55.0f);
                d.moves = true;
                d.follower_goes = world.follower_standing;
                break;
            }

            d.hours = Lerp(params.resgate_horas_min, params.resgate_horas_max, rolls.hours);
            if (d.outcome == FaintOutcome::Roubado) {
                d.gold_fraction = Clamp01(Lerp(params.resgate_roubo_ouro_min, params.resgate_roubo_ouro_max, rolls.gold));
            }
        }

        // Falhou o resgate: roubo na estrada (so no frio), morte onde o nivel
        // liga, senao A.
        FaintOutcome Failed(const FaintWorld& world, const ConsequenceParams& params, const FaintRolls& rolls, bool on_road)
        {
            if (on_road && world.side == FaintSide::Frio && Roll(rolls.robbery) < Clamp01(params.resgate_roubo_chance)) {
                return FaintOutcome::Roubado;
            }
            if (RescueDeath(world, params, rolls).dies) {
                return FaintOutcome::Morte;
            }
            return FaintOutcome::NoLugar;
        }

        // D234: nobody wakes in water. The outcomes that keep the player where
        // they fell (A, robbed, the follower's fire) wake at the nearest dry
        // point; with none, the next outcome of the draw - the settlement, if
        // there is one to carry the player to. Death and the moving outcomes
        // already leave the water.
        void LeaveWater(FaintDecision& d, const FaintWorld& world, const ConsequenceParams& params, const FaintRolls& rolls)
        {
            if (!world.in_water || d.moves || d.outcome == FaintOutcome::Morte) {
                return;
            }
            if (world.dry_m >= 0.0f) {
                d.to_dry = true;
                d.moves = true;
                d.follower_goes = world.follower_standing;
                return;
            }
            if (world.side == FaintSide::Frio && world.settlement_destination && d.outcome != FaintOutcome::Aldeia) {
                d.outcome = FaintOutcome::Aldeia;
                d.water_redirected = true;
                Finish(d, world, params, rolls);
            }
        }

        constexpr std::array<const char*, kFaintOutcomeCount> kNames{
            "aldeia", "seguidor", "roubado", "lugar", "morte", "sombra", "agua", "saida", "dentro"
        };
    }

    RescueDeathDraw RescueDeath(const FaintWorld& world, const ConsequenceParams& params, const FaintRolls& rolls)
    {
        RescueDeathDraw draw;
        draw.roll = Roll(rolls.death);
        draw.chance = world.death_enabled ? Clamp01(params.resgate_morte_chance) : 0.0f;
        draw.dies = world.death_enabled && draw.roll < draw.chance;
        return draw;
    }

    const char* ToString(FaintOutcome outcome)
    {
        const auto i = static_cast<std::size_t>(outcome);
        return i < kNames.size() ? kNames[i] : "?";
    }

    const char* ToString(FaintSide side)
    {
        return side == FaintSide::Frio ? "frio" : "calor";
    }

    bool ParseFaintOutcome(std::string_view text, FaintOutcome& out)
    {
        std::string lower;
        lower.reserve(text.size());
        for (const char c : text) {
            if (c != ' ' && c != '\t') {
                lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
            }
        }
        for (std::size_t i = 0; i < kNames.size(); ++i) {
            if (lower == kNames[i]) {
                out = static_cast<FaintOutcome>(i);
                return true;
            }
        }
        return false;
    }

    bool IsRoadModel(std::string_view model_path)
    {
        std::string p;
        p.reserve(model_path.size());
        for (const char c : model_path) {
            const char n = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            p.push_back(n);
        }
        constexpr std::string_view kMeshes = "meshes\\";
        constexpr std::string_view kRoads = "landscape\\roads\\";
        std::string_view v = p;
        if (v.starts_with(kMeshes)) {
            v.remove_prefix(kMeshes.size());
        }
        return v.starts_with(kRoads);
    }

    float ColdRescueChance(const FaintWorld& world, const ConsequenceParams& params,
        float& settlement, float& road, float& follower)
    {
        settlement = Falloff(params.resgate_aldeia_chance, world.settlement_m, params.resgate_aldeia_alcance_m);
        // Quem passa na estrada leva ao povoado: sem povoado para onde
        // levar, a estrada nao resgata ninguem (ainda rouba).
        road = world.road_reader && world.settlement_destination
                 ? Falloff(params.resgate_estrada_chance, world.road_m, params.resgate_estrada_alcance_m)
                 : 0.0f;
        // O caido nao resgata porque caiu (D134): so o de pe soma.
        follower = world.follower_standing ? Clamp01(params.resgate_seguidor_chance) : 0.0f;
        const float total = settlement + road + follower;
        return std::min(total, Clamp01(params.resgate_chance_teto));
    }

    bool HeatDestination(const FaintWorld& world, const ConsequenceParams& params, FaintOutcome& out, float& distance_m)
    {
        // O seguidor e transporte: arrasta mais longe.
        const float scale = world.follower_standing ? std::max(1.0f, Finite(params.resgate_calor_seguidor_alcance, 1.0f)) : 1.0f;
        if (world.interior) {
            // D215: num interior habitado quem socorre leva para longe do
            // fogo, dentro - ninguem arrasta o hospede para a neve.
            if (world.inhabited && std::isfinite(world.cool_m) && world.cool_m >= 0.0f) {
                out = FaintOutcome::Dentro;
                distance_m = world.cool_m;
                return true;
            }
            // Na mina nao ha sol de onde se esconder: a saida e o unico destino.
            if (Within(world.exit_m, params.resgate_calor_saida_alcance_m * scale)) {
                out = FaintOutcome::Saida;
                distance_m = world.exit_m;
                return true;
            }
            return false;
        }
        const bool water = Within(world.water_m, params.resgate_calor_agua_alcance_m * scale);
        const bool shade = Within(world.shade_m, params.resgate_calor_sombra_alcance_m * scale);
        if (water && (!shade || world.water_m <= world.shade_m)) {
            out = FaintOutcome::Agua;
            distance_m = world.water_m;
            return true;
        }
        if (shade) {
            out = FaintOutcome::Sombra;
            distance_m = world.shade_m;
            return true;
        }
        return false;
    }

    FaintDecision DecideFaint(const FaintWorld& world, const ConsequenceParams& params, const FaintRolls& rolls)
    {
        FaintDecision d;
        d.side = world.side;
        d.on_road = world.side == FaintSide::Frio && OnRoad(world, params);

        if (world.side == FaintSide::Frio) {
            d.chance = ColdRescueChance(world, params, d.part_settlement, d.part_road, d.part_follower);
            if (d.chance > 0.0f && Roll(rolls.rescue) < d.chance) {
                // Quem resgatou, pelo peso de cada eixo. Povoado e estrada
                // levam ao povoado; o seguidor acende o fogo.
                const float social = d.part_settlement + d.part_road;
                const float sum = social + d.part_follower;
                const bool social_wins = d.part_follower <= 0.0f || (social > 0.0f && Roll(rolls.who) * sum < social);
                d.outcome = social_wins ? FaintOutcome::Aldeia : FaintOutcome::Seguidor;
            } else {
                d.outcome = Failed(world, params, rolls, d.on_road);
            }
        } else {
            FaintOutcome where = FaintOutcome::NoLugar;
            float distance = -1.0f;
            if (HeatDestination(world, params, where, distance)) {
                d.part_follower = world.follower_standing ? Clamp01(params.resgate_seguidor_chance) : 0.0f;
                d.chance = std::min(Clamp01(params.resgate_calor_chance) + d.part_follower, Clamp01(params.resgate_chance_teto));
            }
            if (d.chance > 0.0f && Roll(rolls.rescue) < d.chance) {
                d.outcome = where;
            } else {
                d.outcome = Failed(world, params, rolls, false);
            }
        }
        Finish(d, world, params, rolls);
        LeaveWater(d, world, params, rolls);
        return d;
    }

    FaintDecision ForceFaint(FaintOutcome outcome, const FaintWorld& world, const ConsequenceParams& params,
        const FaintRolls& rolls)
    {
        FaintDecision d;
        d.side = world.side;
        d.on_road = world.side == FaintSide::Frio && OnRoad(world, params);
        if (world.side == FaintSide::Frio) {
            d.chance = ColdRescueChance(world, params, d.part_settlement, d.part_road, d.part_follower);
        }
        d.outcome = outcome;
        Finish(d, world, params, rolls);
        LeaveWater(d, world, params, rolls);
        return d;
    }

    std::string FaintMessage(const FaintDecision& decision, int gold_taken)
    {
        switch (decision.outcome) {
        case FaintOutcome::Aldeia:
            return "You collapsed in the cold. Someone found you and carried you to shelter.";
        case FaintOutcome::Seguidor:
            return "You collapsed in the cold. Your companion kept you alive.";
        case FaintOutcome::Roubado:
            if (gold_taken > 0) {
                return "You collapsed by the road. You wake robbed of " + std::to_string(gold_taken) + " gold.";
            }
            return "You collapsed by the road. Someone went through your pockets.";
        case FaintOutcome::NoLugar:
            return decision.side == FaintSide::Frio ? "You wake where you fell, frozen to the bone."
                                                    : "You wake where you fell, still burning.";
        case FaintOutcome::Morte:
            return "You did not wake up.";
        case FaintOutcome::Sombra:
            return "You collapsed in the heat. You wake in the shade.";
        case FaintOutcome::Agua:
            return "You collapsed in the heat. You wake at the water's edge.";
        case FaintOutcome::Saida:
            return "You collapsed in the heat. You wake by the way out.";
        case FaintOutcome::Dentro:
            return "You collapsed in the heat. Someone carried you away from the fire.";
        }
        return "You wake.";
    }

    std::string FaintWakeText(const FaintDecision& decision, int gold_taken, bool fire_confirmed)
    {
        std::string text = decision.outcome == FaintOutcome::Seguidor && fire_confirmed
            ? "You collapsed in the cold. Your companion kept you alive by a fire." : FaintMessage(decision, gold_taken);
        if (decision.outcome == FaintOutcome::Morte) {
            return text;
        }
        const float hours = std::isfinite(decision.hours) ? decision.hours : 0.0f;
        const long rounded = std::lround(hours);
        if (hours < 0.5f) {
            text += " Less than an hour has passed.";
        } else if (rounded == 1) {
            text += " About an hour has passed.";
        } else {
            text += " About " + std::to_string(rounded) + " hours have passed.";
        }
        return text;
    }

    CollapseStep CollapseCues(float since_ack, unsigned done, const ConsequenceParams& params)
    {
        CollapseStep out;
        const float t = Finite(since_ack, 0.0f);
        const float late = std::max(0.0f, Finite(params.resgate_queda_som_atraso, 0.45f));
        const auto cue = [&](unsigned bit, float at, bool sound) {
            const float when = std::max(0.0f, Finite(at, 0.0f));
            if ((done & bit) != 0u || t < when) {
                return;
            }
            if (sound && t - when > late) {
                out.late |= bit;
            } else {
                out.fire |= bit;
            }
        };
        cue(kCollapseKnees, params.resgate_queda_som_joelhos, true);
        cue(kCollapseBody, params.resgate_queda_som_corpo, true);
        cue(kCollapseBlack, params.resgate_queda_escuro, false);
        return out;
    }

    FaintTimes FaintTimesOf(const ConsequenceParams& params)
    {
        auto pick = [](float value, float fallback, float low, float high) {
            const float v = std::isfinite(value) ? value : fallback;
            return std::clamp(v, low, high);
        };
        FaintTimes t;
        t.fall = pick(params.resgate_queda_segundos, 3.0f, 0.0f, 15.0f);
        t.black = std::max(1.0f, std::isfinite(params.resgate_tela_preta_segundos) ? params.resgate_tela_preta_segundos : 6.0f);
        t.fade_in = pick(params.resgate_volta_do_preto_segundos, 3.0f, 0.0f, 15.0f);
        t.black_start = std::max(0.0f, t.fall - kBlackLeadSeconds);
        return t;
    }

    FaintTimes FaintTimesOf(const ConsequenceParams& params, bool first_person, bool comparison_fade)
    {
        FaintTimes t = FaintTimesOf(params);
        if (first_person && params.resgate_blackout_primeira_pessoa) {
            const float v = std::isfinite(params.resgate_blackout_segundos) ? params.resgate_blackout_segundos : 3.0f;
            t.fall = std::clamp(v, 0.5f, 15.0f);
            // The fade is the game's own, and it ends on black: no lead.
            t.black_start = t.fall;
            t.blackout = true;
        } else if (comparison_fade) {
            t.black_start = t.fall;
            t.blackout = true;
        }
        return t;
    }

    float RescueSettlementWeight(float distance_m, float scale_m)
    {
        if (!(scale_m > 0.0f) || !(distance_m >= 0.0f) || !std::isfinite(distance_m)) {
            return 1.0f;
        }
        return 1.0f / (1.0f + distance_m / scale_m);
    }

    std::vector<std::size_t> RescueCandidates(const std::vector<float>& distances_m, const ConsequenceParams& params)
    {
        std::vector<std::size_t> order(distances_m.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            order[i] = i;
        }
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return distances_m[a] < distances_m[b]; });
        const std::size_t count = static_cast<std::size_t>((std::max)(1, params.resgate_sorteio_quantos));
        std::vector<std::size_t> out;
        for (const std::size_t i : order) {
            if (out.size() >= count) {
                break;
            }
            if (!out.empty() && !(distances_m[i] <= params.resgate_sorteio_raio_m &&
                distances_m[i] <= distances_m[out.front()] + kRescueNeighbourhoodMeters)) {
                break;
            }
            out.push_back(i);
        }
        return out;
    }

    std::vector<std::size_t> SameHold(const std::vector<std::uint32_t>& holds, std::uint32_t player_hold)
    {
        std::vector<std::size_t> all(holds.size());
        for (std::size_t i = 0; i < all.size(); ++i) {
            all[i] = i;
        }
        if (player_hold == 0) {
            return all;
        }
        std::vector<std::size_t> out;
        for (std::size_t i = 0; i < holds.size(); ++i) {
            if (holds[i] == player_hold) {
                out.push_back(i);
            }
        }
        return out.empty() ? all : out;
    }

    std::size_t CoolestSpot(const std::vector<float>& nearest_heat_m)
    {
        std::size_t best = static_cast<std::size_t>(-1);
        float best_d = -1.0f;
        for (std::size_t i = 0; i < nearest_heat_m.size(); ++i) {
            const float raw = nearest_heat_m[i];
            const float d = (std::isfinite(raw) && raw >= 0.0f) ? raw : std::numeric_limits<float>::max();
            if (best == static_cast<std::size_t>(-1) || d > best_d) {
                best = i;
                best_d = d;
            }
        }
        return best;
    }

    float RescueInteriorWeight(const std::vector<std::string>& present, const std::vector<std::string>& wanted,
        const std::vector<std::string>& left_out, const ConsequenceParams& params)
    {
        const auto has = [&present](std::string_view keyword) {
            for (const auto& k : present) {
                if (k == keyword) {
                    return true;
                }
            }
            return false;
        };
        for (const auto& k : left_out) {
            if (has(k)) {
                return 0.0f;
            }
        }
        bool wanted_one = false;
        for (const auto& k : wanted) {
            wanted_one = wanted_one || has(k);
        }
        if (!wanted_one) {
            return 0.0f;
        }
        const auto clean = [](float w) { return std::isfinite(w) && w > 0.0f ? w : 0.0f; };
        if (has("LocTypeInn")) {
            return clean(params.resgate_peso_estalagem);
        }
        if (has("LocTypeTemple")) {
            return clean(params.resgate_peso_templo);
        }
        return 1.0f;
    }

    std::size_t PickWeighted(const std::vector<float>& weights, float roll)
    {
        if (weights.empty()) {
            return static_cast<std::size_t>(-1);
        }
        float total = 0.0f;
        for (const float w : weights) {
            total += w > 0.0f ? w : 0.0f;
        }
        if (!(total > 0.0f)) {
            return 0;
        }
        const float r = std::clamp(std::isfinite(roll) ? roll : 0.0f, 0.0f, 0.999999f) * total;
        float acc = 0.0f;
        std::size_t last = 0;
        for (std::size_t i = 0; i < weights.size(); ++i) {
            if (!(weights[i] > 0.0f)) {
                continue;
            }
            acc += weights[i];
            last = i;
            if (r < acc) {
                return i;
            }
        }
        return last;
    }

    std::vector<std::string> SplitKeywordList(std::string_view text)
    {
        std::vector<std::string> out;
        while (!text.empty()) {
            const auto comma = text.find(',');
            std::string_view item = text.substr(0, comma);
            text = comma == std::string_view::npos ? std::string_view{} : text.substr(comma + 1);
            while (!item.empty() && std::isspace(static_cast<unsigned char>(item.front()))) {
                item.remove_prefix(1);
            }
            while (!item.empty() && std::isspace(static_cast<unsigned char>(item.back()))) {
                item.remove_suffix(1);
            }
            if (!item.empty()) {
                out.emplace_back(item);
            }
        }
        return out;
    }
}
