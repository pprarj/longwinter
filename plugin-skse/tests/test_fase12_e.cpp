// test_fase12_e.cpp
// Longwinter - Fase 12 etapa E (the own tents, made by the Codex).
//
// The switch [Acampamento] iModeloTenda (D278): 0 keeps the Nordic tents of
// before, 1 pitches the own model of the same catalog line, with its own
// size, bedrolls, table and lantern measured on its mesh. Both models are the
// same line: breaking camp gives back the same kit (D276).

#include "TestFramework.h"

#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/Ini.h"
#include "Mapper/MapperParams.h"
#include "Mapper/SettingsCatalog.h"

#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace
{
    namespace M = Longwinter::Mapper;

    const M::CampCatalogEntry* TentOf(M::ShelterGrade grade, M::ShelterMaterial material)
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Tent && entry.grade == grade && entry.material == material) {
                return &entry;
            }
        }
        return nullptr;
    }

    const M::CampCatalogEntry* AlchemyKit()
    {
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Station && entry.station == M::StationKind::Alchemy && entry.permanent) {
                return &entry;
            }
        }
        return nullptr;
    }

    M::MapperParams WithModel(const std::string& text)
    {
        M::MapperParams mapper;
        Longwinter::Engine::Thermal::ThermalParams thermal;
        Longwinter::Apply::ConsequenceParams consequences;
        M::DebugFlags debug;
        Longwinter::Apply::VisualParams visual;
        M::ApplyIni(M::Ini::Parse(text), mapper, thermal, consequences, debug, visual);
        return mapper;
    }

    M::MountPlan Plan(const M::CampCatalogEntry* tent, const M::MapperParams& params, bool table = false)
    {
        M::MountRequest request;
        request.kits = { { tent->kit_local, 0, 1 } };
        if (table) {
            request.kits.push_back({ AlchemyKit()->kit_local, 0, 1 });
        }
        return M::PlanMount(request, params);
    }

    const M::LaidPiece* Piece(const std::vector<M::LaidPiece>& laid, M::LaidRole role)
    {
        for (const auto& piece : laid) {
            if (piece.role == role) {
                return &piece;
            }
        }
        return nullptr;
    }

    const std::vector<std::pair<M::ShelterGrade, M::ShelterMaterial>> kTents = {
        { M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples },
        { M::ShelterGrade::Basica, M::ShelterMaterial::Encerada }, { M::ShelterGrade::Basica, M::ShelterMaterial::Forrada },
        { M::ShelterGrade::Avancada, M::ShelterMaterial::Encerada }, { M::ShelterGrade::Avancada, M::ShelterMaterial::Forrada },
        { M::ShelterGrade::Especial, M::ShelterMaterial::Encerada }, { M::ShelterGrade::Especial, M::ShelterMaterial::Forrada },
    };
}

// --- The switch (D278) ---

LW_TEST(Fase12E_Switch_DefaultIsTheOwnTentsSinceFase12F)
{
    // Fase 12 F (D352): the default turned to 1.
    LW_CHECK_EQ(M::MapperParams{}.modelo_tenda, 1);
    LW_CHECK_EQ(WithModel("").modelo_tenda, 1);
    LW_CHECK_EQ(WithModel("[Acampamento]\niModeloTenda = 0\n").modelo_tenda, 0);
    // Outside 0..1: rejected, the default stays.
    LW_CHECK_EQ(WithModel("[Acampamento]\niModeloTenda = 2\n").modelo_tenda, 1);
    LW_CHECK_EQ(WithModel("[Acampamento]\niModeloTenda = -1\n").modelo_tenda, 1);
    const auto* tent = TentOf(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada);
    LW_CHECK(Plan(tent, WithModel("")).tent_model == M::TentModel::Proprio);
    LW_CHECK(Plan(tent, WithModel("[Acampamento]\niModeloTenda = 0\n")).tent_model == M::TentModel::Atual);
}

LW_TEST(Fase12E_Switch_InTheMenuAsAChoiceDefaultOne)
{
    bool found = false;
    for (const auto& entry : M::SettingsCatalog()) {
        if (entry.section == "Acampamento" && entry.key == "iModeloTenda") {
            found = true;
            LW_CHECK(entry.kind == M::SettingKind::Choice);
            LW_CHECK(entry.def == "1"); // D352
            LW_CHECK_EQ(M::SettingChoices(entry).size(), std::size_t{ 2 });
        }
    }
    LW_CHECK(found);
}

// --- The catalog: one line, two arts (D276) ---

LW_TEST(Fase12E_Catalog_EveryTentHasItsOwnModelAndBothFindTheLine)
{
    std::set<std::uint32_t> locals;
    for (const auto& [grade, material] : kTents) {
        const auto* entry = TentOf(grade, material);
        LW_CHECK(entry != nullptr);
        if (!entry) {
            continue;
        }
        LW_CHECK(entry->own_placed_local != 0);
        LW_CHECK(entry->own_ghost_local != 0);
        LW_CHECK(entry->own_placed_local != entry->placed_local);
        LW_CHECK(locals.insert(entry->own_placed_local).second);
        LW_CHECK(M::FindCampPlaced(entry->own_placed_local) == entry);
        LW_CHECK(M::FindCampPlaced(entry->placed_local) == entry);
        LW_CHECK(M::ModelOfPlaced(entry->own_placed_local) == M::TentModel::Proprio);
        LW_CHECK(M::ModelOfPlaced(entry->placed_local) == M::TentModel::Atual);
        LW_CHECK(M::OwnTentGeometryOf(grade, material).has_value());
    }
    // The stations have no own model.
    LW_CHECK_EQ(AlchemyKit()->own_placed_local, 0u);
    LW_CHECK(M::ModelOfPlaced(AlchemyKit()->placed_local) == M::TentModel::Atual);
}

// --- Size and layout by model (D278) ---

LW_TEST(Fase12E_Layout_OwnTentTurnedAtScaleOneWithItsBeds)
{
    const auto own = WithModel("[Acampamento]\niModeloTenda = 1\n");
    const auto old = WithModel("[Acampamento]\niModeloTenda = 0\n");
    const M::SiteAnchor anchor{ 500.0f, -300.0f, 0.5f };
    for (const auto& [grade, material] : kTents) {
        const auto* entry = TentOf(grade, material);
        const auto plan_own = Plan(entry, own);
        const auto plan_old = Plan(entry, old);
        const auto laid_own = M::LayoutCamp(anchor, plan_own, own);
        const auto laid_old = M::LayoutCamp(anchor, plan_old, old);
        const auto* tent_own = Piece(laid_own, M::LaidRole::Tent);
        const auto* tent_old = Piece(laid_old, M::LaidRole::Tent);
        LW_CHECK(tent_own != nullptr && tent_old != nullptr);
        if (!tent_own || !tent_old) {
            continue;
        }
        // The own mesh opens at its -Y: the ref turned by pi, at its own size.
        LW_CHECK_NEAR(tent_own->angle_z, 0.5f + 3.14159265f, 1e-4f);
        LW_CHECK_NEAR(tent_old->angle_z, 0.5f, 1e-4f);
        LW_CHECK_EQ(tent_own->scale, M::OwnShellScale(grade));
        LW_CHECK_EQ(tent_old->scale, entry->scale);
        // The bedrolls: the line's count in either model (1/1/2/4).
        LW_CHECK_EQ(M::LayoutBeds(anchor, plan_own, own).size(), static_cast<std::size_t>(entry->beds));
        LW_CHECK_EQ(M::LayoutBeds(anchor, plan_old, old).size(), static_cast<std::size_t>(entry->beds));
        // The footprint is the measured radius.
        const auto geometry = M::OwnTentGeometryOf(grade, material);
        LW_CHECK_NEAR(tent_own->footprint_m, geometry->raio_metros, 1e-4f);
        // The lantern only in the permanent ones, both models.
        LW_CHECK_EQ(M::LayoutLantern(anchor, plan_own, own).has_value(), entry->permanent);
    }
}

LW_TEST(Fase12E_Layout_OwnTentsMeasuredNumbers)
{
    const M::Shelter small{ M::ShelterGrade::Basica, M::ShelterMaterial::Encerada, M::TentModel::Proprio };
    const M::MapperParams params;
    // Fase 12 F (D349): the consolidated meshes.
    LW_CHECK_NEAR(M::TentRadiusMeters(small, params), 1.71f, 1e-4f);
    LW_CHECK_NEAR(M::TentFrontMeters(small, params), 1.48f, 1e-4f);
    LW_CHECK_NEAR(M::TentSideMeters(small, params), 2.24f, 1e-4f);
    const M::Shelter large_hide{ M::ShelterGrade::Especial, M::ShelterMaterial::Forrada, M::TentModel::Proprio };
    LW_CHECK_NEAR(M::TentRadiusMeters(large_hide, params), 4.24f, 1e-4f);
    // The Nordic tent keeps the [Abrigo] values.
    const M::Shelter small_old{ M::ShelterGrade::Basica, M::ShelterMaterial::Encerada };
    LW_CHECK_NEAR(M::TentRadiusMeters(small_old, params), M::GradeValuesOf(M::ShelterGrade::Basica, params).raio_metros, 1e-4f);
    // The bedrolls of the own small tent lie across it; the large one's four in a row.
    LW_CHECK_EQ(M::BedSpotsOf(M::ShelterGrade::Basica, M::TentModel::Proprio).size(), std::size_t{ 1 });
    LW_CHECK_EQ(M::BedSpotsOf(M::ShelterGrade::Especial, M::TentModel::Proprio).size(), std::size_t{ 4 });
    LW_CHECK_NEAR(M::BedSpotsOf(M::ShelterGrade::Basica, M::TentModel::Proprio).front().angle, 1.57079633f, 1e-6f);
}

LW_TEST(Fase12E_Layout_TableInsideTheMediumAndLargeOwnTents)
{
    using M::StationKind;
    using M::StationSide;
    LW_CHECK(M::StationSideOf(StationKind::Alchemy, M::ShelterGrade::Especial, M::TentModel::Proprio) == StationSide::Inside);
    // Fase 12 F (D350): the medium one has the table of its layout.json.
    LW_CHECK(M::StationSideOf(StationKind::Alchemy, M::ShelterGrade::Avancada, M::TentModel::Proprio) == StationSide::Inside);
    LW_CHECK(M::StationSideOf(StationKind::Alchemy, M::ShelterGrade::Basica, M::TentModel::Proprio) == StationSide::Outside);
    // The Nordic ones as the 12 D left them.
    LW_CHECK(M::StationSideOf(StationKind::Alchemy, M::ShelterGrade::Basica) == StationSide::Inside);
    LW_CHECK(M::StationSideOf(StationKind::Alchemy, M::ShelterGrade::Avancada) == StationSide::Inside);
    // Fase 12 F (D351): the own small tent lays no table - it stays packed.
    const auto own = WithModel("[Acampamento]\niModeloTenda = 1\n");
    const auto plan = Plan(TentOf(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada), own, true);
    const auto laid = M::LayoutCamp(M::SiteAnchor{}, plan, own);
    const M::LaidPiece* table = nullptr;
    for (const auto& piece : laid) {
        if (piece.role == M::LaidRole::Station) {
            table = &piece;
        }
    }
    LW_CHECK(table == nullptr);
    LW_CHECK_EQ(plan.stations_left_out, 1);
}

LW_TEST(Fase12E_Layout_TableUsedAloneFollowsTheOwnTentNearby)
{
    const auto own = WithModel("[Acampamento]\niModeloTenda = 1\n");
    M::MountRequest request;
    request.kits = { { AlchemyKit()->kit_local, 0, 1 } };
    request.camp_nearby = true;
    // The own large tent pitched with the camp heading 0: its ref at pi.
    request.tent_nearby = M::NearbyTent{ 100.0f, 200.0f, 3.14159265f, M::ShelterGrade::Especial, M::TentModel::Proprio };
    request.chosen_kit = AlchemyKit()->kit_local;
    const auto plan = M::PlanMount(request, own);
    const auto laid = M::LayoutCamp(M::SiteAnchor{}, plan, own);
    LW_CHECK_EQ(laid.size(), std::size_t{ 1 });
    if (!laid.empty()) {
        // Fase 12 F (D350): the use point of the Codex table; the nearby
        // tent's x/y is its camp point (D349).
        LW_CHECK_NEAR(laid.front().x, 100.0f, 1e-2f);
        LW_CHECK_NEAR(laid.front().y, 200.0f - 75.7f, 1e-2f);
    }
}

// --- The shelter: the own tent's measured radius (D278) ---

LW_TEST(Fase12E_Shelter_OwnRadiusIsTheMeasuredOne)
{
    const M::MapperParams params;
    const M::Shelter own{ M::ShelterGrade::Basica, M::ShelterMaterial::Encerada, M::TentModel::Proprio };
    const M::Shelter old{ M::ShelterGrade::Basica, M::ShelterMaterial::Encerada };
    LW_CHECK_NEAR(M::ShelterRadiusMeters(own, params), 1.71f, 1e-4f); // D349
    const float at = 2.5f * M::kUnitsPerMeter; // outside the own small tent, inside the Nordic one's radius
    LW_CHECK(M::ResolveShelter({ { own, at } }, params).grade == M::ShelterGrade::None);
    LW_CHECK(M::ResolveShelter({ { old, at } }, params).grade == M::ShelterGrade::Basica);
    LW_CHECK(M::ResolveShelter({ { own, 1.0f * M::kUnitsPerMeter } }, params).model == M::TentModel::Proprio);
}