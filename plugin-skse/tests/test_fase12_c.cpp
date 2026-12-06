// test_fase12_c.cpp
// Longwinter - Fase 12 etapa C (catalogo de tendas e dormir no saco).
//
// The seven tents (D244, D246, D249): the list, the price rising with the
// size and the hide above the canvas, the material's two axes (D245), the
// bedrolls per size (D247), the single-use tent that is spent on strike and
// asks first (D246), and the two menus (D248).

#include "TestFramework.h"

#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/MapperParams.h"

#include <cmath>
#include <string>
#include <vector>

namespace
{
    namespace M = Longwinter::Mapper;

    std::vector<const M::CampCatalogEntry*> Tents()
    {
        std::vector<const M::CampCatalogEntry*> out;
        for (const auto& entry : M::CampCatalog()) {
            if (entry.kind == M::CampPieceKind::Tent) {
                out.push_back(&entry);
            }
        }
        return out;
    }

    const M::CampCatalogEntry* TentOf(M::ShelterGrade grade, M::ShelterMaterial material)
    {
        for (const auto* entry : Tents()) {
            if (entry->grade == grade && entry->material == material) {
                return entry;
            }
        }
        return nullptr;
    }

    M::MountPlan PlanWith(const M::CampCatalogEntry* tent)
    {
        M::MountPlan plan;
        plan.tent = M::MountTake{ tent, 0 };
        return plan;
    }

    constexpr M::ShelterGrade kSizes[] = { M::ShelterGrade::Basica, M::ShelterGrade::Avancada, M::ShelterGrade::Especial };
    constexpr M::ShelterMaterial kSix[] = { M::ShelterMaterial::Encerada, M::ShelterMaterial::Forrada };
}

// --- Item 1: the catalog ---

LW_TEST(Fase12C_Catalog_HasSevenTents)
{
    const auto tents = Tents();
    LW_CHECK_EQ(tents.size(), std::size_t{ 7 });
    for (const auto grade : kSizes) {
        for (const auto material : kSix) {
            const auto* entry = TentOf(grade, material);
            LW_CHECK(entry != nullptr);
            if (entry) {
                LW_CHECK(entry->permanent);
            }
        }
    }
    const auto* norp = TentOf(M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples);
    LW_CHECK(norp != nullptr);
    if (norp) {
        LW_CHECK(!norp->permanent);
        LW_CHECK_EQ(std::string(norp->editor_id), std::string("LW_KitTentImprovisadaSimples"));
        // Records from the next free ESP id (0x8E9 at the 12 B): kit 8EC, ACTI 8EB.
        LW_CHECK_EQ(norp->kit_local, 0x8ECu);
        LW_CHECK_EQ(norp->placed_local, 0x8EBu);
    }
    // The six old ids stay (D244: a pitched old tent is the same base).
    LW_CHECK_EQ(TentOf(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada)->placed_local, 0x810u);
    LW_CHECK_EQ(TentOf(M::ShelterGrade::Especial, M::ShelterMaterial::Forrada)->kit_local, 0x835u);
}

LW_TEST(Fase12C_Catalog_PriceRisesWithSizeAndHideCostsMore)
{
    const auto* norp = TentOf(M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples);
    int previous_canvas = norp ? norp->value : 0;
    LW_CHECK(previous_canvas > 0);
    for (const auto grade : kSizes) {
        const auto* canvas = TentOf(grade, M::ShelterMaterial::Encerada);
        const auto* hide = TentOf(grade, M::ShelterMaterial::Forrada);
        LW_CHECK(canvas && hide);
        if (!canvas || !hide) {
            continue;
        }
        LW_CHECK(canvas->value > previous_canvas);
        LW_CHECK(hide->value > canvas->value);
        LW_CHECK(hide->weight > canvas->weight);
        previous_canvas = canvas->value;
    }
}

LW_TEST(Fase12C_Catalog_ScaleAndBedsBySize)
{
    const float scales[] = { 1.0f, 1.3f, 1.5f };
    const int beds[] = { 1, 2, 4 };
    for (std::size_t i = 0; i < 3; ++i) {
        for (const auto material : kSix) {
            const auto* entry = TentOf(kSizes[i], material);
            LW_CHECK(entry != nullptr);
            if (entry) {
                LW_CHECK_NEAR(entry->scale, scales[i], 1e-6);
                LW_CHECK_EQ(entry->beds, beds[i]);
                LW_CHECK_NEAR(entry->entrance_degrees, 0.0, 1e-6); // the NorG opens at +Y
            }
        }
    }
    const auto* norp = TentOf(M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples);
    LW_CHECK(norp && norp->beds == 1 && norp->scale == 1.0f);
}

// --- Item 2: the material has an effect (D245) ---

LW_TEST(Fase12C_Material_CanvasSealsHideInsulatesPlainBelowBoth)
{
    const M::MapperParams params;
    const auto canvas = M::MaterialValuesOf(M::ShelterMaterial::Encerada, params);
    const auto hide = M::MaterialValuesOf(M::ShelterMaterial::Forrada, params);
    const auto plain = M::MaterialValuesOf(M::ShelterMaterial::Simples, params);
    // Wind and rain: the canvas keeps out more (the wind: as much as the
    // hide, D245 - D030 holds for the six; the plain canvas lets some in).
    LW_CHECK(canvas.veda_vento >= hide.veda_vento);
    LW_CHECK(hide.veda_vento > plain.veda_vento);
    LW_CHECK(canvas.barra_chuva > hide.barra_chuva);
    LW_CHECK(hide.barra_chuva >= plain.barra_chuva);
    // Warmth: the hide sits higher.
    LW_CHECK(hide.piso_desloca > canvas.piso_desloca);
    LW_CHECK(canvas.piso_desloca > plain.piso_desloca);
    const float norp = M::ShelterFloor({ M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples }, params);
    LW_CHECK(norp < M::ShelterFloor({ M::ShelterGrade::Basica, M::ShelterMaterial::Encerada }, params));
    LW_CHECK(norp < M::ShelterFloor({ M::ShelterGrade::Basica, M::ShelterMaterial::Forrada }, params));
}

LW_TEST(Fase12C_Material_WindInsideFollowsTheCanvas)
{
    const M::MapperParams params;
    M::CellClimate place;
    place.ambient_temp = -50.0f;
    place.wind_raw = 10.0f;
    const auto in = [&](M::ShelterGrade grade, M::ShelterMaterial material) {
        return M::ApplyShelter(place, { grade, material }, Longwinter::Engine::Thermal::Difficulty::Intermediario, params);
    };
    LW_CHECK_NEAR(in(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada).wind_raw, 0.0, 1e-5);
    LW_CHECK_NEAR(in(M::ShelterGrade::Basica, M::ShelterMaterial::Forrada).wind_raw, 0.0, 1e-5);
    LW_CHECK_NEAR(in(M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples).wind_raw, 0.7, 1e-4);
    LW_CHECK(in(M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples).sheltered);
    // Out of range in the .ini, it clamps: never more wind than outside.
    M::MapperParams wild = params;
    wild.material_simples.veda_vento = -3.0f;
    LW_CHECK_NEAR(M::ApplyShelter(place, { M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples },
                      Longwinter::Engine::Thermal::Difficulty::Intermediario, wild)
                      .wind_raw,
        10.0, 1e-4);
}

// --- Item 4: the bedrolls (D247) ---

LW_TEST(Fase12C_Beds_CountBySizeInsideTheFootprint)
{
    const M::MapperParams params;
    for (const auto* entry : Tents()) {
        for (const float heading : { 0.0f, 1.5707963f, 2.5f }) {
            const M::SiteAnchor anchor{ 1000.0f, -500.0f, heading };
            const auto beds = M::LayoutBeds(anchor, PlanWith(entry), params);
            LW_CHECK_EQ(beds.size(), static_cast<std::size_t>(entry->beds));
            const float reach = M::TentRadiusMeters({ entry->grade, entry->material }, params) * M::kUnitsPerMeter;
            for (std::size_t i = 0; i < beds.size(); ++i) {
                LW_CHECK(beds[i].role == M::LaidRole::Bed);
                LW_CHECK_EQ(beds[i].index, static_cast<int>(i)); // 0 is the player's
                LW_CHECK(std::hypot(beds[i].x - anchor.x, beds[i].y - anchor.y) < reach);
                for (std::size_t j = 0; j < i; ++j) {
                    // A bedroll is 84.6 units wide: side by side, never on top.
                    LW_CHECK(std::hypot(beds[i].x - beds[j].x, beds[i].y - beds[j].y) >= 86.0f);
                }
            }
            const auto first = M::LayoutBed(anchor, PlanWith(entry), params);
            LW_CHECK(first.has_value() && !beds.empty() && first->x == beds.front().x && first->y == beds.front().y);
        }
    }
    LW_CHECK(M::LayoutBeds({}, M::MountPlan{}, params).empty());
}

LW_TEST(Fase12C_Layout_TentCarriesItsScale)
{
    const M::MapperParams params;
    for (const auto* entry : Tents()) {
        const auto laid = M::LayoutCamp({}, PlanWith(entry), params);
        LW_CHECK(!laid.empty() && laid.front().role == M::LaidRole::Tent);
        if (!laid.empty()) {
            LW_CHECK_NEAR(laid.front().scale, entry->scale, 1e-6);
        }
    }
}

// --- Item 3: the single-use tent (D246) ---

LW_TEST(Fase12C_SingleUse_SpentOnStrikeAndAsksFirst)
{
    const M::MapperParams params;
    const auto* norp = TentOf(M::ShelterGrade::Improvisada, M::ShelterMaterial::Simples);
    const auto* small = TentOf(M::ShelterGrade::Basica, M::ShelterMaterial::Encerada);
    LW_CHECK(norp && small);
    if (!norp || !small) {
        return;
    }
    const auto spent = M::PlanStrike({ { norp->placed_local, 100.0f } }, params);
    LW_CHECK(spent.back_to_player.empty());
    LW_CHECK_EQ(spent.removed.size(), std::size_t{ 1 });
    LW_CHECK(M::StrikeSpendsTent(spent));

    const auto kept = M::PlanStrike({ { small->placed_local, 100.0f } }, params);
    LW_CHECK_EQ(kept.back_to_player.size(), std::size_t{ 1 });
    LW_CHECK(!M::StrikeSpendsTent(kept));

    // A single-use station spends, but it is not a tent: no question (D195 as before).
    const auto* station = M::FindCampKit(0x841); // LW_KitStationAlchemyDisp
    LW_CHECK(station != nullptr && !station->permanent);
    if (station) {
        LW_CHECK(!M::StrikeSpendsTent(M::PlanStrike({ { station->placed_local, 100.0f } }, params)));
    }
    // The piece rule: a tent is reusable by its version now, as a station.
    M::CampPiece piece;
    piece.kind = M::CampPieceKind::Tent;
    piece.permanent = false;
    LW_CHECK(!M::IsReusable(piece));
    piece.permanent = true;
    LW_CHECK(M::IsReusable(piece));
}

// --- Item 5: the menus (D248) ---

LW_TEST(Fase12C_Menus_TentLosesSleepBedHasIt)
{
    const auto tent = M::CampMenuChoices(M::CampMenu::Tent);
    LW_CHECK_EQ(tent.size(), std::size_t{ 2 });
    for (const auto choice : tent) {
        LW_CHECK(choice != M::TentChoice::Sleep);
    }
    LW_CHECK(M::CampMenuChoiceFromButton(M::CampMenu::Tent, 0) == M::TentChoice::Strike);
    LW_CHECK(M::CampMenuChoiceFromButton(M::CampMenu::Tent, 1) == M::TentChoice::Leave);
    LW_CHECK(M::CampMenuChoiceFromButton(M::CampMenu::Tent, 2) == M::TentChoice::Leave);

    const auto bed = M::CampMenuChoices(M::CampMenu::Bed);
    LW_CHECK_EQ(bed.size(), std::size_t{ 3 });
    LW_CHECK(bed[0] == M::TentChoice::Sleep && bed[1] == M::TentChoice::Strike && bed[2] == M::TentChoice::Leave);

    LW_CHECK_EQ(std::string(M::ChoiceLabel(M::TentChoice::Sleep)), std::string("Sleep"));
    LW_CHECK_EQ(std::string(M::ChoiceLabel(M::TentChoice::Strike)), std::string("Pack up"));
    LW_CHECK_EQ(std::string(M::ChoiceLabel(M::TentChoice::Leave)), std::string("Leave"));
    LW_CHECK_EQ(std::string(M::ToString(M::CampMenu::Bed)), std::string("bed"));
}

// --- The names (log) of the new grade and material ---

LW_TEST(Fase12C_Names)
{
    LW_CHECK_EQ(std::string(M::ToString(M::ShelterGrade::Improvisada)), std::string("Improvisada"));
    LW_CHECK_EQ(std::string(M::ToString(M::ShelterMaterial::Simples)), std::string("Simples"));
}
