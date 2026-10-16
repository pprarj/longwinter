#include "Mapper/CampPlan.h"

#include "Engine/Thermal/ThermalModel.h"

#include <algorithm>
#include <cmath>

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

        float TentRadiusMeters(const Shelter& tent, const MapperParams& params)
        {
            if (tent.grade == ShelterGrade::None) {
                return 0.0f;
            }
            return (std::max)(0.0f, Finite(GradeValuesOf(tent.grade, params).raio_metros, 0.0f));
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
        }
        return "?";
    }

    const char* ToString(MountRefusal refusal)
    {
        switch (refusal) {
        case MountRefusal::None: return "none";
        case MountRefusal::Interior: return "interior";
        case MountRefusal::AlreadyCamped: return "already_camped";
        case MountRefusal::NothingToMount: return "nothing_to_mount";
        }
        return "?";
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
            if (entry.placed_local == placed_local) {
                return &entry;
            }
        }
        return nullptr;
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

    MountPlan PlanMount(const MountRequest& request, const MapperParams& params, const ShelterScorer& scorer)
    {
        MountPlan plan;
        if (request.interior) {
            plan.refusal = MountRefusal::Interior;
            return plan;
        }
        if (request.camp_nearby) {
            plan.refusal = MountRefusal::AlreadyCamped;
            return plan;
        }

        // --- Fogueira primeiro: o scorer da tenda mede com ela ---
        const int need = static_cast<int>(std::ceil((std::max)(0.0f, Finite(params.fogueira_lenha, 0.0f))));
        int total = 0;
        for (const auto& held : request.firewood) {
            total += (std::max)(0, held.count);
        }
        if (need > 0 && total >= need) {
            std::vector<FirewoodHolding> ordered = request.firewood;
            std::stable_sort(ordered.begin(), ordered.end(),
                [](const FirewoodHolding& a, const FirewoodHolding& b) { return a.holder < b.holder; });
            int left = need;
            for (const auto& held : ordered) {
                if (left <= 0) {
                    break;
                }
                const int take = (std::min)(left, (std::max)(0, held.count));
                if (take > 0) {
                    plan.firewood_takes.push_back({ held.holder, take });
                    left -= take;
                }
            }
            plan.campfire = true;
        }

        // --- Tenda: o melhor grau, e o material pelo modelo ---
        ShelterGrade best_grade = ShelterGrade::None;
        for (const auto& entry : kCatalog) {
            if (entry.kind == CampPieceKind::Tent && entry.grade > best_grade && FirstHolder(request.kits, entry)) {
                best_grade = entry.grade;
            }
        }
        if (best_grade != ShelterGrade::None) {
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

        // --- Estacoes: uma de cada tipo, a permanente antes ---
        for (const StationKind station : { StationKind::Alchemy, StationKind::Cooking, StationKind::Tanning, StationKind::Grindstone }) {
            std::optional<MountTake> pick;
            for (const bool permanent : { true, false }) {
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
            if (pick) {
                plan.stations.push_back(*pick);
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
            const float forward = TentRadiusMeters(shelter, mapper) + mapper.acampamento_fogueira_folga_metros;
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

    Placement PlaceBed(float heading, const Shelter& tent, const MapperParams& params)
    {
        // Behind the tent center (negative forward), half the tent radius.
        const float h = Finite(heading, 0.0f);
        const float depth = (tent.grade == ShelterGrade::None
                ? 0.0f
                : TentRadiusMeters(tent, params) * 0.5f);
        const float units = depth * kUnitsPerMeter;
        return { -std::sin(h) * units, -std::cos(h) * units, h };
    }

    Placement PlaceCampfire(float heading, const Shelter& tent, const MapperParams& params)
    {
        const float h = Finite(heading, 0.0f);
        const float meters = tent.grade == ShelterGrade::None
            ? params.acampamento_sem_tenda_metros
            : TentRadiusMeters(tent, params) + params.acampamento_fogueira_folga_metros;
        const float units = meters * kUnitsPerMeter;
        return { std::sin(h) * units, std::cos(h) * units, h };
    }

    Placement PlaceStation(float heading, int index, const Shelter& tent, const MapperParams& params)
    {
        const float h = Finite(heading, 0.0f);
        const int i = (std::max)(0, index);
        const float side = (i % 2 == 0) ? 1.0f : -1.0f; // direita, esquerda, direita...
        const float row = static_cast<float>(i / 2);
        const float lateral = (tent.grade == ShelterGrade::None
                ? params.acampamento_sem_tenda_metros
                : TentRadiusMeters(tent, params) + params.acampamento_estacao_folga_metros)
            * kUnitsPerMeter * side;
        const float back = -row * params.acampamento_estacao_passo_metros * kUnitsPerMeter;

        // direita = (cos h, -sin h); frente = (sin h, cos h)
        Placement out;
        out.dx = std::cos(h) * lateral + std::sin(h) * back;
        out.dy = -std::sin(h) * lateral + std::cos(h) * back;
        // Virada para o centro do acampamento.
        out.angle_z = std::atan2(-out.dx, -out.dy);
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
            const StrikePlanItem item{ entry, i };
            (IsReusable(ToCampPiece(*entry)) ? plan.back_to_player : plan.left_behind).push_back(item);
        }
        return plan;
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
}
