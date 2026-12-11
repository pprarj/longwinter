#include "Mapper/CampPlan.h"

#include "Engine/Thermal/ThermalModel.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <format>

namespace Longwinter::Mapper
{
    namespace
    {
        constexpr CampCatalogEntry kCatalog[] = {
#include "Mapper/CampCatalogData.inc"
        };

        constexpr float kScoreTie = 0.01f;

        // A umidade anda ate assentar em no maximo isto de tiques do maior
        // delta - 400 x 30 s = 3h20 reais, muito alem de encharcar (~50 s)
        // ou secar (~4 min) pelos numeros de hoje.
        constexpr int kWetnessSteps = 400;

        float Finite(float value, float fallback)
        {
            return std::isfinite(value) ? value : fallback;
        }

        bool InRadius(float distance_units, float radius_meters)
        {
            return std::isfinite(distance_units) && std::abs(distance_units) <= radius_meters * kUnitsPerMeter;
        }

        // A primeira ocorrencia do kit, jogador primeiro: `kits` vem do
        // leitor na ordem do grupo, e holder menor ganha.
        std::optional<MountTake> FirstHolder(const std::vector<KitHolding>& kits, const CampCatalogEntry& entry)
        {
            std::optional<MountTake> best;
            for (const auto& held : kits) {
                if (held.kit_local != entry.kit_local || held.count <= 0) {
                    continue;
                }
                if (!best || held.holder < best->holder) {
                    best = MountTake{ &entry, held.holder };
                }
            }
            return best;
        }
    }

    const char* ToString(StationKind station)
    {
        switch (station) {
        case StationKind::None: return "None";
        case StationKind::Alchemy: return "Alchemy";
        case StationKind::Cooking: return "Cooking";
        case StationKind::Tanning: return "Tanning";
        case StationKind::Grindstone: return "Grindstone";
        case StationKind::Workbench: return "Workbench";
        }
        return "?";
    }

    namespace
    {
        // D278: the measured size of an own tent, or none (the grade's values).
        std::optional<TentGeometry> OwnOf(const Shelter& tent)
        {
            if (tent.model == TentModel::Conjurado) {
                return ConjuredGeometryOf(tent.grade); // D354
            }
            return tent.model == TentModel::Proprio ? OwnTentGeometryOf(tent.grade, tent.material, tent.original_size) : std::nullopt;
        }
    }

    float TentArtTurn(TentModel model)
    {
        // The Codex meshes (own and conjured, D354) open at -Y.
        if (model == TentModel::Conjurado) {
            return 3.14159265f;
        }
        return model == TentModel::Proprio ? 3.14159265f : 0.0f;
    }

    float TentRadiusMeters(const Shelter& tent, const MapperParams& params)
    {
        if (tent.grade == ShelterGrade::None) {
            return 0.0f;
        }
        if (const auto own = OwnOf(tent)) {
            return own->raio_metros;
        }
        return (std::max)(0.0f, Finite(GradeValuesOf(tent.grade, params).raio_metros, 0.0f));
    }

    float TentFrontMeters(const Shelter& tent, const MapperParams& params)
    {
        if (tent.grade == ShelterGrade::None) {
            return 0.0f;
        }
        if (const auto own = OwnOf(tent)) {
            return own->frente_metros;
        }
        const float front = Finite(GradeValuesOf(tent.grade, params).frente_metros, 0.0f);
        return front > 0.0f ? front : TentRadiusMeters(tent, params);
    }

    float TentSideMeters(const Shelter& tent, const MapperParams& params)
    {
        if (tent.grade == ShelterGrade::None) {
            return 0.0f;
        }
        if (const auto own = OwnOf(tent)) {
            return own->lado_metros;
        }
        const float side = Finite(GradeValuesOf(tent.grade, params).lado_metros, 0.0f);
        return side > 0.0f ? side : TentRadiusMeters(tent, params);
    }

    const char* ToString(MountRefusal refusal)
    {
        switch (refusal) {
        case MountRefusal::None: return "none";
        case MountRefusal::Interior: return "interior";
        case MountRefusal::AlreadyCamped: return "already_camped";
        case MountRefusal::NothingToMount: return "nothing_to_mount";
        case MountRefusal::NeedsFire: return "needs_fire";
        case MountRefusal::NeedsTent: return "needs_tent";
        case MountRefusal::StationLimit: return "station_limit";
        case MountRefusal::StationNotInTent: return "station_not_in_tent";
        }
        return "?";
    }

    int StationLimitOf(ShelterGrade grade)
    {
        // D351, from the instruction of the Fase 12 F: the makeshift tent is
        // the tent and the fire only.
        switch (grade) {
        case ShelterGrade::Basica: return 1;
        case ShelterGrade::Avancada: return 2;
        case ShelterGrade::Especial: return 5;
        case ShelterGrade::Improvisada:
        case ShelterGrade::None: break;
        }
        return 0;
    }

    bool StationFitsTent(StationKind station, ShelterGrade grade)
    {
        if (StationLimitOf(grade) <= 0) {
            return false;
        }
        return !(station == StationKind::Alchemy && grade == ShelterGrade::Basica); // D351
    }

    const char* ToString(BedArt art)
    {
        switch (art) {
        case BedArt::Vanilla: return "vanilla";
        case BedArt::Normal: return "normal";
        case BedArt::Compact: return "compact";
        case BedArt::Spectral: return "spectral";
        }
        return "?";
    }

    BedArt BedArtOf(ShelterGrade grade, TentModel model, bool original_size)
    {
        if (model == TentModel::Conjurado) {
            return grade == ShelterGrade::Especial ? BedArt::Spectral : BedArt::Vanilla; // D354
        }
        if (model != TentModel::Proprio) {
            return BedArt::Vanilla;
        }
        switch (grade) {
        case ShelterGrade::Basica: return BedArt::Compact;
        case ShelterGrade::Avancada: return BedArt::Normal;
        case ShelterGrade::Especial: return original_size ? BedArt::Normal : BedArt::Compact;
        default: return BedArt::Vanilla; // the makeshift tent keeps Bedroll01 (layout.json)
        }
    }

    float BedSpotLiftUnits(ShelterGrade grade, TentModel model)
    {
        if (model == TentModel::Conjurado) {
            return grade == ShelterGrade::Especial ? 1.5f : 0.0f; // D354: INTEGRACAO.txt z
        }
        if (model != TentModel::Proprio) {
            return 0.0f;
        }
        // D350: the z of the Codex layout.json (disposable 5.1, large 2).
        switch (grade) {
        case ShelterGrade::Improvisada: return 5.1f;
        case ShelterGrade::Especial: return 2.0f;
        default: return 0.0f;
        }
    }

    BedMarkerOffset BedMarkerOffsetOf(BedArt art)
    {
        // D350, Dev/Sondas/fase12-f/travesseiro.txt: the pillow of the full
        // bedroll spans y 55..95 (top of the fur 19), the compact 47..81 (16);
        // Bedroll01 has its marker 20 short of its roll and 2.5 under its top.
        switch (art) {
        case BedArt::Normal: return { 55.0f, 16.5f };
        case BedArt::Compact: return { 44.0f, 13.5f };
        // D354: the ethereal bedroll, pillow 40..68, top of the fur 14.
        case BedArt::Spectral: return { 34.0f, 11.5f };
        case BedArt::Vanilla: break;
        }
        return {};
    }

    ArtSpot AheadOf(float x, float y, float angle_z, float forward)
    {
        const float a = Finite(angle_z, 0.0f);
        const float f = Finite(forward, 0.0f);
        return { Finite(x, 0.0f) + std::sin(a) * f, Finite(y, 0.0f) + std::cos(a) * f, a };
    }

    bool FitsAlchemyArt(float bench_x, float bench_y, float bench_z, float bench_angle,
        float art_x, float art_y, float art_z, float art_angle)
    {
        const auto expected = AheadOf(bench_x, bench_y, bench_angle, kAlchemyArtForwardUnits);
        return std::hypot(art_x - expected.x, art_y - expected.y) <= 24.0f
            && std::abs(art_z - bench_z) <= 60.0f && std::cos(art_angle - bench_angle) >= 0.985f;
    }

    AlchemyVisibility AlchemyVisibilityOf(bool bench_3d, bool art_3d)
    {
        if (!bench_3d) {
            return AlchemyVisibility::NoBench;
        }
        return art_3d ? AlchemyVisibility::HideBench : AlchemyVisibility::ShowBench;
    }

    std::span<const CampCatalogEntry> CampCatalog()
    {
        return kCatalog;
    }

    const CampCatalogEntry* FindCampKit(std::uint32_t kit_local)
    {
        for (const auto& entry : kCatalog) {
            if (entry.kit_local == kit_local) {
                return &entry;
            }
        }
        return nullptr;
    }

    const CampCatalogEntry* FindCampPlaced(std::uint32_t placed_local)
    {
        for (const auto& entry : kCatalog) {
            if (entry.placed_local == placed_local || (entry.own_placed_local != 0 && entry.own_placed_local == placed_local)) {
                return &entry;
            }
        }
        return nullptr;
    }

    TentModel ModelOfPlaced(std::uint32_t placed_local)
    {
        for (const auto& entry : kCatalog) {
            if (entry.own_placed_local != 0 && entry.own_placed_local == placed_local) {
                return TentModel::Proprio;
            }
        }
        return TentModel::Atual;
    }

    CampPiece ToCampPiece(const CampCatalogEntry& entry)
    {
        CampPiece piece;
        piece.id = entry.editor_id;
        piece.kind = entry.kind;
        if (entry.kind == CampPieceKind::Tent) {
            piece.shelter = { entry.grade, entry.material };
        }
        piece.permanent = entry.permanent;
        piece.weight = entry.weight;
        piece.comfort = entry.comfort;
        return piece;
    }

    namespace
    {
        void NoteFirewood(MountPlan& plan, const MountRequest& request, int need)
        {
            const int total = FirewoodCarried(request.firewood);
            plan.firewood_needed = need;
            plan.firewood_carried = total;
            plan.firewood_short = need > 0 && total < need;
        }

        // D239: the fire kit - the fire alone, unlit, for the build firewood.
        MountPlan PlanFireKit(const MountRequest& request, const MountTake& kit, const MapperParams& params)
        {
            MountPlan plan;
            plan.fire_kit = true;
            const int need = CampfireBuildFirewood(params);
            NoteFirewood(plan, request, need);
            if (need <= 0 || plan.firewood_short) {
                plan.refusal = MountRefusal::NothingToMount;
                return plan;
            }
            plan.firewood_takes = TakeFirewood(request.firewood, need);
            plan.campfire = true;
            plan.campfire_lit = false;
            plan.campfire_kit = kit;
            plan.chosen_used = true;
            return plan;
        }

        // Conserto rodada 10 A (D327): a campfire from firewood alone - the
        // fire and the cost of the fire kit (D239), with no kit to spend.
        MountPlan PlanFirewoodFire(const MountRequest& request, const MapperParams& params)
        {
            MountPlan plan;
            plan.fire_kit = true;
            plan.firewood_fire = true;
            const int need = CampfireBuildFirewood(params);
            NoteFirewood(plan, request, need);
            if (need <= 0 || plan.firewood_short) {
                plan.refusal = MountRefusal::NothingToMount;
                return plan;
            }
            plan.firewood_takes = TakeFirewood(request.firewood, need);
            plan.campfire = true;
            plan.campfire_lit = false;
            plan.chosen_used = true;
            return plan;
        }

        // D240/D241: a station kit used - that station alone, the pot on the
        // fire nearby, a field station beside the pitched tent nearby.
        MountPlan PlanChosenStation(const MountRequest& request, const CampCatalogEntry& chosen, const MountTake& take)
        {
            MountPlan plan;
            if (chosen.station == StationKind::Cooking) {
                if (!request.fire_nearby) {
                    plan.cooking_without_fire = true;
                    plan.refusal = MountRefusal::NeedsFire;
                    return plan;
                }
                plan.pot_fire = request.fire_nearby;
            } else if (!request.camp_nearby) {
                plan.stations_without_tent = true;
                plan.refusal = MountRefusal::NeedsTent;
                return plan;
            } else {
                plan.station_tent = request.tent_nearby; // D272
            }
            // D351: beside our tent, the station keeps to its size - the pot
            // too, when the fire it goes on is the camp of a tent.
            if (request.camp_nearby && request.tent_nearby) {
                const ShelterGrade grade = request.tent_nearby->grade;
                plan.station_limit = StationLimitOf(grade);
                if (std::ranges::find(request.stations_nearby, chosen.station) != request.stations_nearby.end()) {
                    plan.refusal = MountRefusal::StationLimit;
                    return plan;
                }
                if (StationLimitOf(grade) > 0 && !StationFitsTent(chosen.station, grade)) {
                    plan.refusal = MountRefusal::StationNotInTent;
                    return plan;
                }
                if (static_cast<int>(request.stations_nearby.size()) >= StationLimitOf(grade)) {
                    plan.refusal = MountRefusal::StationLimit;
                    return plan;
                }
            }
            MountTake pick = take;
            // D188: the permanent kit used, a single-use one of the same
            // station carried - the single-use one is spent.
            if (chosen.permanent) {
                for (const auto& entry : kCatalog) {
                    if (entry.kind == CampPieceKind::Station && entry.station == chosen.station && !entry.permanent) {
                        if (auto single = FirstHolder(request.kits, entry)) {
                            pick = *single;
                            break;
                        }
                    }
                }
            }
            plan.stations.push_back(pick);
            plan.chosen_used = true;
            return plan;
        }
    }

    const char* ToString(MountOption option)
    {
        switch (option) {
        case MountOption::Full: return "full";
        case MountOption::TentOnly: return "tent_only";
        case MountOption::FirewoodFire: return "firewood_fire";
        }
        return "?";
    }

    MountPlan PlanMount(const MountRequest& request, const MapperParams& params, const ShelterScorer& scorer)
    {
        MountPlan plan;
        plan.tent_model = TentModelOf(params.modelo_tenda); // D278
        if (request.interior) {
            plan.refusal = MountRefusal::Interior;
            return plan;
        }

        // D327: the campfire of the wheel from firewood, no kit.
        if (request.option == MountOption::FirewoodFire) {
            return PlanFirewoodFire(request, params);
        }

        // --- The kit used from the inventory (D172), if it is carried ---
        const CampCatalogEntry* chosen = request.chosen_kit ? FindCampKit(request.chosen_kit) : nullptr;
        const std::optional<MountTake> chosen_take = chosen ? FirstHolder(request.kits, *chosen) : std::nullopt;

        // Fase 12 A: the kits that stand apart from the camp.
        if (chosen_take && chosen->kind == CampPieceKind::Campfire) {
            return PlanFireKit(request, *chosen_take, params);
        }
        if (chosen_take && chosen->kind == CampPieceKind::Station) {
            return PlanChosenStation(request, *chosen, *chosen_take);
        }
        if (request.camp_nearby) {
            plan.refusal = MountRefusal::AlreadyCamped;
            return plan;
        }

        // D328: the tent alone - the chosen tent kit, no fire, no station.
        plan.tent_only = request.option == MountOption::TentOnly && chosen_take && chosen->kind == CampPieceKind::Tent;
        // D328: a fire of ours already near stands for the camp fire.
        plan.fire_kept = !plan.tent_only && request.fire_existing.has_value();

        // --- Fogueira primeiro: o scorer da tenda mede com ela ---
        const int need = CampfireFirewood(params);
        // D197: short of firewood - the mount tells the player what a fire needs.
        if (!plan.tent_only && !plan.fire_kept) {
            NoteFirewood(plan, request, need);
        }
        if (!plan.tent_only && !plan.fire_kept && need > 0 && !plan.firewood_short) {
            plan.firewood_takes = TakeFirewood(request.firewood, need);
            plan.campfire = true;
            plan.campfire_lit = true; // D240: built and lit at once, as before
        }

        // --- Tenda: o melhor grau, e o material pelo modelo ---
        ShelterGrade best_grade = ShelterGrade::None;
        if (chosen_take && chosen->kind == CampPieceKind::Tent) {
            plan.tent = chosen_take;
            plan.chosen_used = true;
        }
        for (const auto& entry : kCatalog) {
            if (entry.kind == CampPieceKind::Tent && entry.grade > best_grade && FirstHolder(request.kits, entry)) {
                best_grade = entry.grade;
            }
        }
        if (best_grade != ShelterGrade::None && !plan.tent) {
            std::vector<MountTake> candidates;
            for (const auto& entry : kCatalog) {
                if (entry.kind == CampPieceKind::Tent && entry.grade == best_grade) {
                    if (auto take = FirstHolder(request.kits, entry)) {
                        candidates.push_back(*take);
                    }
                }
            }
            std::size_t chosen = 0;
            if (candidates.size() > 1 && scorer) {
                float best_score = 0.0f;
                for (std::size_t i = 0; i < candidates.size(); ++i) {
                    const Shelter shelter{ candidates[i].entry->grade, candidates[i].entry->material };
                    const float score = Finite(scorer(shelter, plan.campfire), 1.0e9f);
                    plan.material_scores.push_back({ shelter.material, score });
                    if (i == 0 || score < best_score - kScoreTie) {
                        best_score = score;
                        chosen = i;
                    }
                }
            }
            plan.tent = candidates[chosen];
        }

        // D328: the pot goes on the fire beside the player, or else on the
        // camp fire that was kept.
        std::optional<NearbyFire> pot_target = request.fire_nearby;
        if (!pot_target && plan.fire_kept) {
            pot_target = request.fire_existing;
        }

        // D351: the tent of the plan takes so many stations, and some of them not.
        int room = plan.tent && plan.tent->entry ? StationLimitOf(plan.tent->entry->grade) : -1;
        plan.station_limit = room;
        // --- Estacoes: uma de cada tipo, a de uso unico antes (D188) ---
        for (const StationKind station : { StationKind::Alchemy, StationKind::Cooking, StationKind::Tanning, StationKind::Grindstone,
                 StationKind::Workbench }) {
            if (plan.tent_only) {
                break; // D328: the tent alone
            }
            // A chosen station kit never reaches here (PlanChosenStation).
            std::optional<MountTake> pick;
            // D188: the single-use kit before the permanent one.
            for (const bool permanent : { false, true }) {
                if (pick) {
                    break;
                }
                for (const auto& entry : kCatalog) {
                    if (entry.kind == CampPieceKind::Station && entry.station == station && entry.permanent == permanent) {
                        pick = FirstHolder(request.kits, entry);
                        if (pick) {
                            break;
                        }
                    }
                }
                if (pick) {
                    break;
                }
            }
            if (pick && station == StationKind::Cooking && !plan.campfire && pot_target) {
                // D241: no fire in the plan, a fire of ours nearby: the pot goes on it.
                plan.pot_fire = pot_target;
            } else if (pick && station == StationKind::Cooking && !plan.campfire) {
                // D196: the pot only goes over the fire. No campfire: the kit
                // stays where it is, and the mount says why.
                plan.cooking_without_fire = true;
                pick.reset();
            }
            if (pick && station != StationKind::Cooking && !plan.tent) {
                // D240: a field station goes up only beside a pitched tent.
                plan.stations_without_tent = true;
                pick.reset();
            }
            if (pick && plan.tent && plan.tent->entry
                && (room <= 0 || !StationFitsTent(station, plan.tent->entry->grade))) {
                ++plan.stations_left_out; // D351: no room in this tent, the kit stays packed
                pick.reset();
            }
            if (pick) {
                plan.stations.push_back(*pick);
                if (room > 0) {
                    --room;
                }
            }
        }

        if (!plan.tent && plan.stations.empty() && !plan.campfire) {
            plan.refusal = MountRefusal::NothingToMount;
            plan.firewood_takes.clear();
        }
        return plan;
    }

    float ScoreShelterByModel(const Shelter& shelter,
        bool with_campfire,
        const Harvest& harvest,
        const ActorThermalState& state,
        const CellTemperatureState& cells,
        const MapperParams& mapper,
        const Engine::Thermal::ThermalParams& thermal)
    {
        Harvest probe = harvest;
        probe.shelters = { NearbyShelter{ shelter, 0.0f } };
        if (with_campfire) {
            // A distancia de onde a fogueira vai (PlaceCampfire), do centro.
            const float forward = TentFrontMeters(shelter, mapper) + mapper.acampamento_fogueira_folga_metros;
            probe.heat.push_back(NearbyHeat{ HeatTier::Large, forward * kUnitsPerMeter });
        }

        CellTemperatureState scratch = cells;
        ActorThermalState walked = state;
        const float dt = (std::max)(1.0f, Finite(mapper.tique_delta_maximo, 30.0f));
        Assembled assembled = Assemble(probe, walked, scratch, dt, mapper, thermal);
        for (int i = 0; i < kWetnessSteps; ++i) {
            const float before = walked.wetness;
            walked.wetness = assembled.input.wetness;
            if (i > 0 && std::abs(walked.wetness - before) < 1.0e-6f) {
                break;
            }
            assembled = Assemble(probe, walked, scratch, dt, mapper, thermal);
        }

        const auto output = Engine::Thermal::Tick(assembled.input, thermal);
        const auto settled = ProjectSettled(assembled.input, output, thermal);
        return std::abs(settled.body_temp);
    }

    Placement PlaceTent(float heading)
    {
        return { 0.0f, 0.0f, Finite(heading, 0.0f) };
    }

    BedSpot BedSpotOf(ShelterGrade grade)
    {
        // D198: measured on the vanilla tent meshes against the Bedroll01
        // mesh (84.6 x 177 x 12.2 units, origin at the base center), in the
        // tent's own frame. Basica: the center, 88% under the canvas.
        // Avancada: against the back wall, laid across (the old spot, 70
        // behind the center along Y, went through that wall by about 80).
        // Especial: on the side away from its entrance (-X), 70 clear of the
        // canvas. None: the camp point.
        // Fase 12 C (D247): the first of BedSpotsOf.
        const auto spots = BedSpotsOf(grade);
        return spots.empty() ? BedSpot{} : spots.front();
    }

    std::vector<BedSpot> BedSpotsOf(ShelterGrade grade, TentModel model, bool original_size)
    {
        if (model == TentModel::Conjurado) {
            // Fase 12 F2 (D354): the four bedrolls of INTEGRACAO.txt (the
            // Spectral consolidated set), at their offsets - final, never
            // scaled with the shell - in the frame of the camp (medida.txt).
            // The lesser shelter is empty.
            if (grade == ShelterGrade::Especial) {
                return { { 126.0f, 59.0f, 1.57079633f }, { -126.0f, 59.0f, 4.71238898f }, { 126.0f, -56.0f, 1.57079633f },
                    { -126.0f, -56.0f, 4.71238898f } };
            }
            return {};
        }
        if (model == TentModel::Proprio) {
            // Fase 12 F (D350): the bedrolls of the Codex layout.json of each
            // size, in the camp's frame (entrance at +Y, the origin at the camp
            // point of D349), measured with Dev/Sondas/fase12-f/medir.py: every
            // bedroll 100% under the canvas, in no collision hull, and within
            // reach from the door. The angle turns the bedroll's head (+Y).
            if (!original_size && grade == ShelterGrade::Avancada) {
                return { { 100.0f, 15.0f, 3.14159265f }, { -100.0f, 15.0f, 3.14159265f } };
            }
            if (!original_size && grade == ShelterGrade::Especial) {
                return { { 117.0f, 58.0f, 1.57079633f }, { -117.0f, 58.0f, 4.71238898f },
                    { 117.0f, -62.0f, 1.57079633f }, { -117.0f, -62.0f, 4.71238898f } };
            }
            switch (grade) {
            case ShelterGrade::Improvisada: return { { 0.0f, 0.0f, 3.14159265f } };
            case ShelterGrade::Basica: return { { 0.0f, 0.0f, 1.57079633f } };
            case ShelterGrade::Avancada: return { { 150.0f, 30.0f, 3.14159265f }, { -150.0f, 30.0f, 3.14159265f } };
            case ShelterGrade::Especial:
                return { { 200.0f, 85.0f, 1.57079633f }, { -200.0f, 85.0f, 4.71238898f }, { 200.0f, -95.0f, 1.57079633f },
                    { -200.0f, -95.0f, 4.71238898f } };
            default: return {};
            }
        }
        // D247, measured with Dev/Sondas/tendas-c/nif_rays.py (the D191 rays
        // over the render mesh; it gives the D198 numbers on the small tent):
        // Improvisada is the small Nordic tent - the D198 spot, the center.
        // The other three are the large Nordic tent, open only at +Y,
        // covered (canvas 45+ above the floor) over x -228..228, y -160..140
        // at scale 1. The bedrolls lie along Y, side by side along X, a
        // little behind the center; at 1.3 and 1.5 every one is 100% under
        // the canvas, with 54 and 44 units between two of them.
        switch (grade) {
        case ShelterGrade::Improvisada: return { { 0.0f, 0.0f, 0.0f } };
        // Fase 12 D (D272): the small tent's bedroll moves 70 to the right,
        // still 100% under the canvas, so the alchemy table fits on the left.
        case ShelterGrade::Basica: return { { 70.0f, -30.0f, 0.0f } };
        case ShelterGrade::Avancada: return { { -70.0f, -40.0f, 0.0f }, { 70.0f, -40.0f, 0.0f } };
        case ShelterGrade::Especial:
            return { { -65.0f, -50.0f, 0.0f }, { 65.0f, -50.0f, 0.0f }, { -195.0f, -50.0f, 0.0f },
                { 195.0f, -50.0f, 0.0f } };
        case ShelterGrade::None:
        default: return {};
        }
    }

    const char* ToString(StationSide side)
    {
        switch (side) {
        case StationSide::Fire: return "fire";
        case StationSide::Inside: return "inside";
        case StationSide::Outside: return "outside";
        }
        return "?";
    }

    std::optional<BedSpot> InsideStationSpot(ShelterGrade grade, TentModel model, bool original_size)
    {
        if (model == TentModel::Conjurado) {
            // D354: the table of INTEGRACAO.txt at (0, -186) facing the
            // entrance; the station at its use hint, (0, -113).
            if (grade == ShelterGrade::Especial) {
                return BedSpot{ 0.0f, -113.0f, 3.14159265f };
            }
            return std::nullopt;
        }
        if (model == TentModel::Proprio) {
            // Fase 12 F (D350): the table of the Codex layout.json - the
            // medium tent at (0, -190), the large at (0, -218), both turned to
            // face the entrance - and the station stands where the cook does,
            // kAlchemyArtForwardUnits short of it (the use point of the table).
            // The small tent has no table (D351).
            switch (grade) {
            case ShelterGrade::Avancada: return BedSpot{ 0.0f, original_size ? -117.0f : -62.4f, 3.14159265f };
            case ShelterGrade::Especial: return BedSpot{ 0.0f, original_size ? -145.1f : -75.7f, 3.14159265f };
            default: return std::nullopt;
            }
        }
        // D272, measured with Dev/Sondas/fase12-d/medir_kits.py on the large
        // Nordic tent at 1.0, 1.3 and 1.5 against the alchemy table's bounds
        // (-60..60 x -10..123, top 112; the player stands at its -Y side):
        // canvas 100+ over every point of the table, 110+ over where the
        // player stands, off the bedrolls and the door corridor. The
        // makeshift tent (161 at the ridge) has no such spot.
        // D302 (conserto rodada 9 A, Dev/Sondas/conserto-r9a/medir_mesa.py):
        // turned 180 from D272, the back of the table against the canvas and
        // the cook on the tent side; the gap from the back to the canvas
        // falls from 40/140/none to 10/90/65.
        switch (grade) {
        case ShelterGrade::Basica: return BedSpot{ -100.0f, -10.0f, 3.14159265f };
        case ShelterGrade::Avancada: return BedSpot{ -200.0f, 10.0f, 3.14159265f };
        case ShelterGrade::Especial: return BedSpot{ -140.0f, 110.0f, 4.71238898f };
        default: return std::nullopt;
        }
    }

    std::optional<BedSpot> LanternSpotOf(ShelterGrade grade, TentModel model)
    {
        if (model == TentModel::Conjurado) {
            return std::nullopt; // D354: INTEGRACAO.txt lays no lantern
        }
        if (model == TentModel::Proprio) {
            // D278, the same probe: 60+ of canvas, off the bedrolls, the table,
            // the door corridor and the hulls.
            // Fase 12 F (D350): the lantern of the Codex layout.json.
            switch (grade) {
            case ShelterGrade::Basica: return BedSpot{ 3.0f, -73.0f, 0.0f };
            case ShelterGrade::Avancada: return BedSpot{ 99.0f, -162.0f, 0.0f };
            case ShelterGrade::Especial: return BedSpot{ 99.0f, -193.0f, 0.0f };
            default: return std::nullopt;
            }
        }
        // D271, the same probe: the lantern's bounds (18 x 16 x 42) under 60+
        // of canvas, clear of the bedrolls, the table and the door corridor.
        switch (grade) {
        case ShelterGrade::Basica: return BedSpot{ 150.0f, -140.0f, 0.0f };
        case ShelterGrade::Avancada: return BedSpot{ 0.0f, -200.0f, 0.0f };
        case ShelterGrade::Especial: return BedSpot{ -150.0f, -240.0f, 0.0f };
        default: return std::nullopt;
        }
    }

    StationSide StationSideOf(StationKind station, ShelterGrade grade, TentModel model)
    {
        if (station == StationKind::Cooking) {
            return StationSide::Fire;
        }
        if (station == StationKind::Alchemy && InsideStationSpot(grade, model)) {
            return StationSide::Inside;
        }
        return StationSide::Outside;
    }

    Placement PlaceBed(float heading, const Shelter& tent, const MapperParams&)
    {
        // The tent's local frame turned by the camp heading: local +X is
        // (cos h, -sin h), local +Y is (sin h, cos h).
        const float h = Finite(heading, 0.0f);
        const auto spots = BedSpotsOf(tent.grade, tent.model);
        const BedSpot spot = spots.empty() ? BedSpot{} : spots.front();
        return { spot.x * std::cos(h) + spot.y * std::sin(h), -spot.x * std::sin(h) + spot.y * std::cos(h), h + spot.angle };
    }

    Placement PlaceCampfire(float heading, const Shelter& tent, const MapperParams& params)
    {
        const float h = Finite(heading, 0.0f);
        const float meters = tent.grade == ShelterGrade::None
            ? params.acampamento_sem_tenda_metros
            : TentFrontMeters(tent, params) + params.acampamento_fogueira_folga_metros;
        const float units = meters * kUnitsPerMeter;
        return { std::sin(h) * units, std::cos(h) * units, h };
    }

    Placement PotOverFire(const Placement& fire)
    {
        const float a = Finite(fire.angle_z, 0.0f);
        constexpr float kTurn = 6.28318531f;
        float facing = std::fmod(a + kTurn * 0.5f, kTurn);
        if (facing < 0.0f) {
            facing += kTurn;
        }
        // The loaded cooking mesh is centered at (+4.765, +46.225) from
        // its furniture marker. The stand was authored in the same frame.
        // Center the bowl over the fire without moving the cook into it.
        constexpr float bowl_x = 4.765f;
        constexpr float bowl_y = 46.225f;
        return { Finite(fire.dx, 0.0f) - bowl_x * std::cos(facing) - bowl_y * std::sin(facing),
            Finite(fire.dy, 0.0f) + bowl_x * std::sin(facing) - bowl_y * std::cos(facing), facing };
    }

    MountPrompt MountPromptFor(const MountPlan& plan)
    {
        if (plan.tent && plan.tent_only) {
            return { "Pitch the tent here?", "Pitch tent" }; // D328
        }
        if (plan.tent) {
            return { "Make camp here?", "Make camp" };
        }
        if (plan.campfire) {
            return { "Build the campfire here?", "Build campfire" };
        }
        return { "Set it up here?", "Set up" };
    }

    Placement PlaceStation(float heading, int index, const Shelter& tent, const MapperParams& params)
    {
        const float h = Finite(heading, 0.0f);
        const int i = (std::max)(0, index);
        const float lateral = std::clamp(TentSideMeters(tent, params) + params.acampamento_estacao_folga_metros, 3.1f, 4.6f) * kUnitsPerMeter;
        const float spacing = (std::max)(2.1f, params.acampamento_estacao_passo_metros);
        const float forward = (TentFrontMeters(tent, params) + params.acampamento_fogueira_folga_metros
            + static_cast<float>(2 - i) * spacing) * kUnitsPerMeter;

        // direita = (cos h, -sin h); frente = (sin h, cos h)
        Placement out;
        out.dx = std::cos(h) * lateral + std::sin(h) * forward;
        out.dy = -std::sin(h) * lateral + std::cos(h) * forward;
        if (tent.grade == ShelterGrade::None) {
            // Sem tenda: virada para o ponto do acampamento, como antes.
            out.angle_z = std::atan2(-out.dx, -out.dy);
        } else {
            // D272: beside a tent the body goes outward, square to the
            // tent's axis - worked from the tent's side, and clear of the
            // canvas by the measured gap (medir_kits.py --check).
            out.angle_z = h + 1.57079633f;
        }
        return out;
    }

    StrikePlan PlanStrike(const std::vector<PlacedPiece>& placed, const MapperParams& params)
    {
        StrikePlan plan;
        for (std::size_t i = 0; i < placed.size(); ++i) {
            const auto* entry = FindCampPlaced(placed[i].placed_local);
            if (!entry || !InRadius(placed[i].distance_units, params.acampamento_raio_metros)) {
                continue;
            }
            if (entry->kind == CampPieceKind::Campfire) {
                continue; // D239: the fire stays; its own menu takes it apart
            }
            const StrikePlanItem item{ entry, i };
            // D195: the single-use piece is spent - it goes from the world
            // and does not come back as a kit.
            (IsReusable(ToCampPiece(*entry)) ? plan.back_to_player : plan.removed).push_back(item);
        }
        return plan;
    }

    int CampfireFirewood(const MapperParams& params)
    {
        const int build = static_cast<int>(std::ceil((std::max)(0.0f, Finite(params.fogueira_lenha, 0.0f))));
        if (build <= 0) {
            return 0;
        }
        const int light = static_cast<int>(std::ceil((std::max)(0.0f, Finite(params.fogueira_lenha_acender, 0.0f))));
        return build + light;
    }

    std::string FirewoodShortLine(const MountPlan& plan)
    {
        if (!plan.firewood_short) {
            return {};
        }
        const int carried = (std::max)(0, plan.firewood_carried);
        const int missing = (std::max)(0, plan.firewood_needed - carried);
        return std::format("carried={} needed={} missing={}", carried, plan.firewood_needed, missing);
    }

    std::string MountMessage(const MountPlan& plan)
    {
        const std::string wood = std::to_string(plan.firewood_needed) +
            (plan.firewood_needed == 1 ? " piece of firewood" : " pieces of firewood");
        if (plan.fire_kit) {
            if (plan.refusal == MountRefusal::None) {
                return plan.firewood_fire ? "You build a campfire from your firewood. Activate it to light it."
                                          : "You build a campfire. Activate it to light it.";
            }
            return plan.firewood_needed > 0 ? "A campfire needs " + wood + "." : "Campfires are turned off.";
        }
        if (plan.refusal == MountRefusal::NeedsFire) {
            return "The cooking pot goes over a campfire. Build one first.";
        }
        if (plan.refusal == MountRefusal::NeedsTent) {
            return "A field station goes up beside a pitched tent.";
        }
        if (plan.refusal == MountRefusal::StationLimit) {
            // D351: the size of the tent nearby holds no more stations.
            return plan.station_limit > 0 ? "Your tent has no room for another station."
                                          : "A makeshift tent has no room for a station.";
        }
        if (plan.refusal == MountRefusal::StationNotInTent) {
            return "The small tent has no room for an alchemy table."; // D351
        }
        if (plan.refusal == MountRefusal::NothingToMount && plan.stations_without_tent && !plan.firewood_short) {
            return "You have nothing to make camp with. A field station goes up beside a pitched tent.";
        }
        if (plan.refusal == MountRefusal::NothingToMount) {
            if (plan.firewood_short && plan.cooking_without_fire) {
                return "The cooking pot goes over a campfire, and a campfire needs " + wood + ".";
            }
            if (plan.firewood_short) {
                return "You have nothing to make camp with. A campfire needs " + wood + ".";
            }
            return "You have nothing to make camp with.";
        }
        if (plan.refusal != MountRefusal::None) {
            return {};
        }
        if (!plan.tent && !plan.campfire && !plan.stations.empty() && plan.chosen_used) {
            // Fase 12 A: one station kit - the pot on a fire, or a station at the tent.
            return plan.pot_fire ? "You set the cooking pot over the fire." : "You set it up by your tent.";
        }
        if (plan.tent_only) {
            return "You pitch the tent."; // D328
        }
        std::string text = plan.fire_kept ? "You make camp by your campfire." : "You make camp.";
        if (plan.firewood_short) {
            text += " No campfire: it needs " + wood + ".";
        }
        if (plan.cooking_without_fire) {
            text += " The cooking pot waits for a campfire.";
        }
        if (plan.stations_without_tent) {
            text += " The field stations wait for a pitched tent.";
        }
        if (plan.stations_left_out > 0) {
            // D351: the station kits this tent has no room for stay packed.
            text += plan.station_limit <= 0 ? " No stations in this tent."
                                            : " The tent has room for " + std::to_string(plan.station_limit)
                                                  + (plan.station_limit == 1 ? " station." : " stations.");
        }
        return text;
    }

    bool CampTentNearby(const std::vector<PlacedPiece>& placed, const MapperParams& params)
    {
        for (const auto& piece : placed) {
            const auto* entry = FindCampPlaced(piece.placed_local);
            if (entry && entry->kind == CampPieceKind::Tent && InRadius(piece.distance_units, params.acampamento_raio_metros)) {
                return true;
            }
        }
        return false;
    }

    // --- Fase 10G: the camp anchored at a point and an angle (D154) ---

    const char* ToString(LaidRole role)
    {
        switch (role) {
        case LaidRole::Tent: return "tent";
        case LaidRole::Campfire: return "campfire";
        case LaidRole::Station: return "station";
        case LaidRole::Bed: return "bed";
        case LaidRole::Lantern: return "lantern";
        }
        return "?";
    }

    const char* ToString(SiteRefusal refusal)
    {
        switch (refusal) {
        case SiteRefusal::None: return "none";
        case SiteRefusal::Interior: return "interior";
        case SiteRefusal::Combat: return "combat";
        case SiteRefusal::TooFar: return "too_far";
        case SiteRefusal::NoGround: return "no_ground";
        case SiteRefusal::Water: return "water";
        case SiteRefusal::Obstacle: return "obstacle";
        case SiteRefusal::Slope: return "slope";
        case SiteRefusal::DoorSlope: return "door_slope";
        case SiteRefusal::FoundationGap: return "foundation_gap";
        }
        return "?";
    }

    namespace
    {
        Shelter PlannedTent(const MountPlan& plan)
        {
            if (!plan.tent || !plan.tent->entry) {
                return {};
            }
            return { plan.tent->entry->grade, plan.tent->entry->material, plan.tent_model, plan.original_size };
        }

        LaidPiece Lay(const SiteAnchor& anchor, LaidRole role, int index, const Placement& offset, float footprint_m)
        {
            LaidPiece piece;
            piece.role = role;
            piece.index = index;
            piece.x = Finite(anchor.x, 0.0f) + offset.dx;
            piece.y = Finite(anchor.y, 0.0f) + offset.dy;
            piece.angle_z = offset.angle_z;
            piece.footprint_m = (std::max)(0.0f, Finite(footprint_m, 0.0f));
            return piece;
        }

        constexpr float kRadiansToDegrees = 57.2957795f;
        constexpr std::size_t kLinedGridSide = 7;
        constexpr std::size_t kLinedSill = kLinedGridSide * kLinedGridSide;
        constexpr std::size_t kLinedFittings = kLinedSill + 3;
        constexpr float kMaxLinedSlope = 12.0f;

        bool LinedRim(std::size_t i, std::size_t count)
        {
            return count >= kLinedFittings && i < kLinedSill &&
                (i / kLinedGridSide == 0 || i / kLinedGridSide == kLinedGridSide - 1 ||
                 i % kLinedGridSide == 0 || i % kLinedGridSide == kLinedGridSide - 1);
        }

        bool LinedSill(std::size_t i, std::size_t count)
        {
            return count >= kLinedFittings && i >= kLinedSill && i < kLinedFittings;
        }

        // A spot in a tent's own frame turned by its heading, as PlaceBed.
        Placement InTentFrame(float heading, const BedSpot& spot)
        {
            const float h = Finite(heading, 0.0f);
            return { spot.x * std::cos(h) + spot.y * std::sin(h), -spot.x * std::sin(h) + spot.y * std::cos(h),
                h + spot.angle };
        }
    }

    float FloorPlane::At(float px, float py) const
    {
        return z + grade_x * (px - x) + grade_y * (py - y);
    }

    float FloorPlane::SlopeDegrees() const
    {
        return std::atan(std::hypot(grade_x, grade_y)) * kRadiansToDegrees;
    }

    FloorTilt TiltOnFloor(const FloorPlane& floor, float heading)
    {
        // NiMatrix3::EulerAnglesToAxesZXY. Undo yaw on the plane normal and
        // solve its local X/Y tilts. A reference's local forward stays at yaw
        // when projected onto XY, even when it follows the grade.
        const float inverse = 1.0f / std::hypot(1.0f, floor.grade_x, floor.grade_y);
        const float across = (-floor.grade_x * std::cos(heading) + floor.grade_y * std::sin(heading)) * inverse;
        const float along = (-floor.grade_x * std::sin(heading) - floor.grade_y * std::cos(heading)) * inverse;
        return { std::atan2(along, inverse), -std::asin(std::clamp(across, -1.0f, 1.0f)) };
    }

    FloorPlane LinedFloorFromRef(float x, float y, float z, float pitch, float roll, float yaw, bool original_size)
    {
        // The large mesh starts at its opening. Its local Y=315 is the
        // layout centre. Use the same ZXY basis that set the reference.
        const float art_center = OwnTentArtCenterUnits({ ShelterGrade::Especial, ShelterMaterial::Forrada, TentModel::Proprio, original_size });
        if (!std::isfinite(pitch) || !std::isfinite(roll) || std::cos(pitch) * std::cos(roll) < 0.90f) {
            pitch = roll = 0.0f;
        }
        const float nx = -std::sin(roll);
        const float ny = std::sin(pitch) * std::cos(roll);
        const float nz = std::cos(pitch) * std::cos(roll);
        const float dy = art_center * std::cos(pitch);
        return { x + dy * std::sin(yaw), y + dy * std::cos(yaw), z - art_center * std::sin(pitch),
            -(nx * std::cos(yaw) + ny * std::sin(yaw)) / nz,
            -(-nx * std::sin(yaw) + ny * std::cos(yaw)) / nz };
    }

    void SeatOnFloor(LaidPiece& piece, const FloorPlane& floor, float lift)
    {
        piece.floor = floor;
        piece.tilt = TiltOnFloor(floor, piece.angle_z);
        piece.support_z = floor.At(piece.x + piece.ref_dx, piece.y + piece.ref_dy) + lift;
    }

    namespace
    {
        SpectralFloorFrame SpectralFrameOf(const LaidPiece& piece)
        {
            // Columns of NiMatrix3::EulerAnglesToAxesZXY.
            const float sx = std::sin(piece.tilt.x), sy = std::sin(piece.tilt.y), sz = std::sin(piece.angle_z);
            const float cx = std::cos(piece.tilt.x), cy = std::cos(piece.tilt.y), cz = std::cos(piece.angle_z);
            return { { piece.x + piece.ref_dx, piece.y + piece.ref_dy, piece.support_z.value_or(0.0f) },
                { cz * cy + sz * sx * sy, -sz * cy + cz * sx * sy, cx * sy },
                { sz * cx, cz * cx, -sx },
                { -cz * sy + sz * sx * cy, sz * sy + cz * sx * cy, cx * cy }, piece.scale };
        }

        std::array<float, 3> SpectralPoint(const SpectralFloorFrame& frame, float x, float y, float z)
        {
            std::array<float, 3> point;
            for (std::size_t i = 0; i < point.size(); ++i) {
                point[i] = frame.origin[i] + x * frame.across[i] + y * frame.along[i] + z * frame.up[i];
            }
            return point;
        }
    }

    std::optional<WardrobePlacement> PlanWardrobe(const LaidPiece& shell, const Shelter& shelter)
    {
        const bool medium = shelter.grade == ShelterGrade::Avancada;
        const bool large = shelter.grade == ShelterGrade::Especial;
        if ((!medium && !large) || !std::isfinite(shell.scale) || shell.scale <= 0.0f) {
            return std::nullopt;
        }

        const bool spirit = shelter.model == TentModel::Conjurado;
        if (!spirit && shelter.material == ShelterMaterial::Simples) {
            return std::nullopt;
        }
        const bool nordic = shelter.model == TentModel::Atual;
        const auto style = spirit ? WardrobeStyle::Spirit :
            shelter.material == ShelterMaterial::Forrada ? WardrobeStyle::Fur : WardrobeStyle::Waxed;
        // The approved rack sits on the rear support of the Nordic canvas
        // and the lateral support of the other tents. Inset stays in world units.
        float peg_x = 102.0f;
        float peg_y = 153.0f;
        if (spirit) {
            peg_x = medium ? 71.1f : 178.3f;
            peg_y = medium ? 90.0f : 155.9f;
        } else if (!nordic) {
            peg_x = medium ? 230.5f : 400.0f;
            peg_y = medium ? -171.0f : 315.0f;
        }
        constexpr float inset = 12.6f;
        const float x = peg_x * shell.scale - (nordic ? 0.0f : inset);
        const float y = peg_y * shell.scale - (nordic ? inset : 0.0f);
        const float up = spirit && medium ? 82.0f * shell.scale : 82.0f;
        const float pitch = shell.tilt.x;
        const float roll = shell.tilt.y;
        const float yaw = shell.angle_z;

        // Match the rack transform used in the approved placement fixture.
        const float py = y * std::cos(pitch) + up * std::sin(pitch);
        const float pz = -y * std::sin(pitch) + up * std::cos(pitch);
        const float px = x * std::cos(roll) - pz * std::sin(roll);
        const float dz = x * std::sin(roll) + pz * std::cos(roll);
        const auto position = std::array{
            shell.x + shell.ref_dx + px * std::cos(yaw) + py * std::sin(yaw),
            shell.y + shell.ref_dy + py * std::cos(yaw) - px * std::sin(yaw),
            shell.support_z.value_or(0.0f) + dz
        };
        const float heading = yaw + (nordic ? std::numbers::pi_v<float> : -std::numbers::pi_v<float> / 2.0f);
        return WardrobePlacement{ style, position, shell.tilt, heading };
    }

    LaidPiece BedMarkerPose(const LaidPiece& bed, BedArt art, bool player_sleep)
    {
        auto offset = BedMarkerOffsetOf(art);
        // Only the measured player sleep markers use these offsets. Camp
        // layout, follower beds and old markers retain their original pose.
        if (player_sleep && art == BedArt::Spectral) {
            offset.forward -= 33.0f * bed.scale;
            offset.up += 11.0f * bed.scale;
        } else if (player_sleep && art == BedArt::Compact) {
            offset.forward -= 55.0f * bed.scale;
            offset.up += 17.0f * bed.scale;
        }
        auto marker = bed;
        if (art == BedArt::Spectral && bed.support_z) {
            const auto target = SpectralPoint(SpectralFrameOf(bed), 0.0f, offset.forward, offset.up);
            marker.x = target[0];
            marker.y = target[1];
            marker.support_z = target[2];
            return marker;
        }
        const auto spot = AheadOf(bed.x, bed.y, bed.angle_z, offset.forward * std::cos(bed.tilt.x));
        marker.x = spot.x;
        marker.y = spot.y;
        if (bed.support_z) {
            marker.support_z = *bed.support_z - offset.forward * std::sin(bed.tilt.x) + offset.up;
        }
        return marker;
    }

    BedMarkerMatch MatchSpectralBedMarker(const LaidPiece& mat, const LaidPiece& marker, bool player_slot)
    {
        if (!mat.support_z || !marker.support_z) {
            return BedMarkerMatch::Unknown;
        }
        const auto layout = BedMarkerPose(mat, BedArt::Spectral);
        const auto distance = [&](const LaidPiece& expected) {
            return std::hypot(marker.x - expected.x, marker.y - expected.y);
        };
        const auto close = [&](const LaidPiece& expected) {
            return distance(expected) <= 19.0f && std::abs(*marker.support_z - *expected.support_z) <= 54.0f;
        };
        const bool layout_match = close(layout);
        if (player_slot) {
            const auto sleep = BedMarkerPose(mat, BedArt::Spectral, true);
            if (close(sleep) && (!layout_match || distance(sleep) < distance(layout))) {
                return BedMarkerMatch::PlayerSleep;
            }
        }
        return layout_match ? BedMarkerMatch::Layout : BedMarkerMatch::Unknown;
    }

    LaidPiece AlchemyArtPose(const LaidPiece& bench)
    {
        const auto spot = AheadOf(bench.x, bench.y, bench.angle_z, kAlchemyArtForwardUnits * std::cos(bench.tilt.x));
        auto table = bench;
        table.x = spot.x;
        table.y = spot.y;
        if (bench.floor) {
            SeatOnFloor(table, *bench.floor, BedSpotLiftUnits(ShelterGrade::Especial, TentModel::Proprio));
        }
        if (bench.companion_support_z) {
            table.support_z = bench.companion_support_z;
        }
        return table;
    }

    float EntranceHeading(float heading, const MountPlan& plan)
    {
        const float h = Finite(heading, 0.0f);
        if (!plan.tent || !plan.tent->entry) {
            return h;
        }
        return h + Finite(plan.tent->entry->entrance_degrees, 0.0f) / kRadiansToDegrees;
    }

    std::vector<LaidPiece> LayoutCamp(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params)
    {
        std::vector<LaidPiece> out;
        const float heading = Finite(anchor.heading, 0.0f);
        // D191: the fire in front of the entrance, the stations beside it.
        const float entrance = EntranceHeading(heading, plan);
        const Shelter tent = PlannedTent(plan);
        if (plan.tent) {
            LaidPiece laid = Lay(anchor, LaidRole::Tent, 0, PlaceTent(heading + TentArtTurn(tent.model)),
                TentRadiusMeters(tent, params));
            if (plan.tent->entry) {
                const float scale = Finite(plan.tent->entry->scale, 1.0f);
                laid.scale = scale > 0.0f ? scale : 1.0f; // D244
            }
            if (tent.model == TentModel::Proprio) {
                laid.scale = tent.original_size ? 1.0f : OwnShellScale(tent.grade);
            }
            // D349: the ref goes off the camp point when the art's origin is not its middle.
            const GroundPoint ref = TentRefFromCenter(laid.x, laid.y, laid.angle_z, tent);
            laid.ref_dx = ref.x - laid.x;
            laid.ref_dy = ref.y - laid.y;
            // D305: the door, out along the entrance at the front of the canvas.
            const float front = Finite(TentFrontMeters(tent, params), 0.0f) * kUnitsPerMeter;
            laid.has_door = front > 0.0f;
            laid.door_x = laid.x + std::sin(entrance) * front;
            laid.door_y = laid.y + std::cos(entrance) * front;
            out.push_back(laid);
        }
        if (plan.campfire) {
            // The fire ring reaches 107 units across the terrain in the
            // mesh measurement. Check its support around the actual ring.
            const float footprint = (std::max)(params.blueprint_pegada_fogueira_metros, 107.0f / kUnitsPerMeter);
            out.push_back(Lay(anchor, LaidRole::Campfire, 0, PlaceCampfire(entrance, tent, params),
                footprint));
        }
        for (std::size_t i = 0; i < plan.stations.size(); ++i) {
            const auto* entry = plan.stations[i].entry;
            if (entry && entry->station == StationKind::Cooking && !plan.campfire && plan.pot_fire) {
                // D241: the pot on the fire already standing, at its point and angle.
                LaidPiece pot;
                pot.role = LaidRole::Station;
                pot.index = static_cast<int>(i);
                const Placement at = PotOverFire({ plan.pot_fire->x, plan.pot_fire->y, plan.pot_fire->angle_z });
                pot.x = at.dx;
                pot.y = at.dy;
                pot.angle_z = at.angle_z;
                pot.footprint_m = (std::max)(0.0f, Finite(params.blueprint_pegada_estacao_metros, 0.0f));
                pot.fixed = true;
                pot.on_existing_fire = true;
                pot.support_z = plan.pot_fire->z;
                out.push_back(pot);
                continue;
            }
            if (entry && entry->station == StationKind::Cooking && plan.campfire) {
                // D196, D301: the pot by the fire, the cook facing it.
                auto pot = Lay(anchor, LaidRole::Station, static_cast<int>(i),
                    PotOverFire(PlaceCampfire(entrance, tent, params)), params.blueprint_pegada_estacao_metros);
                pot.follows_fire = true;
                out.push_back(pot);
                continue;
            }
            if (entry && plan.tent && StationSideOf(entry->station, tent.grade, tent.model) == StationSide::Inside) {
                // D272: the alchemy table inside the tent, at its measured spot.
                out.push_back(Lay(anchor, LaidRole::Station, static_cast<int>(i),
                    InTentFrame(heading, *InsideStationSpot(tent.grade, tent.model, tent.original_size)), params.blueprint_pegada_estacao_metros));
                continue;
            }
            if (entry && !plan.tent && plan.station_tent
                && StationSideOf(entry->station, plan.station_tent->grade, plan.station_tent->model) == StationSide::Inside) {
                // D272: the table used alone goes inside the pitched tent nearby
                // (D278: the camp's frame is the ref's angle less the art's turn).
                const Placement at = InTentFrame(plan.station_tent->angle_z - TentArtTurn(plan.station_tent->model),
                    *InsideStationSpot(plan.station_tent->grade, plan.station_tent->model, plan.station_tent->original_size));
                LaidPiece table;
                table.role = LaidRole::Station;
                table.index = static_cast<int>(i);
                table.x = Finite(plan.station_tent->x, 0.0f) + at.dx;
                table.y = Finite(plan.station_tent->y, 0.0f) + at.dy;
                table.angle_z = at.angle_z;
                table.footprint_m = (std::max)(0.0f, Finite(params.blueprint_pegada_estacao_metros, 0.0f));
                table.fixed = true;
                if (plan.station_tent->model == TentModel::Proprio && plan.station_tent->grade == ShelterGrade::Especial
                    && plan.station_tent->material == ShelterMaterial::Forrada) {
                    if (plan.station_tent->grounded_lined) {
                        table.grounded_lined = true;
                    } else {
                        const auto floor = plan.station_tent->floor.value_or(
                            FloorPlane{ plan.station_tent->x, plan.station_tent->y, plan.station_tent->z });
                        SeatOnFloor(table, floor, BedSpotLiftUnits(plan.station_tent->grade, plan.station_tent->model));
                        table.on_existing_floor = true;
                    }
                }
                out.push_back(table);
                continue;
            }
            if (!entry) {
                continue;
            }
            const int slot = entry->station == StationKind::Tanning ? 0 :
                entry->station == StationKind::Workbench ? 1 :
                entry->station == StationKind::Grindstone ? 2 : 3;
            if (plan.station_tent) {
                const auto& existing = *plan.station_tent;
                const float frame = existing.angle_z - TentArtTurn(existing.model) + existing.entrance_degrees / kRadiansToDegrees;
                const Shelter shelter{ existing.grade, existing.material, existing.model, existing.original_size };
                auto station = Lay({ existing.x, existing.y, frame }, LaidRole::Station, static_cast<int>(i),
                    PlaceStation(frame, slot, shelter, params), params.blueprint_pegada_estacao_metros);
                station.fixed = true;
                out.push_back(station);
            } else {
                out.push_back(Lay(anchor, LaidRole::Station, static_cast<int>(i),
                    PlaceStation(entrance, slot, tent, params), params.blueprint_pegada_estacao_metros));
            }
        }
        return out;
    }

    std::optional<LaidPiece> LayoutBed(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params)
    {
        const auto beds = LayoutBeds(anchor, plan, params);
        if (beds.empty()) {
            return std::nullopt;
        }
        return beds.front();
    }

    std::vector<LaidPiece> LayoutBeds(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams&, bool original_size)
    {
        std::vector<LaidPiece> out;
        if (!plan.tent || !plan.tent->entry) {
            return out;
        }
        const auto& entry = *plan.tent->entry;
        const auto spots = BedSpotsOf(entry.grade, plan.tent_model, original_size);
        const std::size_t count = (std::min)(spots.size(), static_cast<std::size_t>((std::max)(0, entry.beds)));
        // The tent's local frame turned by the camp heading, as PlaceBed.
        const float h = Finite(anchor.heading, 0.0f);
        for (std::size_t i = 0; i < count; ++i) {
            const BedSpot& spot = spots[i];
            const Placement at{ spot.x * std::cos(h) + spot.y * std::sin(h), -spot.x * std::sin(h) + spot.y * std::cos(h),
                h + spot.angle };
            out.push_back(Lay(anchor, LaidRole::Bed, static_cast<int>(i), at, 0.0f));
        }
        return out;
    }

    bool FitsBedArt(const LaidPiece& slot, const LaidPiece& art)
    {
        return std::hypot(slot.x - art.x, slot.y - art.y) <= 8.0f
            && std::abs(std::remainder(slot.angle_z - art.angle_z, 6.283185307f)) <= 0.10f
            && (!slot.floor || (slot.support_z && art.support_z && std::abs(*slot.support_z - *art.support_z) <= 35.0f));
    }

    bool FitsBedMarker(const LaidPiece& art, const LaidPiece& marker, BedArt kind, bool player_sleep)
    {
        if (!art.support_z || !marker.support_z) {
            return false;
        }
        const auto matches = [&](const LaidPiece& expected) {
            return FitsBedArt(expected, marker) && std::abs(*marker.support_z - *expected.support_z) <= 35.0f;
        };
        return matches(BedMarkerPose(art, kind)) || (player_sleep && matches(BedMarkerPose(art, kind, true)));
    }

    std::optional<LaidPiece> LayoutLantern(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params)
    {
        if (!params.luz_na_tenda || !plan.tent || !plan.tent->entry || !plan.tent->entry->permanent) {
            return std::nullopt;
        }
        const auto spot = LanternSpotOf(plan.tent->entry->grade, plan.tent_model);
        if (!spot) {
            return std::nullopt;
        }
        return Lay(anchor, LaidRole::Lantern, 0, InTentFrame(anchor.heading, *spot), 0.0f);
    }

    bool HasFittedWaxedFloor(const MountPlan& plan)
    {
        const auto tent = PlannedTent(plan);
        return tent.model == TentModel::Proprio && tent.grade == ShelterGrade::Especial &&
            tent.material == ShelterMaterial::Encerada;
    }

    bool HasLinedFloor(const MountPlan& plan)
    {
        return plan.tent_model == TentModel::Proprio && plan.tent && plan.tent->entry
            && plan.tent->entry->grade == ShelterGrade::Especial && plan.tent->entry->material == ShelterMaterial::Forrada;
    }

    bool HasResizedTent(const MountPlan& plan)
    {
        const auto tent = PlannedTent(plan);
        return tent.model == TentModel::Proprio && !tent.original_size && OwnShellScale(tent.grade) < 1.0f;
    }

    std::vector<LaidPiece> LayoutBlueprint(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params)
    {
        auto laid = LayoutCamp(anchor, plan, params);
        if (HasLinedFloor(plan) || HasFittedWaxedFloor(plan)) {
            for (auto& piece : laid) {
                if (piece.role == LaidRole::Station && plan.stations[piece.index].entry->station == StationKind::Alchemy) {
                    piece.on_planned_floor = true;
                }
            }
        }
        if (HasLinedFloor(plan) || HasFittedWaxedFloor(plan) || HasResizedTent(plan)) {
            const auto beds = LayoutBeds(anchor, plan, params, plan.original_size);
            laid.insert(laid.end(), beds.begin(), beds.end());
        }
        return laid;
    }

    std::vector<FootprintPoint> LinedFloorPoints(const SiteAnchor& anchor, const std::vector<LaidPiece>& laid, bool spectral)
    {
        std::vector<FootprintPoint> points;
        points.reserve(92);
        const auto add = [&points](float x, float y, float angle, float across, float along) {
            points.push_back({ x + across * std::cos(angle) + along * std::sin(angle),
                y - across * std::sin(angle) + along * std::cos(angle) });
        };
        const float scale = laid.empty() ? kLargeTentScale : laid.front().scale;
        const bool compact = scale < 0.90f;
        const float across_bed = spectral ? 44.0f : compact ? 52.0f : 61.0f;
        const float along_bed = spectral ? 73.0f : compact ? 87.0f : 102.0f;
        const auto art = spectral ? BedArt::Spectral : compact ? BedArt::Compact : BedArt::Normal;
        // The greater spell's collidable floor has half extents 180 and
        // 155.9 before scale. Its centre is only 155.9u behind the door.
        const float width = spectral ? 180.0f / 405.5f : 1.0f;
        const float depth = spectral ? 155.9f / 315.0f : 1.0f;
        // Floor and approach around the measured own large shell.
        for (const float across : { -400.0f, -265.0f, -130.0f, 0.0f, 130.0f, 265.0f, 400.0f }) {
            for (const float along : { -310.0f, -220.0f, -110.0f, 0.0f, 110.0f, 220.0f, 310.0f }) {
                add(anchor.x, anchor.y, anchor.heading, across * scale * width, along * scale * depth);
            }
        }
        for (const float across : { -44.0f, 0.0f, 44.0f }) {
            add(anchor.x, anchor.y, anchor.heading, across, 314.0f * scale * depth);
        }
        for (const auto& piece : laid) {
            if (piece.role != LaidRole::Bed) {
                continue;
            }
            // Fur/Leather dimensions and the invisible use marker, from travesseiro.txt.
            for (const float across : { -across_bed, 0.0f, across_bed }) {
                for (const float along : { -along_bed, 0.0f, along_bed }) {
                    add(piece.x, piece.y, piece.angle_z, across, along);
                }
            }
            add(piece.x, piece.y, piece.angle_z, 0.0f, BedMarkerOffsetOf(art).forward);
        }
        return points;
    }

    std::array<FootprintPoint, 6> LinedApproachPoints(const SiteAnchor& anchor, float shell_scale, bool spectral)
    {
        std::array<FootprintPoint, 6> points{};
        std::size_t i = 0;
        const float s = std::sin(anchor.heading);
        const float c = std::cos(anchor.heading);
        const float sill = (spectral ? 314.0f * (155.9f / 315.0f) : 314.0f) * shell_scale;
        for (const float along : { sill + 11.0f, sill + 51.0f }) {
            for (const float across : { -44.0f, 0.0f, 44.0f }) {
                points[i++] = { anchor.x + across * c + along * s, anchor.y - across * s + along * c };
            }
        }
        return points;
    }

    FootprintPoint GroundedClutterPoint(const LaidPiece& tent)
    {
        // The clutter keeps the tent's pivot XY. Read the ground where its
        // geometry actually sits, at the centre of its local OBND.
        const float x = 27.0f * tent.scale, y = 534.0f * tent.scale;
        const float s = std::sin(tent.angle_z), c = std::cos(tent.angle_z);
        return { tent.x + tent.ref_dx + x * c + y * s, tent.y + tent.ref_dy - x * s + y * c };
    }

    PotBackPlan PlanPotBack(const std::vector<PlacedPiece>& near_fire, const MapperParams& params)
    {
        PotBackPlan plan;
        for (std::size_t i = 0; i < near_fire.size(); ++i) {
            const auto* entry = FindCampPlaced(near_fire[i].placed_local);
            if (!entry || entry->kind != CampPieceKind::Station || entry->station != StationKind::Cooking) {
                continue;
            }
            // D301: the pot stands fogueira_panela_recuo_metros off the fire.
            const float reach = (std::max)(0.0f, Finite(params.fogueira_panela_recolher_metros, 0.0f))
                + (std::max)(0.0f, Finite(params.fogueira_panela_recuo_metros, 0.0f));
            if (!InRadius(near_fire[i].distance_units, reach)) {
                continue;
            }
            const StrikePlanItem item{ entry, i };
            (entry->permanent ? plan.back_to_player : plan.removed).push_back(item);
        }
        return plan;
    }

    const char* ToString(CampActivation activation)
    {
        switch (activation) {
        case CampActivation::Engine: return "engine";
        case CampActivation::BedMenu: return "bed_menu";
        case CampActivation::RefuseBed: return "refuse_bed";
        case CampActivation::TentNotice: return "tent_notice";
        }
        return "?";
    }

    CampActivation DecideCampActivation(ActivatedPiece piece, bool by_player, bool sleep_pass)
    {
        if (!by_player) {
            return CampActivation::Engine; // D274: the followers use every bedroll
        }
        switch (piece) {
        case ActivatedPiece::PlayerBed: return sleep_pass ? CampActivation::Engine : CampActivation::BedMenu;
        case ActivatedPiece::CompanionBed: return CampActivation::RefuseBed;
        case ActivatedPiece::Tent: return CampActivation::TentNotice;
        case ActivatedPiece::Other: break;
        }
        return CampActivation::Engine;
    }

    const char* ToString(KitUseAction action)
    {
        switch (action) {
        case KitUseAction::Ignore: return "ignore";
        case KitUseAction::Wait: return "wait";
        case KitUseAction::Blueprint: return "blueprint";
        case KitUseAction::MountNow: return "mount_now";
        }
        return "?";
    }

    KitUseAction DecideKitUse(std::uint32_t kit_local, bool game_paused, bool blueprint_on)
    {
        if (!kit_local || !FindCampKit(kit_local)) {
            return KitUseAction::Ignore;
        }
        if (game_paused) {
            return KitUseAction::Wait;
        }
        return blueprint_on ? KitUseAction::Blueprint : KitUseAction::MountNow;
    }

    std::vector<KitHolding> KitsTakenOnInstall(const MountPlan& plan)
    {
        std::vector<KitHolding> out;
        if (plan.refusal != MountRefusal::None) {
            return out;
        }
        const auto add = [&out](const MountTake& take) {
            if (!take.entry) {
                return;
            }
            for (auto& line : out) {
                if (line.kit_local == take.entry->kit_local && line.holder == take.holder) {
                    ++line.count;
                    return;
                }
            }
            out.push_back({ take.entry->kit_local, take.holder, 1 });
        };
        if (plan.tent) {
            add(*plan.tent);
        }
        for (const auto& station : plan.stations) {
            add(station);
        }
        if (plan.campfire_kit) {
            add(*plan.campfire_kit); // D239: the fire kit is spent
        }
        return out;
    }

    const char* ToString(TentChoice choice)
    {
        switch (choice) {
        case TentChoice::Sleep: return "sleep";
        case TentChoice::Sit: return "sit";
        case TentChoice::LieDown: return "lie_down";
        case TentChoice::Dismiss: return "dismiss";
        case TentChoice::GetUp: return "get_up";
        case TentChoice::Stay: return "stay";
        case TentChoice::Strike: return "strike";
        case TentChoice::Leave: return "leave";
        }
        return "?";
    }

    const char* ToString(CampMenu menu)
    {
        switch (menu) {
        case CampMenu::Tent: return "tent";
        case CampMenu::BedWithRest:
        case CampMenu::Bed: return "bed";
        case CampMenu::ConjuredBed:
        case CampMenu::ConjuredBedWithRest: return "conjured_bed";
        case CampMenu::Sitting: return "bed_sitting";
        case CampMenu::LyingDown: return "bed_lying";
        case CampMenu::Sleeping: return "bed_sleeping";
        }
        return "?";
    }

    const char* ChoiceLabel(TentChoice choice)
    {
        switch (choice) {
        case TentChoice::Sleep: return "Sleep";
        case TentChoice::Sit: return "Sit";
        case TentChoice::LieDown: return "Lie down";
        case TentChoice::Dismiss: return "Dismiss camp";
        case TentChoice::GetUp: return "Get up";
        case TentChoice::Stay: return "Stay";
        case TentChoice::Strike: return "Pack up"; // D189
        case TentChoice::Leave: return "Leave";
        }
        return "?";
    }

    std::span<const TentChoice> CampMenuChoices(CampMenu menu)
    {
        // D248: sleeping moved from the tent to the player's bedroll.
        static constexpr TentChoice kTent[] = { TentChoice::Strike, TentChoice::Leave };
        static constexpr TentChoice kBed[] = { TentChoice::Sleep, TentChoice::Strike, TentChoice::Leave };
        static constexpr TentChoice kBedWithRest[] = {
            TentChoice::Sleep, TentChoice::Sit, TentChoice::LieDown, TentChoice::Strike, TentChoice::Leave
        };
        static constexpr TentChoice kConjured[] = { TentChoice::Sleep, TentChoice::Dismiss, TentChoice::Leave };
        static constexpr TentChoice kConjuredWithRest[] = {
            TentChoice::Sleep, TentChoice::Sit, TentChoice::LieDown, TentChoice::Dismiss, TentChoice::Leave
        };
        static constexpr TentChoice kSitting[] = { TentChoice::LieDown, TentChoice::GetUp, TentChoice::Stay };
        static constexpr TentChoice kLying[] = { TentChoice::Sleep, TentChoice::Sit, TentChoice::GetUp, TentChoice::Stay };
        static constexpr TentChoice kSleeping[] = { TentChoice::GetUp, TentChoice::Stay };
        switch (menu) {
        case CampMenu::Bed: return kBed;
        case CampMenu::BedWithRest: return kBedWithRest;
        case CampMenu::ConjuredBed: return kConjured;
        case CampMenu::ConjuredBedWithRest: return kConjuredWithRest;
        case CampMenu::Sitting: return kSitting;
        case CampMenu::LyingDown: return kLying;
        case CampMenu::Sleeping: return kSleeping;
        case CampMenu::Tent: return kTent;
        }
        return {};
    }

    TentChoice CampMenuChoiceFromButton(CampMenu menu, int button)
    {
        const auto choices = CampMenuChoices(menu);
        if (button < 0 || static_cast<std::size_t>(button) >= choices.size()) {
            return TentChoice::Leave;
        }
        return choices[static_cast<std::size_t>(button)];
    }

    bool IsBedRestFollowUp(TentChoice choice)
    {
        return choice == TentChoice::Sit || choice == TentChoice::LieDown || choice == TentChoice::Sleep;
    }

    std::optional<CampMenu> PlayerBedMenu(bool conjured, bool poses_available, std::uint32_t target,
        std::uint32_t occupied, bool sleeping, bool transitioning)
    {
        if (!target) {
            return std::nullopt;
        }
        if (sleeping && target == occupied) {
            return CampMenu::Sleeping;
        }
        if (occupied || transitioning) {
            return std::nullopt;
        }
        if (conjured) {
            return poses_available ? CampMenu::ConjuredBedWithRest : CampMenu::ConjuredBed;
        }
        return poses_available ? CampMenu::BedWithRest : CampMenu::Bed;
    }

    bool CanCreateCamp(CampCreation creation, bool physical_active, bool conjured_active)
    {
        switch (creation) {
        case CampCreation::PhysicalTent: return !conjured_active;
        case CampCreation::ConjuredShelter: return !physical_active;
        case CampCreation::Other: return true;
        }
        return false;
    }

    namespace
    {
        LaidPiece RestPlacement(const LaidPiece& mat, BedArt art, TentChoice choice, float spectral_recline_y)
        {
            auto result = mat;
            result.angle_z = std::remainder(mat.angle_z + std::numbers::pi_v<float>, 2.0f * std::numbers::pi_v<float>);
            result.tilt = {};
            if (mat.support_z) {
                // Surface at the centre of the full, compact, and vanilla mats.
                // Spectral art's render surface is 13.12 at the centre. Its
                // collision top (5.76) bears placement but is below the fabric.
                if (art == BedArt::Spectral) {
                    const bool lying = choice == TentChoice::LieDown;
                    const float height = lying ? 18.12f : 13.12f;
                    const float forward = lying ? spectral_recline_y : 0.0f;
                    const auto anchor = SpectralPoint(SpectralFrameOf(mat), 0.0f, forward * mat.scale, height * mat.scale);
                    result.x = anchor[0];
                    result.y = anchor[1];
                    result.support_z = anchor[2];
                } else {
                    const float top = art == BedArt::Normal ? 18.22f : art == BedArt::Compact ? 15.49f : 9.73f;
                    result.support_z = *mat.support_z + top * mat.scale;
                    if (art == BedArt::Compact && choice == TentChoice::LieDown) {
                        const auto anchor = SpectralPoint(SpectralFrameOf(mat), 0.0f, -19.0f * mat.scale, (top + 8.0f) * mat.scale);
                        result.x = anchor[0];
                        result.y = anchor[1];
                        result.support_z = anchor[2];
                    }
                }
            }
            return result;
        }
    }

    LaidPiece BedRestPlacement(const LaidPiece& mat, BedArt art, TentChoice choice)
    {
        return RestPlacement(mat, art, choice, -19.0f);
    }

    bool FitsBedRestPlacement(const LaidPiece& mat, const LaidPiece& marker, BedArt art)
    {
        if (!mat.support_z || !marker.support_z) {
            return false;
        }
        const auto matches = [&](const LaidPiece& anchor) {
            return std::hypot(marker.x - anchor.x, marker.y - anchor.y, *marker.support_z - *anchor.support_z) <= 3.0f &&
                std::abs(std::remainder(marker.angle_z - anchor.angle_z, 6.2831853f)) <= 0.05f;
        };
        return matches(BedRestPlacement(mat, art, TentChoice::Sit)) ||
            matches(BedRestPlacement(mat, art, TentChoice::LieDown)) ||
            (art == BedArt::Spectral && matches(RestPlacement(mat, art, TentChoice::LieDown, 0.0f)));
    }

    BedSleepAction StepBedSleepHandoff(BedSleepProgress& progress, const BedSleepObservation& observation, float delta)
    {
        if (!observation.target_valid) {
            return BedSleepAction::Fallback;
        }
        progress.elapsed += std::clamp(delta, 0.0f, 0.2f);
        if (progress.attempted) {
            if (observation.native_acknowledged) {
                return BedSleepAction::Confirm;
            }
            return progress.elapsed >= 6.5f ? BedSleepAction::Fallback : BedSleepAction::Wait;
        }
        const float readiness_timeout = observation.recovered ? 2.5f : 1.2f;
        if (progress.elapsed >= readiness_timeout) {
            return BedSleepAction::Fallback;
        }
        const float frame = std::clamp(delta, 0.0f, 0.05f);
        if (observation.recovered) {
            progress.standing = observation.standing_after_recovery ? progress.standing + frame : 0.0f;
            if (progress.standing < 0.25f) {
                progress.stable = 0.0f;
                return BedSleepAction::Wait;
            }
            if (!observation.controls_ready && observation.can_restore_camera && !progress.camera_requested) {
                progress.camera_requested = true;
                progress.stable = 0.0f;
                return BedSleepAction::RestoreCamera;
            }
        }
        progress.stable = observation.controls_ready ? progress.stable + frame : 0.0f;
        if (progress.stable < 0.20f) {
            return BedSleepAction::Wait;
        }
        progress.attempted = true;
        progress.elapsed = 0.0f;
        return BedSleepAction::Activate;
    }

    bool ConfirmsBedSleep(std::uint32_t destination, std::uint32_t occupied, bool sleeping_pose, bool sleeping_menu)
    {
        return destination && ((occupied == destination && sleeping_pose) ||
            ((!occupied || occupied == destination) && sleeping_menu));
    }

    BedRestAction StepBedRest(BedRestPhase phase, const BedRestObservation& reading)
    {
        switch (phase) {
        case BedRestPhase::Loading:
            if (reading.stop || reading.elapsed >= 2.0f) {
                return BedRestAction::Retire;
            }
            return reading.marker_ready ? BedRestAction::Enter : BedRestAction::Wait;
        case BedRestPhase::Entering:
            if (reading.occupied && (reading.seated || reading.elapsed >= 4.0f)) {
                return reading.stop || !reading.seated ? BedRestAction::Leave : BedRestAction::Rest;
            }
            return reading.detached && reading.elapsed >= 4.0f ? BedRestAction::Retire : BedRestAction::Wait;
        case BedRestPhase::Resting:
            if (reading.detached) {
                return BedRestAction::Retire;
            }
            return reading.stop && reading.occupied ? BedRestAction::Leave : BedRestAction::Wait;
        case BedRestPhase::Leaving:
            if (reading.detached) {
                return BedRestAction::Retire;
            }
            return reading.occupied && reading.elapsed >= 4.0f ? BedRestAction::Recover : BedRestAction::Wait;
        case BedRestPhase::Reloading:
            if (reading.occupied && (reading.seated || reading.elapsed >= 2.0f)) {
                return BedRestAction::Leave;
            }
            return reading.detached && reading.elapsed >= 2.0f ? BedRestAction::Retire : BedRestAction::Wait;
        }
        return BedRestAction::Wait;
    }

    bool BedRestCanReturnCamera(BedRestPhase phase, const BedRestObservation& reading,
        bool same_camera, bool furniture_camera, bool looking)
    {
        return phase == BedRestPhase::Resting && reading.marker_ready && reading.occupied && reading.seated &&
            !reading.stop && same_camera && furniture_camera && looking;
    }

    bool BedRestKeepEntryCamera(bool player_target, bool third_person, bool furniture_camera, bool carried_root_matches)
    {
        return player_target && (third_person || (furniture_camera && carried_root_matches));
    }

    std::uint32_t ObserveCampFurniture(std::uint32_t previous, std::uint32_t current, bool in_furniture_transition,
        std::uint32_t accepted_sleep_entry)
    {
        if (current) {
            return current;
        }
        if (!in_furniture_transition) {
            return 0;
        }
        return accepted_sleep_entry ? accepted_sleep_entry : previous;
    }

    std::optional<TentChoice> BedRestAfterRelease(BedRestPhase phase, std::optional<TentChoice> requested,
        bool furniture_clear)
    {
        return phase == BedRestPhase::Leaving && furniture_clear && requested && IsBedRestFollowUp(*requested) ?
            requested : std::nullopt;
    }

    bool BedRestInUse(BedRestPhase phase, bool entry_accepted, bool exact, bool another, bool in_furniture_transition)
    {
        if (exact || another) {
            return exact;
        }
        switch (phase) {
        case BedRestPhase::Loading: return false;
        case BedRestPhase::Entering: return entry_accepted;
        case BedRestPhase::Resting:
        case BedRestPhase::Leaving:
        case BedRestPhase::Reloading: return in_furniture_transition;
        }
        return false;
    }

    bool CampRemovalTouchesUse(std::uint32_t furniture, std::uint32_t rest_tent,
        std::span<const std::uint32_t> removing, std::span<const std::uint32_t> tents)
    {
        return (furniture && std::ranges::find(removing, furniture) != removing.end()) ||
            (rest_tent && std::ranges::find(tents, rest_tent) != tents.end());
    }

    bool NoteDeferredCampExpiry(bool& already_deferred)
    {
        const bool first = !already_deferred;
        already_deferred = true;
        return first;
    }

    bool StrikeSpendsTent(const StrikePlan& plan)
    {
        return std::any_of(plan.removed.begin(), plan.removed.end(),
            [](const StrikePlanItem& item) { return item.entry && item.entry->kind == CampPieceKind::Tent; });
    }

    bool ShouldTeachCamp(bool taught, bool kit_arrived)
    {
        return kit_arrived && !taught;
    }

    SiteAnchor BlueprintAnchor(float player_x, float player_y, float player_heading, float turn,
        const MountPlan& plan, const MapperParams& params)
    {
        const Shelter tent = PlannedTent(plan);
        const float h = Finite(player_heading, 0.0f);
        float clear = tent.grade == ShelterGrade::None ? params.acampamento_sem_tenda_metros
                                                       : TentRadiusMeters(tent, params);
        float face = 0.0f;
        if (plan.tent) {
            // D330: the entrance (heading + entrance_degrees) turned back to
            // the player; what stood ahead of it now stands toward the player.
            const float entrance =
                plan.tent->entry ? Finite(plan.tent->entry->entrance_degrees, 0.0f) / kRadiansToDegrees : 0.0f;
            face = 3.14159265f - entrance;
            if (plan.campfire) {
                const float front = Finite(TentFrontMeters(tent, params), 0.0f)
                    + Finite(params.acampamento_fogueira_folga_metros, 0.0f);
                float reach = front + Finite(params.blueprint_pegada_fogueira_metros, 0.0f);
                const bool pot = std::any_of(plan.stations.begin(), plan.stations.end(), [](const MountTake& take) {
                    return take.entry && take.entry->station == StationKind::Cooking;
                });
                if (pot) {
                    reach = (std::max)(reach, front + Finite(params.fogueira_panela_recuo_metros, 0.0f)
                        + Finite(params.blueprint_pegada_estacao_metros, 0.0f));
                }
                clear = (std::max)(clear, reach);
            }
        }
        const float meters = (std::max)(0.0f, Finite(clear, 0.0f))
            + (std::max)(0.0f, Finite(params.blueprint_distancia_metros, 0.0f));
        const float units = meters * kUnitsPerMeter;
        SiteAnchor anchor;
        anchor.x = Finite(player_x, 0.0f) + std::sin(h) * units;
        anchor.y = Finite(player_y, 0.0f) + std::cos(h) * units;
        anchor.heading = h + face + Finite(turn, 0.0f);
        return anchor;
    }

    std::optional<NearbyFire> NearestFire(const std::vector<NearbyFire>& fires)
    {
        std::optional<NearbyFire> best;
        for (const auto& fire : fires) {
            if (!std::isfinite(fire.distance_units)) {
                continue;
            }
            if (!best || std::abs(fire.distance_units) < std::abs(best->distance_units)) {
                best = fire;
            }
        }
        return best;
    }

    std::vector<int> FollowerHoldersOf(const MountPlan& plan)
    {
        std::vector<int> out;
        const auto note = [&out](int holder) {
            if (holder > 0 && std::find(out.begin(), out.end(), holder) == out.end()) {
                out.push_back(holder);
            }
        };
        if (plan.tent) {
            note(plan.tent->holder);
        }
        for (const auto& take : plan.stations) {
            note(take.holder);
        }
        if (plan.campfire_kit) {
            note(plan.campfire_kit->holder);
        }
        if (plan.campfire) {
            for (const auto& take : plan.firewood_takes) {
                if (take.count > 0) {
                    note(take.holder);
                }
            }
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    std::string FollowerTakesLine(const std::vector<std::string>& names)
    {
        std::vector<std::string> named;
        for (const auto& name : names) {
            named.push_back(name.empty() ? std::string("a follower") : name);
        }
        if (named.empty()) {
            return {};
        }
        if (named.size() == 1) {
            return " From " + named[0] + "'s pack.";
        }
        std::string list;
        for (std::size_t i = 0; i < named.size(); ++i) {
            if (i > 0) {
                list += (i + 1 == named.size()) ? " and " : ", ";
            }
            list += named[i];
        }
        return " From the packs of " + list + ".";
    }

    SiteAnchor ConjureAnchor(float player_x, float player_y, float player_heading, const Shelter& tent,
        const MapperParams& params, bool with_fire)
    {
        const float h = Finite(player_heading, 0.0f);
        float clear = TentRadiusMeters(tent, params);
        if (with_fire) {
            clear = (std::max)(clear, Finite(TentFrontMeters(tent, params), 0.0f)
                + Finite(params.acampamento_fogueira_folga_metros, 0.0f)
                + Finite(params.blueprint_pegada_fogueira_metros, 0.0f));
        }
        const float meters = clear + (std::max)(0.0f, Finite(params.magia_conjurado_distancia_metros, 0.0f));
        const float units = meters * kUnitsPerMeter;
        SiteAnchor anchor;
        anchor.x = Finite(player_x, 0.0f) + std::sin(h) * units;
        anchor.y = Finite(player_y, 0.0f) + std::cos(h) * units;
        anchor.heading = h + 3.14159265f;
        return anchor;
    }

    std::array<SiteAnchor, 7> ConjuredCampAnchors(const SiteAnchor& original)
    {
        const float s = std::sin(original.heading), c = std::cos(original.heading);
        const auto offset = [&](float across, float away) {
            return SiteAnchor{ original.x + across * c - away * s,
                original.y - across * s - away * c, original.heading };
        };
        // All fallbacks keep the original distance ahead of the caster or
        // increase it. The furthest is 2.5m away from the original point.
        return { original, offset(-105.0f, 0.0f), offset(105.0f, 0.0f),
            offset(0.0f, 105.0f), offset(-105.0f, 105.0f), offset(105.0f, 105.0f),
            offset(0.0f, 175.0f) };
    }

    LaidPiece ConjureTentPiece(const SiteAnchor& anchor, const Shelter& tent, const MapperParams& params)
    {
        LaidPiece piece;
        piece.role = LaidRole::Tent;
        piece.x = anchor.x;
        piece.y = anchor.y;
        // D354: the art turn of the ethereal meshes, the ref off the camp
        // point (their origin is the entrance) and the shell scale.
        piece.angle_z = anchor.heading + TentArtTurn(tent.model);
        if (tent.model == TentModel::Conjurado) {
            piece.scale = ConjuredShellScale(tent.grade);
        }
        const GroundPoint ref = TentRefFromCenter(piece.x, piece.y, piece.angle_z, tent);
        piece.ref_dx = ref.x - piece.x;
        piece.ref_dy = ref.y - piece.y;
        piece.footprint_m = TentRadiusMeters(tent, params);
        const float front = Finite(TentFrontMeters(tent, params), 0.0f) * kUnitsPerMeter;
        piece.has_door = front > 0.0f;
        piece.door_x = anchor.x + std::sin(anchor.heading) * front;
        piece.door_y = anchor.y + std::cos(anchor.heading) * front;
        return piece;
    }

    const char* ToString(BarrierMesh mesh)
    {
        return mesh == BarrierMesh::Large ? "large" : "small";
    }

    BarrierFit ConjuredBarrierOf(ShelterGrade grade)
    {
        // Twice the original 0.40 / 0.10 diameters. Lift = -zmin * scale.
        // The measured inner wall and top use the same scale as the reference.
        if (grade == ShelterGrade::Especial) {
            return { BarrierMesh::Large, 0.20f, 480.4f, 3623.0f, 3447.0f };
        }
        return { BarrierMesh::Small, 0.80f, 151.2f, 433.0f, 272.0f };
    }

    bool InsideLesserField(float local_x, float local_y, float height)
    {
        const auto fit = ConjuredBarrierOf(ShelterGrade::Avancada);
        if (!(height >= -kUnitsPerMeter && height <= fit.Height())) {
            return false;
        }
        const float distance = std::hypot(local_x, local_y);
        // First intersection with MGEyeBarrierSmall01 at 0.8x, as measured
        // by measure-field.py. Sample the visible lower wall by angle/height.
        constexpr std::array heights{ 10.0f, 35.0f, 75.0f, 130.0f, 200.0f, 217.6f };
        constexpr float wall[heights.size()][16]{
            { 353.4f, 354.0f, 354.1f, 353.9f, 353.8f, 353.8f, 353.8f, 353.8f, 353.8f, 353.8f, 353.8f, 353.7f, 353.7f, 353.5f, 353.1f, 353.0f },
            { 364.9f, 367.2f, 367.5f, 366.6f, 366.2f, 366.2f, 366.2f, 366.4f, 366.8f, 366.8f, 366.5f, 366.2f, 366.1f, 365.4f, 363.7f, 363.0f },
            { 378.7f, 383.4f, 383.1f, 380.6f, 379.8f, 379.7f, 379.7f, 380.7f, 381.9f, 382.0f, 380.9f, 380.3f, 380.3f, 378.8f, 375.2f, 374.3f },
            { 390.2f, 397.8f, 395.9f, 391.2f, 390.0f, 389.5f, 389.2f, 391.8f, 395.4f, 395.4f, 392.6f, 391.5f, 392.1f, 389.2f, 383.0f, 382.0f },
            { 395.6f, 406.7f, 402.4f, 395.7f, 394.4f, 392.6f, 391.2f, 396.6f, 404.5f, 404.4f, 398.6f, 397.1f, 398.6f, 393.3f, 383.3f, 382.4f },
            { 394.8f, 408.4f, 402.8f, 395.7f, 394.4f, 392.3f, 390.7f, 396.8f, 405.8f, 405.6f, 399.2f, 397.7f, 399.3f, 393.4f, 382.0f, 380.3f }
        };
        if (!std::isfinite(distance)) {
            return false;
        }
        constexpr float turn = 6.28318530718f;
        const float angle = std::atan2(local_y, local_x);
        const float sector = (angle < 0.0f ? turn + angle : angle) * (16.0f / turn);
        const auto index = static_cast<std::size_t>(sector);
        const auto radius_at = [&](std::size_t row) {
            return std::lerp(wall[row][index % 16], wall[row][(index + 1) % 16], sector - static_cast<float>(index));
        };
        // Below the visible wall, project the first complete ring down
        // to the actor's feet. Preserve the original vertical window.
        if (height < heights.front()) {
            return distance <= radius_at(0);
        }
        for (std::size_t row = 1; row < heights.size(); ++row) {
            if (height <= heights[row]) {
                const float t = (height - heights[row - 1]) / (heights[row] - heights[row - 1]);
                return distance <= std::lerp(radius_at(row - 1), radius_at(row), t);
            }
        }
        return distance <= radius_at(heights.size() - 1);
    }

    ConjuredLayout LayoutConjured(const SiteAnchor& anchor, const Shelter& tent, bool with_fire, const MapperParams& params)
    {
        ConjuredLayout out;
        out.shell = ConjureTentPiece(anchor, tent, params);
        const float heading = Finite(anchor.heading, 0.0f);
        const BedArt art = BedArtOf(tent.grade, tent.model);
        out.bed_art_lift_units = BedSpotLiftUnits(tent.grade, tent.model);
        const BedMarkerOffset marker = BedMarkerOffsetOf(art);
        out.bed_lift_units = out.bed_art_lift_units + marker.up;
        const auto spots = BedSpotsOf(tent.grade, tent.model);
        for (std::size_t i = 0; i < spots.size(); ++i) {
            const LaidPiece laid = Lay(anchor, LaidRole::Bed, static_cast<int>(i), InTentFrame(heading, spots[i]), 0.0f);
            out.bed_art.push_back(laid);
            LaidPiece bed = laid;
            const ArtSpot under = AheadOf(laid.x, laid.y, laid.angle_z, marker.forward);
            bed.x = under.x;
            bed.y = under.y;
            out.beds.push_back(bed);
        }
        const auto spot = InsideStationSpot(tent.grade, tent.model);
        if (spot.has_value()) {
            const LaidPiece station = Lay(anchor, LaidRole::Station, 0, InTentFrame(heading, spot.value()),
                params.blueprint_pegada_estacao_metros);
            out.station = station;
            LaidPiece table = station;
            const ArtSpot ahead = AheadOf(station.x, station.y, station.angle_z, kAlchemyArtForwardUnits);
            table.x = ahead.x;
            table.y = ahead.y;
            out.table_art = table;
            out.table_lift_units = 1.5f; // INTEGRACAO.txt z
        }
        if (with_fire) {
            out.fire = Lay(anchor, LaidRole::Campfire, 0, PlaceCampfire(heading, tent, params), params.blueprint_pegada_fogueira_metros);
        }
        const BarrierFit fit = ConjuredBarrierOf(tent.grade);
        out.barrier.role = LaidRole::Tent;
        out.barrier.x = Finite(anchor.x, 0.0f);
        out.barrier.y = Finite(anchor.y, 0.0f);
        out.barrier.angle_z = heading;
        out.barrier.scale = fit.scale;
        out.barrier_mesh = fit.mesh;
        out.barrier_lift_units = fit.lift_units;
        return out;
    }

    std::array<LaidPiece, 4> SpectralBedsOnFloor(const SpectralFloorFrame& frame)
    {
        const auto spots = BedSpotsOf(ShelterGrade::Especial, TentModel::Conjurado);
        const float center = OwnTentArtCenterUnits({ ShelterGrade::Especial, ShelterMaterial::Encerada, TentModel::Conjurado })
            * frame.scale / kConjuredShellScaleMaior;
        // The rendered floor is 0.35u above the shell origin, and above its
        // expanded Havok top. Add the bed's 0.70u convex skin and 0.25u
        // separation, all along the real floor normal.
        const float lift = 0.35f * frame.scale + 0.70f + 0.25f;
        const FloorPlane floor{ frame.origin[0], frame.origin[1], frame.origin[2],
            -frame.up[0] / frame.up[2], -frame.up[1] / frame.up[2] };
        std::array<LaidPiece, 4> beds;
        for (std::size_t i = 0; i < beds.size(); ++i) {
            const auto& spot = spots[i];
            // The shell faces the opposite way to the entrance heading.
            const auto point = SpectralPoint(frame, -spot.x, center - spot.y, lift);
            const float sx = -std::sin(spot.angle), cy = -std::cos(spot.angle);
            const float heading = std::atan2(frame.across[0] * sx + frame.along[0] * cy,
                frame.across[1] * sx + frame.along[1] * cy);
            auto& art = beds[i];
            art.role = LaidRole::Bed;
            art.index = static_cast<int>(i);
            art.x = point[0];
            art.y = point[1];
            art.support_z = point[2];
            art.angle_z = heading;
            art.tilt = TiltOnFloor(floor, heading);
            art.floor = floor;
        }
        return beds;
    }

    std::array<FootprintPoint, 9> SpectralBedBearingPoints(const LaidPiece& bed)
    {
        // The base convex is 86.4 x 144 u. The extra 2.5 u covers the
        // projected corners when the final slope differs from the shell.
        const float c = std::cos(bed.angle_z), s = std::sin(bed.angle_z);
        std::array<FootprintPoint, 9> points;
        std::size_t i = 0;
        for (const float y : { -74.5f, 0.0f, 74.5f }) {
            for (const float x : { -45.7f, 0.0f, 45.7f }) {
                points[i++] = { bed.x + x * c + y * s, bed.y - x * s + y * c };
            }
        }
        return points;
    }

    std::optional<SpectralBedSeat> FitSpectralBedToSupport(const LaidPiece& bed,
        const std::array<SpectralBearing, 9>& support)
    {
        if (!bed.floor || !bed.support_z || !std::ranges::all_of(support, [](const auto& p) {
            return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
        })) {
            return std::nullopt;
        }
        const auto seat = [&](float gx, float gy) -> std::optional<SpectralBedSeat> {
            const float magnitude = std::hypot(gx, gy);
            if (!(magnitude <= std::tan(12.0f / kRadiansToDegrees) + 0.0001f)) {
                return std::nullopt;
            }
            const float normal = std::hypot(1.0f, magnitude);
            float high = -std::numeric_limits<float>::infinity(), low = -high;
            for (const auto& p : support) {
                const float base = p.z - gx * (p.x - bed.x) - gy * (p.y - bed.y);
                high = std::max(high, base);
                low = std::min(low, base);
            }
            constexpr float kConvexRadius = 0.70f;
            constexpr float kGap = 0.75f;
            constexpr float kMaxRise = 28.0f; // the existing fitted-floor bearing limit
            constexpr float kMaxAir = 14.0f; // avoid leaving the low end visibly unsupported
            const float target = high + (kConvexRadius + kGap) * normal;
            const float max_gap = (high - low) / normal + kGap;
            if (std::abs(target - *bed.support_z) > kMaxRise || max_gap > kMaxAir) {
                return std::nullopt;
            }
            auto pose = bed;
            SeatOnFloor(pose, { bed.x, bed.y, high, gx, gy }, (kConvexRadius + kGap) * normal);
            return SpectralBedSeat{ pose, (target - high) / normal - kConvexRadius, max_gap };
        };

        // Compare the shell plane with a local slope estimated from all
        // three opposing edges, then keep the smaller visible air gap.
        const auto edge = [&](std::size_t start, std::size_t stride, std::size_t step) {
            std::array<float, 3> d{};
            for (std::size_t i = 0; i < 3; ++i) {
                const auto& a = support[start + i * stride];
                const auto& b = support[start + i * stride + step];
                d[0] += b.x - a.x;
                d[1] += b.y - a.y;
                d[2] += b.z - a.z;
            }
            return d;
        };
        const auto u = edge(0, 3, 2), v = edge(0, 1, 6);
        const float det = u[0] * v[1] - u[1] * v[0];
        const auto from_shell = seat(bed.floor->grade_x, bed.floor->grade_y);
        if (!(std::abs(det) > 1.0f)) {
            return std::nullopt;
        }
        const auto from_ground = seat((u[2] * v[1] - u[1] * v[2]) / det, (u[0] * v[2] - u[2] * v[0]) / det);
        return from_ground && (!from_shell || from_ground->max_clearance + 0.2f < from_shell->max_clearance) ?
            from_ground : from_shell;
    }

    bool IsInsideSpectralCanopy(const std::array<float, 3>& feet)
    {
        // Scaled shell-local units. The real floor extends 0..467.65
        // along the shell, Â±270 across. Use the inner path below the veil.
        return feet[1] > 0.0f && feet[1] < 467.65f && feet[2] >= -12.0f &&
            GreaterCanvasCoverage(feet[0], 234.0f - feet[1], feet[2]) > 0.0f;
    }

    std::optional<float> SpectralBedAimDistance(const std::array<float, 3>& origin,
        const std::array<float, 3>& direction, float limit)
    {
        // Approximate the sampled padded quilt, its raised centre, and
        // the pillow in the original bed's local axes. The native LOS
        // still has to reach that aim point before hitting the shell.
        constexpr std::array boxes{
            std::array{ -38.0f, -64.0f, 5.76f, 38.0f, 65.0f, 10.2f },
            std::array{ -32.0f, -46.0f, 7.0f, 32.0f, 42.0f, 11.9f },
            std::array{ -25.0f, 44.0f, 6.0f, 25.0f, 65.0f, 20.0f }
        };
        if (!(limit > 0.0f) || !std::isfinite(limit)) {
            return std::nullopt;
        }
        float closest = limit;
        bool hit = false;
        for (const auto& box : boxes) {
            float in = 0.0f, out = closest;
            for (std::size_t axis = 0; axis < origin.size(); ++axis) {
                if (!std::isfinite(origin[axis]) || !std::isfinite(direction[axis])) {
                    return std::nullopt;
                }
                if (std::abs(direction[axis]) < 0.0001f) {
                    if (origin[axis] < box[axis] || origin[axis] > box[axis + 3]) {
                        out = -1.0f;
                        break;
                    }
                    continue;
                }
                const float a = (box[axis] - origin[axis]) / direction[axis];
                const float b = (box[axis + 3] - origin[axis]) / direction[axis];
                in = std::max(in, std::min(a, b));
                out = std::min(out, std::max(a, b));
            }
            if (in > 0.0f && in <= out) {
                closest = in;
                hit = true;
            }
        }
        return hit ? std::optional{ closest } : std::nullopt;
    }

    void SeatConjuredCamp(ConjuredLayout& lay, const SiteSurvey& survey)
    {
        // This consumes the same accepted floor survey as the shell preview.
        const auto floor = MeasureLinedSeat(survey).plane;
        auto& shell = lay.shell;
        const float projection = std::cos(TiltOnFloor(floor, shell.angle_z).x);
        shell.ref_dx *= projection;
        shell.ref_dy *= projection;
        SeatOnFloor(shell, floor, 0.0f);
        const std::size_t center = kLinedSill / 2;
        lay.barrier.support_z = survey.lined_floor[center].ground_z;
        const auto beds = SpectralBedsOnFloor(SpectralFrameOf(shell));
        for (std::size_t j = 0; j < lay.bed_art.size(); ++j) {
            lay.bed_art[j] = beds[j];
            lay.beds[j] = BedMarkerPose(beds[j], BedArt::Spectral);
        }
        if (lay.station && lay.table_art) {
            SeatOnFloor(*lay.station, floor, 0.0f);
            SeatOnFloor(*lay.table_art, floor, lay.table_lift_units);
        }
        if (lay.fire) {
            const auto fire = std::ranges::find(survey.pieces, LaidRole::Campfire, &PieceSurvey::role);
            if (fire != survey.pieces.end()) {
                lay.fire->support_z = fire->samples[0].ground_z;
            }
        }
    }

    std::vector<StationKind> StationsOfCamp(const GroundPoint& camp, std::span<const GroundPoint> other_tents,
        std::span<const StationPoint> stations)
    {
        std::vector<StationKind> out;
        for (const auto& s : stations) {
            const float mine = std::hypot(s.x - camp.x, s.y - camp.y);
            bool nearer_other = false;
            for (const auto& t : other_tents) {
                if (std::hypot(s.x - t.x, s.y - t.y) < mine) {
                    nearer_other = true;
                    break;
                }
            }
            if (!nearer_other) {
                out.push_back(s.station);
            }
        }
        return out;
    }

    std::array<FootprintPoint, kFootprintSamples> FootprintSamples(const LaidPiece& piece)
    {
        std::array<FootprintPoint, kFootprintSamples> out{};
        out[0] = { piece.x, piece.y };
        const float r = piece.footprint_m * kUnitsPerMeter;
        const float a = Finite(piece.angle_z, 0.0f);
        constexpr float kQuarter = 1.57079633f;
        constexpr float kEighth = 0.78539816f;
        for (std::size_t i = 1; i < kFootprintSamples; ++i) {
            const float t = a + kEighth + kQuarter * static_cast<float>(i - 1);
            out[i] = { piece.x + std::sin(t) * r, piece.y + std::cos(t) * r };
        }
        return out;
    }

    float SlopeDegrees(const PieceSurvey& piece)
    {
        const float radius_units = piece.footprint_m * kUnitsPerMeter;
        const SiteSample& center = piece.samples[0];
        if (!(radius_units > 0.0f) || !center.has_ground || !std::isfinite(center.ground_z)) {
            return 0.0f;
        }
        float worst = 0.0f;
        for (std::size_t i = 1; i < kFootprintSamples; ++i) {
            const SiteSample& s = piece.samples[i];
            if (!s.has_ground || !std::isfinite(s.ground_z)) {
                continue;
            }
            const float degrees = std::atan2(std::abs(s.ground_z - center.ground_z), radius_units) * kRadiansToDegrees;
            worst = (std::max)(worst, degrees);
        }
        return worst;
    }

    float DoorRiseMeters(const PieceSurvey& piece)
    {
        const SiteSample& center = piece.samples[0];
        if (!piece.has_door || !piece.door.has_ground || !center.has_ground || !std::isfinite(piece.door.ground_z)
            || !std::isfinite(center.ground_z)) {
            return 0.0f;
        }
        return (piece.door.ground_z - center.ground_z) / kUnitsPerMeter;
    }

    float TentLiftUnits(const PieceSurvey& piece, const MapperParams& params)
    {
        const float rise = DoorRiseMeters(piece);
        const float limit = (std::max)(0.0f, Finite(params.blueprint_porta_desnivel_metros, 0.0f));
        if (!(rise > 0.0f) || rise > limit) {
            return 0.0f;
        }
        return rise * kUnitsPerMeter;
    }

    LinedSeat MeasureLinedSeat(const SiteSurvey& survey)
    {
        LinedSeat fit;
        const float base = survey.pieces.empty() ? 0.0f : survey.pieces.front().samples[0].ground_z;
        fit.plane = { survey.lined_anchor.x, survey.lined_anchor.y, base };
        // Fit on the inner floor grid. Beds are checked against the seat but
        // repeated samples under their corners don't pull the fit sideways.
        double sx = 0, sy = 0, sz = 0, xx = 0, yy = 0, xy = 0, xz = 0, yz = 0, n = 0;
        float low = std::numeric_limits<float>::infinity();
        float high = -low;
        for (std::size_t i = 0; i < (std::min)(survey.lined_floor.size(), kLinedSill); ++i) {
            const auto& point = survey.lined_floor[i];
            if (LinedRim(i, survey.lined_floor.size()) || !point.has_ground || !std::isfinite(point.ground_z)) {
                continue;
            }
            const double x = point.x - fit.plane.x;
            const double y = point.y - fit.plane.y;
            const double z = point.ground_z - base;
            sx += x; sy += y; sz += z;
            xx += x * x; yy += y * y; xy += x * y; xz += x * z; yz += y * z;
            ++n;
            low = (std::min)(low, point.ground_z);
            high = (std::max)(high, point.ground_z);
        }
        if (n >= 3 && high - low > 6.0f) {
            xx -= sx * sx / n;
            yy -= sy * sy / n;
            xy -= sx * sy / n;
            xz -= sx * sz / n;
            yz -= sy * sz / n;
            const double determinant = xx * yy - xy * xy;
            if (determinant > 1.0) {
                fit.plane.grade_x = static_cast<float>((yy * xz - xy * yz) / determinant);
                fit.plane.grade_y = static_cast<float>((xx * yz - xy * xz) / determinant);
            }
        }
        if (n > 0.0) {
            fit.plane.z = base + static_cast<float>((sz - fit.plane.grade_x * sx - fit.plane.grade_y * sy) / n);
        }
        // Translate the plane just above the high bearing point. Because the
        // residuals are against a tilted plane, a uniform slope adds no gap.
        float lift = 0.0f;
        for (std::size_t i = 0; i < survey.lined_floor.size(); ++i) {
            const auto& point = survey.lined_floor[i];
            if (!point.has_ground || LinedRim(i, survey.lined_floor.size()) || LinedSill(i, survey.lined_floor.size())) {
                continue;
            }
            lift = (std::max)(lift, point.ground_z - fit.plane.At(point.x, point.y));
        }
        fit.plane.z += lift;
        fit.floor_z = fit.plane.z;
        for (std::size_t i = 0; i < survey.lined_floor.size(); ++i) {
            const auto& point = survey.lined_floor[i];
            if (!point.has_ground) {
                continue;
            }
            const float gap = fit.plane.At(point.x, point.y) - point.ground_z;
            fit.gap_units = (std::max)(fit.gap_units, gap);
            if (LinedRim(i, survey.lined_floor.size()) || LinedSill(i, survey.lined_floor.size())) {
                continue;
            }
            if (gap >= fit.bearing_gap_units) {
                fit.bearing_gap_units = gap;
                fit.lowest_bearing = i;
            }
        }
        return fit;
    }

    SiteVerdict LinedEntrance(const SiteSurvey& survey, const FloorPlane& floor, const MapperParams& params)
    {
        SiteVerdict closest{ SiteRefusal::NoGround, 0, 0.0f };
        auto best_step = std::numeric_limits<float>::infinity();
        for (const auto col : { 1U, 0U, 2U }) { // centre and both sides of the opening
            const auto& near = survey.lined_approach[col];
            const auto& far = survey.lined_approach[3 + col];
            const auto& sill = survey.lined_floor.size() >= kLinedFittings ? survey.lined_floor[kLinedSill + col] : near;
            SiteVerdict blocked;
            for (const auto* point : { &sill, &near, &far }) {
                if (!point->has_ground || !std::isfinite(point->ground_z)) {
                    blocked = { SiteRefusal::NoGround, 0, 0.0f, *point };
                } else if (point->water_depth_m > 0.0f || (survey.has_water && point->ground_z < survey.water_z)) {
                    blocked = { SiteRefusal::Water, 0,
                        (std::max)(point->water_depth_m, (survey.water_z - point->ground_z) / kUnitsPerMeter), *point };
                } else if (point->obstacle_above_m > 0.15f) {
                    blocked = { SiteRefusal::Obstacle, 0, point->obstacle_above_m, *point };
                }
                if (!blocked.Valid()) {
                    break;
                }
            }
            if (!blocked.Valid()) {
                if (!closest.sample) {
                    closest = blocked;
                }
                continue;
            }
            const auto residual = [&floor](const SiteSample& s) { return s.ground_z - floor.At(s.x, s.y); };
            const float first = std::abs(residual(sill));
            const float second = std::abs(residual(sill) - residual(near));
            const float third = std::abs(residual(near) - residual(far));
            const float step = (std::max)({ first, second, third });
            const float meters = step / kUnitsPerMeter;
            if (meters <= params.blueprint_porta_desnivel_metros) {
                return { SiteRefusal::None, 0, meters };
            }
            if (step < best_step) {
                best_step = step;
                closest = { SiteRefusal::DoorSlope, 0, meters, step == first ? sill : step == second ? near : far };
            }
        }
        return closest;
    }

    namespace
    {
        constexpr std::size_t kSamplesPerBed = 10;
        constexpr float kFurnitureLift = 2.0f;

        SiteVerdict GroundContact(const SiteSurvey& survey, const SiteSample& point, int piece, float clearance)
        {
            if (!point.has_ground || !std::isfinite(point.ground_z)) {
                return { SiteRefusal::NoGround, piece, 0.0f, point };
            }
            const float water = std::max(point.water_depth_m,
                survey.has_water ? (survey.water_z - point.ground_z) / kUnitsPerMeter : 0.0f);
            if (water > 0.0f) {
                return { SiteRefusal::Water, piece, water, point };
            }
            if (point.obstacle_above_m > clearance) {
                return { SiteRefusal::Obstacle, piece, point.obstacle_above_m, point };
            }
            return {};
        }

        std::optional<float> ContinuousRise(const SiteSample& a, const SiteSample& b, float max_grade)
        {
            if (!(a.normal_z > 0.7f && b.normal_z > 0.7f) ||
                a.obstacle_above_m > 0.0f || b.obstacle_above_m > 0.0f) {
                return std::nullopt;
            }
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float along_a = -(a.normal_x * dx + a.normal_y * dy) / a.normal_z;
            const float along_b = -(b.normal_x * dx + b.normal_y * dy) / b.normal_z;
            const float run = std::hypot(dx, dy);
            if (std::abs(along_a - along_b) > 2.0f + 0.08f * run ||
                std::max(std::abs(along_a), std::abs(along_b)) > max_grade * run + 0.01f) {
                return std::nullopt; // steep or mismatched faces cannot erase a riser
            }
            return (along_a + along_b) * 0.5f;
        }

        std::span<const SiteSample> LinedBedContacts(const SiteSurvey& survey, std::size_t index)
        {
            const auto start = kLinedFittings + index * kSamplesPerBed;
            if (survey.lined_floor.size() < start + kSamplesPerBed) {
                return {};
            }
            return std::span{ survey.lined_floor }.subspan(start, kSamplesPerBed);
        }

        FloorPlane GroundedBedPlane(std::span<const SiteSample> samples, float yaw)
        {
            // Three rows across the bag and three samples along it. The
            // last ray is the use marker, not part of the bag's footprint.
            const float across_width = std::hypot(samples[7].x - samples[1].x, samples[7].y - samples[1].y);
            const float along_width = std::hypot(samples[5].x - samples[3].x, samples[5].y - samples[3].y);
            const float across = (samples[7].ground_z - samples[1].ground_z) / across_width;
            const float along = (samples[5].ground_z - samples[3].ground_z) / along_width;
            const float c = std::cos(yaw), s = std::sin(yaw);
            const auto& center = samples[4];
            FloorPlane floor{ center.x, center.y, center.ground_z, c * across + s * along, -s * across + c * along };
            float lift = 0.0f;
            for (const auto& sample : samples.first(9)) {
                lift = std::max(lift, sample.ground_z - floor.At(sample.x, sample.y));
            }
            floor.z += lift;
            return floor;
        }

        SiteVerdict GroundedInterior(const SiteSurvey& survey, const MapperParams& params)
        {
            constexpr std::size_t kBeds = 4;
            if (survey.lined_floor.size() != kLinedFittings + kBeds * kSamplesPerBed) {
                return { SiteRefusal::NoGround, 0, 0.0f };
            }
            if (const auto door = GroundedLinedEntrance(survey, params); !door.Valid()) {
                return door;
            }
            for (std::size_t i = 0; i < survey.lined_floor.size(); ++i) {
                if (!LinedRim(i, survey.lined_floor.size()) && !LinedSill(i, survey.lined_floor.size())) {
                    const auto result = GroundContact(survey, survey.lined_floor[i], 0, i < kLinedSill ? 0.15f : 0.06f);
                    if (!result.Valid()) {
                        return result;
                    }
                }
            }
            const float grade = std::tan(std::clamp(params.blueprint_inclinacao_maxima_graus, 0.0f, 45.0f) / kRadiansToDegrees);
            // Guard for a real ledge in the traversable part of the floor.
            for (std::size_t i = 0; i < kLinedSill; ++i) {
                if (LinedRim(i, survey.lined_floor.size())) {
                    continue;
                }
                const auto& a = survey.lined_floor[i];
                for (const auto j : { i + 1, i + kLinedGridSide }) {
                    if (LinedRim(j, survey.lined_floor.size())) {
                        continue;
                    }
                    const auto& b = survey.lined_floor[j];
                    const float run = std::hypot(a.x - b.x, a.y - b.y);
                    const float rise = b.ground_z - a.ground_z;
                    const auto continuous = ContinuousRise(a, b, grade);
                    const float residual = continuous ? std::abs(rise - *continuous) : 0.0f;
                    if (std::abs(rise) > grade * run + 6.0f ||
                        residual > params.blueprint_porta_desnivel_metros * kUnitsPerMeter) {
                        return { SiteRefusal::FoundationGap, 0, std::max(std::abs(rise), residual) / kUnitsPerMeter, b };
                    }
                }
            }
            for (std::size_t i = 0; i < kBeds; ++i) {
                const auto samples = LinedBedContacts(survey, i);
                // The direction of the long axis is the same used by the
                // placement. Computing it here also validates tent-only.
                const auto yaw = std::atan2(samples[5].x - samples[3].x, samples[5].y - samples[3].y);
                const auto floor = GroundedBedPlane(samples, yaw);
                if (floor.SlopeDegrees() > params.blueprint_inclinacao_maxima_graus + 0.001f) {
                    return { SiteRefusal::Slope, 0, floor.SlopeDegrees(), samples[4] };
                }
                for (const auto& sample : samples) {
                    const float clearance = std::abs(floor.At(sample.x, sample.y) - sample.ground_z) / kUnitsPerMeter;
                    if (clearance > params.blueprint_porta_desnivel_metros) {
                        return { SiteRefusal::FoundationGap, 0, clearance, sample };
                    }
                }
            }
            return {};
        }
    }

    SiteVerdict GroundedLinedEntrance(const SiteSurvey& survey, const MapperParams& params)
    {
        if (survey.lined_floor.size() < kLinedFittings) {
            return { SiteRefusal::NoGround, 0, 0.0f };
        }
        SiteVerdict first{ SiteRefusal::NoGround, 0, 0.0f };
        const float grade = std::tan(std::clamp(params.blueprint_inclinacao_maxima_graus, 0.0f, 45.0f) / kRadiansToDegrees);
        const auto step_between = [grade](const SiteSample& a, const SiteSample& b) {
            return std::abs(b.ground_z - a.ground_z - ContinuousRise(a, b, grade).value_or(0.0f)) / kUnitsPerMeter;
        };
        for (auto i : { 1U, 0U, 2U }) {
            const auto& sill = survey.lined_floor[kLinedSill + i];
            const auto& near = survey.lined_approach[i];
            const auto& far = survey.lined_approach[3 + i];
            SiteVerdict verdict;
            for (const auto* point : { &sill, &near, &far }) {
                verdict = GroundContact(survey, *point, 0, 0.15f);
                if (!verdict.Valid()) {
                    break;
                }
            }
            if (verdict.Valid()) {
                const float step = std::max(step_between(sill, near), step_between(near, far));
                if (step <= params.blueprint_porta_desnivel_metros) {
                    return { SiteRefusal::None, 0, step, sill };
                }
                verdict = { SiteRefusal::DoorSlope, 0, step, far };
            }
            if (!first.sample) {
                first = verdict;
            }
        }
        return first;
    }

    void AssignSupports(std::vector<LaidPiece>& laid, const SiteSurvey& survey, const MountPlan& plan, const MapperParams& params)
    {
        if (laid.empty() || laid.size() != survey.pieces.size()) {
            return;
        }
        std::optional<FloorPlane> floor;
        if (!survey.grounded_lined &&
            std::ranges::any_of(survey.lined_floor, [](const SiteSample& sample) { return sample.has_ground; })) {
            const auto fit = MeasureLinedSeat(survey);
            if (fit.plane.SlopeDegrees() <= std::min(kMaxLinedSlope, params.blueprint_inclinacao_maxima_graus) + 0.001f) {
                floor = fit.plane;
            }
        }
        const auto grounded_entrance = survey.grounded_lined ? GroundedLinedEntrance(survey, params) : SiteVerdict{};
        std::optional<float> fire = plan.pot_fire ? std::optional{ plan.pot_fire->z } : std::nullopt;
        for (std::size_t i = 0; i < laid.size(); ++i) {
            auto& piece = laid[i];
            const auto& sample = survey.pieces[i].samples[0];
            if (piece.role == LaidRole::Tent) {
                if (survey.grounded_lined) {
                    piece.grounded_lined = true;
                    if (grounded_entrance.Valid() && grounded_entrance.sample) {
                        piece.support_z = grounded_entrance.sample->ground_z;
                    }
                    if (survey.lined_clutter && GroundContact(survey, *survey.lined_clutter, 0, 0.15f).Valid()) {
                        piece.companion_support_z = survey.lined_clutter->ground_z;
                    }
                } else if (floor) {
                    const float forward_projection = std::cos(TiltOnFloor(*floor, piece.angle_z).x);
                    piece.ref_dx *= forward_projection;
                    piece.ref_dy *= forward_projection;
                    SeatOnFloor(piece, *floor, 0.0f);
                } else if (sample.has_ground) {
                    piece.support_z = sample.ground_z + TentLiftUnits(survey.pieces[i], params);
                    if (plan.tent && plan.tent->entry->grade == ShelterGrade::Improvisada &&
                        plan.tent_model == TentModel::Proprio && sample.normal_z > 0.0f) {
                        // Use the surveyed ground for the bedroll only. Keeping
                        // it horizontal on a ramp raises the front lip as much
                        // as its reach times the grade.
                        const FloorPlane bed_floor{ piece.x, piece.y, sample.ground_z,
                            -sample.normal_x / sample.normal_z, -sample.normal_y / sample.normal_z };
                        const auto coherent = [&](const SiteSample& p) {
                            return p.has_ground && std::abs(bed_floor.At(p.x, p.y) - p.ground_z) <= 8.0f;
                        };
                        if (bed_floor.SlopeDegrees() <= params.blueprint_inclinacao_maxima_graus + 0.001f &&
                            std::ranges::all_of(survey.pieces[i].samples, coherent)) {
                            piece.floor = bed_floor;
                        }
                    }
                }
            } else if (survey.grounded_lined && piece.role == LaidRole::Bed) {
                const auto contacts = LinedBedContacts(survey, static_cast<std::size_t>(piece.index));
                if (!contacts.empty() && std::ranges::all_of(contacts, &SiteSample::has_ground)) {
                    SeatOnFloor(piece, GroundedBedPlane(contacts, piece.angle_z), kFurnitureLift);
                }
            } else if (survey.pieces[i].has_grounded_alchemy) {
                const auto& art = survey.pieces[i].alchemy_art;
                if (sample.has_ground && std::ranges::all_of(art, &SiteSample::has_ground)) {
                    piece.support_z = sample.ground_z + kFurnitureLift;
                    piece.companion_support_z = std::ranges::max_element(art, {}, &SiteSample::ground_z)->ground_z + kFurnitureLift;
                }
            } else if (floor && (piece.role == LaidRole::Bed || piece.on_planned_floor)) {
                SeatOnFloor(piece, *floor, BedSpotLiftUnits(ShelterGrade::Especial, TentModel::Proprio));
            } else if (piece.role == LaidRole::Campfire && sample.has_ground) {
                fire = piece.support_z = sample.ground_z;
            } else if (piece.role == LaidRole::Station) {
                const auto kind = plan.stations[static_cast<std::size_t>(piece.index)].entry->station;
                if (kind == StationKind::Cooking) {
                    piece.support_z = fire;
                } else if (!piece.on_existing_floor && sample.has_ground) {
                    piece.support_z = sample.ground_z;
                }
            }
        }
    }

    void ApplyGroundHit(SiteSample& sample, bool continuous_land)
    {
        if (!sample.has_ground || !std::isfinite(sample.solid_z)) {
            return;
        }
        if (continuous_land) {
            sample.ground_z = sample.solid_z;
            sample.obstacle_above_m = 0.0f;
        } else {
            sample.obstacle_above_m = (std::max)(0.0f, sample.solid_z - sample.ground_z) / kUnitsPerMeter;
        }
    }

    void ConsiderSiteContact(std::optional<SiteContact>& nearest, SiteSample& sample, SiteContact contact)
    {
        if (contact.kind == SiteContactKind::Ignore) {
            ++sample.ignored_hits;
            return;
        }
        if (std::isfinite(contact.z) && (!nearest || contact.z > nearest->z)) {
            nearest = contact;
        }
    }

    void ApplySiteContact(SiteSample& sample, const SiteContact& contact, bool fixed_plane, const MapperParams& params)
    {
        sample.solid_z = contact.z;
        sample.normal_z = contact.normal_z;
        sample.normal_x = contact.normal_x;
        sample.normal_y = contact.normal_y;
        sample.layer = contact.layer;
        sample.ref = contact.ref;
        sample.base = contact.base;
        // A modest, upward fixed surface can carry a piece. The site still
        // has to pass the separate footprint grade and threshold checks.
        const float min_normal = std::cos(std::clamp(params.blueprint_inclinacao_maxima_graus, 0.0f, 45.0f) / kRadiansToDegrees);
        const bool walkable = contact.kind == SiteContactKind::FixedSurface && contact.normal_z >= min_normal
            && std::abs(contact.z - sample.land_z) <= 1.5f * kUnitsPerMeter;
        sample.fixed_support = !fixed_plane && walkable;
        ApplyGroundHit(sample, !fixed_plane && (contact.kind == SiteContactKind::Land || walkable));
    }

    void ConfirmSiteSupports(std::span<SiteSample> samples, const MapperParams& params)
    {
        const float max_grade = std::tan(std::clamp(params.blueprint_inclinacao_maxima_graus, 0.0f, 45.0f) / kRadiansToDegrees);
        for (auto& point : samples) {
            if (!point.fixed_support) {
                continue;
            }
            const bool continuous = std::ranges::any_of(samples, [&](const auto& nearby) {
                const float separation = std::hypot(point.x - nearby.x, point.y - nearby.y);
                const float z = nearby.fixed_support ? nearby.solid_z : nearby.ground_z;
                return nearby.has_ground && separation >= 10.0f && separation <= 160.0f
                    && std::abs(point.solid_z - z) <= max_grade * separation + 2.0f;
            });
            if (!continuous) {
                point.ground_z = point.land_z;
                point.fixed_support = false;
                ApplyGroundHit(point, false);
                if (point.water_z) {
                    point.water_depth_m = (std::max)(0.0f, *point.water_z - point.ground_z) / kUnitsPerMeter;
                }
            }
        }
    }

    void ConfirmLinedSupports(std::span<SiteSample> samples, const MapperParams& params)
    {
        const float cap = std::tan(std::clamp(params.blueprint_inclinacao_maxima_graus, 0.0f, 45.0f) / kRadiansToDegrees);
        std::vector<bool> carries(samples.size(), false);
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const auto& point = samples[i];
            if (!point.fixed_support || !(point.normal_z > 0.0f)) {
                continue;
            }
            std::optional<FootprintPoint> direction;
            for (const auto& neighbor : samples) {
                const float dx = neighbor.x - point.x;
                const float dy = neighbor.y - point.y;
                const float length = std::hypot(dx, dy);
                if (!neighbor.has_ground || length < 10.0f || length > 160.0f) {
                    continue;
                }
                // A non-bearing obstacle still has LAND below it. A second
                // surface is useful only if its height continues this face.
                const float dz = neighbor.ground_z - point.solid_z;
                const float tangent_z = -(point.normal_x * dx + point.normal_y * dy) / point.normal_z;
                if (std::abs(dz) > cap * length + 2.0f || std::abs(dz - tangent_z) > 14.0f) {
                    continue;
                }
                const FootprintPoint unit{ dx / length, dy / length };
                if (!direction) {
                    direction = unit;
                } else if (std::abs(direction->x * unit.y - direction->y * unit.x) >= 0.20f) {
                    carries[i] = true;
                    break;
                }
            }
        }
        for (std::size_t i = 0; i < samples.size(); ++i) {
            auto& point = samples[i];
            if (point.fixed_support && !carries[i]) {
                point.fixed_support = false;
                point.ground_z = point.land_z;
                ApplyGroundHit(point, false);
                if (point.water_z) {
                    point.water_depth_m = (std::max)(0.0f, *point.water_z - point.ground_z) / kUnitsPerMeter;
                }
            }
        }
    }

    SiteVerdict ValidateSite(const SiteSurvey& survey, const MapperParams& params)
    {
        if (survey.interior) {
            return { SiteRefusal::Interior, -1, 0.0f };
        }
        if (survey.in_combat) {
            return { SiteRefusal::Combat, -1, 0.0f };
        }
        const float distance = Finite(survey.distance_to_player_m, 0.0f);
        if (distance > params.blueprint_distancia_maxima_metros) {
            return { SiteRefusal::TooFar, -1, distance };
        }
        if (survey.grounded_lined) {
            if (const auto interior = GroundedInterior(survey, params); !interior.Valid()) {
                return interior;
            }
        }
        for (std::size_t p = 0; p < survey.pieces.size(); ++p) {
            const PieceSurvey& piece = survey.pieces[p];
            const int index = static_cast<int>(p);
            if (piece.role == LaidRole::Bed) {
                continue; // measured by the lined floor and bed footprints
            }
            if (!survey.lined_floor.empty() && piece.role == LaidRole::Tent) {
                continue; // its walkable floor is sampled in the tent frame
            }
            for (const SiteSample& s : piece.samples) {
                if (!s.has_ground || !std::isfinite(s.ground_z)) {
                    return { SiteRefusal::NoGround, index, 0.0f, s };
                }
                if (s.water_depth_m > 0.0f) {
                    return { SiteRefusal::Water, index, s.water_depth_m, s };
                }
                if (survey.has_water && s.ground_z < survey.water_z) {
                    return { SiteRefusal::Water, index, (survey.water_z - s.ground_z) / kUnitsPerMeter, s };
                }
            }
            const auto highest = std::ranges::max_element(piece.samples, {}, &SiteSample::obstacle_above_m);
            if (highest->obstacle_above_m > params.blueprint_obstaculo_metros) {
                return { SiteRefusal::Obstacle, index, highest->obstacle_above_m, *highest };
            }
            if (piece.has_grounded_alchemy) {
                for (const auto& sample : piece.alchemy_art) {
                    if (const auto result = GroundContact(survey, sample, index, 0.15f); !result.Valid()) {
                        return result;
                    }
                }
                const auto high = std::ranges::max_element(piece.alchemy_art, {}, &SiteSample::ground_z);
                const auto low = std::ranges::min_element(piece.alchemy_art, {}, &SiteSample::ground_z);
                const float gap = (high->ground_z - low->ground_z) / kUnitsPerMeter;
                if (gap > 0.45f) {
                    return { SiteRefusal::FoundationGap, index, gap, *low };
                }
            }
            const float slope = piece.on_lined_floor ? 0.0f : SlopeDegrees(piece);
            if (slope > params.blueprint_inclinacao_maxima_graus) {
                const float center = piece.samples.front().ground_z;
                const auto worst = std::ranges::max_element(piece.samples, {},
                    [center](const auto& s) { return std::abs(s.ground_z - center); });
                return { SiteRefusal::Slope, index, slope, *worst };
            }
            const float rise = DoorRiseMeters(piece);
            if (std::abs(rise) > params.blueprint_porta_desnivel_metros) {
                return { SiteRefusal::DoorSlope, index, rise, piece.door }; // D305
            }
        }
        if (!survey.lined_floor.empty() && !survey.grounded_lined) {
            const auto fit = MeasureLinedSeat(survey);
            for (std::size_t i = 0; i < survey.lined_floor.size(); ++i) {
                if (LinedSill(i, survey.lined_floor.size())) {
                    continue;
                }
                const auto& sample = survey.lined_floor[i];
                if (!LinedRim(i, survey.lined_floor.size())) {
                    if (!sample.has_ground || !std::isfinite(sample.ground_z)) {
                        return { SiteRefusal::NoGround, 0, 0.0f, sample };
                    }
                    if (sample.water_depth_m > 0.0f) {
                        return { SiteRefusal::Water, 0, sample.water_depth_m, sample };
                    }
                    if (survey.has_water && sample.ground_z < survey.water_z) {
                        return { SiteRefusal::Water, 0, (survey.water_z - sample.ground_z) / kUnitsPerMeter, sample };
                    }
                }
                // Terrain can support the raised floor. Solid objects that
                // cross its plane cannot, including protrusions under the bags.
                const float intrudes = sample.obstacle_above_m > 0.0f
                    ? sample.obstacle_above_m - (fit.plane.At(sample.x, sample.y) - sample.ground_z) / kUnitsPerMeter : 0.0f;
                if (intrudes > 0.06f) {
                    return { SiteRefusal::Obstacle, 0, intrudes, sample };
                }
            }
            const float slope = fit.plane.SlopeDegrees();
            if (slope > std::min(kMaxLinedSlope, params.blueprint_inclinacao_maxima_graus) + 0.001f) {
                return { SiteRefusal::Slope, 0, slope, survey.lined_floor[(std::min)(std::size_t{24}, survey.lined_floor.size() - 1)] };
            }
            if (const auto entrance = LinedEntrance(survey, fit.plane, params); !entrance.Valid()) {
                return entrance;
            }
            const float max_bearing_gap_units = survey.fitted_floor ? 28.0f : 56.0f;
            if (fit.bearing_gap_units > max_bearing_gap_units) {
                return { SiteRefusal::FoundationGap, 0, fit.bearing_gap_units / kUnitsPerMeter, survey.lined_floor[fit.lowest_bearing] };
            }
            // A short step between inner grid points isn't a slope. Reject
            // jumps left after subtracting the fitted grade.
            for (std::size_t i = 0; i < kLinedSill && survey.lined_floor.size() >= kLinedFittings; ++i) {
                if (LinedRim(i, survey.lined_floor.size())) {
                    continue;
                }
                const auto& a = survey.lined_floor[i];
                for (const auto j : { i + 1, i + kLinedGridSide }) {
                    if (LinedRim(j, survey.lined_floor.size())) {
                        continue;
                    }
                    const auto& b = survey.lined_floor[j];
                    const float run = std::hypot(a.x - b.x, a.y - b.y);
                    const float step = std::abs((b.ground_z - a.ground_z) - (fit.plane.At(b.x, b.y) - fit.plane.At(a.x, a.y)));
                    if (run > 0.0f && step > params.blueprint_porta_desnivel_metros * kUnitsPerMeter) {
                        return { SiteRefusal::FoundationGap, 0, step / kUnitsPerMeter, b };
                    }
                }
            }
        }
        return {};
    }

    bool CanPitchTentAlone(const SiteSurvey& survey, const SiteVerdict& full, const MapperParams& params)
    {
        if (full.piece < 0 || static_cast<std::size_t>(full.piece) >= survey.pieces.size()) {
            return false;
        }
        const auto role = survey.pieces[full.piece].role;
        if (role != LaidRole::Campfire && role != LaidRole::Station) {
            return false;
        }
        SiteSurvey tent = survey;
        std::erase_if(tent.pieces, [](const auto& p) { return p.role != LaidRole::Tent; });
        return !tent.pieces.empty() && ValidateSite(tent, params).Valid();
    }
}
