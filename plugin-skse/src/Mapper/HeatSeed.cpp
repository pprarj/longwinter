#include "Mapper/HeatSeed.h"

#include <array>
#include <cmath>

namespace Longwinter::Mapper
{
    namespace
    {
        // Origem: Campfire.esm (Campfire - Complete Camping System), lido
        // pelo houseCARL em 2026-09-24 com source="Campfire.esm", mod
        // desligado no perfil. FormLists:
        //   _Camp_HeatSources_Fire_Large  028F04  27 itens -> 26 do Skyrim.esm
        //   _Camp_HeatSources_Fire_Medium 028F03  23 itens -> 20
        //   _Camp_HeatSources_Fire_Small  028F02   5 itens ->  4
        //   _Camp_HeatSources_All         028F06  67 itens: os 50 de fogo acima,
        //       5 do Campfire.esm, 2 do Update.esm sem definicao ativa, e 10
        //       que nao estao em nenhuma lista de fogo -> faixa Other
        //   _Camp_HeatSources_Other       028F05   0 itens
        // Fora: 5 objetos do proprio Campfire.esm (025BBA-025BBD, 02D04D) e
        // CC0E09/CC0E0A:Update.esm (nenhum plugin ativo os define).
        constexpr std::string_view kSkyrim = "Skyrim.esm";

        constexpr std::array kSeed{
            // --- Large (26 from the Campfire list + the smelter, D167) ---
            HeatSeedEntry{ 0x051577, kSkyrim, HeatTier::Large, "GiantCampfire01Burning", true },
            HeatSeedEntry{ 0x0F597F, kSkyrim, HeatTier::Large, "GiantCampfire01BurningDirt01", true },
            HeatSeedEntry{ 0x0F6304, kSkyrim, HeatTier::Large, "GiantCampfire01BurningDirt02Blank", true },
            HeatSeedEntry{ 0x10ACC0, kSkyrim, HeatTier::Large, "GiantCampfire01BurningNoLand", true },
            HeatSeedEntry{ 0x04C5CE, kSkyrim, HeatTier::Large, "GiantCampfire01BurningSnow01", true },
            HeatSeedEntry{ 0x04C5CF, kSkyrim, HeatTier::Large, "GiantCampfire01BurningSnow01B", true },
            HeatSeedEntry{ 0x0FFF43, kSkyrim, HeatTier::Large, "MGMagicFirePillar01" },
            HeatSeedEntry{ 0x0622F0, kSkyrim, HeatTier::Large, "SlighthouseActivator" },
            HeatSeedEntry{ 0x0CAE0B, kSkyrim, HeatTier::Large, "CraftingBlackSmithForge", true },
            HeatSeedEntry{ 0x0BBCF1, kSkyrim, HeatTier::Large, "CraftingBlackSmithForgeSkyforge", true },
            HeatSeedEntry{ 0x0BF9E1, kSkyrim, HeatTier::Large, "CraftingBlackSmithForgeWR", true },
            HeatSeedEntry{ 0x035F47, kSkyrim, HeatTier::Large, "Campfire01LandBurning", true },
            HeatSeedEntry{ 0x0A9230, kSkyrim, HeatTier::Large, "Campfire01LandBurning_Heavy_SN", true },
            HeatSeedEntry{ 0x090CA4, kSkyrim, HeatTier::Large, "Campfire01LandBurning_ReachDirt01", true },
            HeatSeedEntry{ 0x10D820, kSkyrim, HeatTier::Large, "Campfire01LandBurningCaveBaseGround02", true },
            HeatSeedEntry{ 0x0C2BF1, kSkyrim, HeatTier::Large, "Campfire01LandBurningCoastalBeach01", true },
            HeatSeedEntry{ 0x0DB682, kSkyrim, HeatTier::Large, "Campfire01LandBurningDirt01", true },
            HeatSeedEntry{ 0x0C6918, kSkyrim, HeatTier::Large, "Campfire01LandBurningFallForestDirt01", true },
            HeatSeedEntry{ 0x0FB9B0, kSkyrim, HeatTier::Large, "Campfire01LandBurningFieldGrass01", true },
            HeatSeedEntry{ 0x0CBB23, kSkyrim, HeatTier::Large, "Campfire01LandBurningFrozenMarshDirtSlope01", true },
            HeatSeedEntry{ 0x0B6C08, kSkyrim, HeatTier::Large, "Campfire01LandBurningPineForest01", true },
            HeatSeedEntry{ 0x0951D8, kSkyrim, HeatTier::Large, "Campfire01LandBurningReachDirt01", true },
            HeatSeedEntry{ 0x0E7C9A, kSkyrim, HeatTier::Large, "Campfire01LandBurningRiverBedEdge01", true },
            HeatSeedEntry{ 0x0CBB2F, kSkyrim, HeatTier::Large, "Campfire01LandBurningRocks01", true },
            HeatSeedEntry{ 0x101A51, kSkyrim, HeatTier::Large, "Campfire01LandBurningTundra01", true },
            HeatSeedEntry{ 0x035F49, kSkyrim, HeatTier::Large, "Campfire01Burning", true },
            // D167: the smelter heats like the forge (2026-11-04 round); the
            // Campfire list has it Medium.
            HeatSeedEntry{ 0x09C6CE, kSkyrim, HeatTier::Large, "CraftingSmelterMarker1", true },
            // --- Medium (19) ---
            HeatSeedEntry{ 0x0AF8BA, kSkyrim, HeatTier::Medium, "LightCampFire01", true },
            HeatSeedEntry{ 0x0B345A, kSkyrim, HeatTier::Medium, "DBFireLight01" },
            HeatSeedEntry{ 0x0B345B, kSkyrim, HeatTier::Medium, "DBFireLight01NS" },
            HeatSeedEntry{ 0x0F2AC3, kSkyrim, HeatTier::Medium, "BFXBurningBeamAnim" },
            HeatSeedEntry{ 0x0D61B6, kSkyrim, HeatTier::Medium, "BFXFireVol01" },
            HeatSeedEntry{ 0x0D61BE, kSkyrim, HeatTier::Medium, "BFXFireVolCorner" },
            HeatSeedEntry{ 0x0EF77F, kSkyrim, HeatTier::Medium, "BFXFireVolCornerRound" },
            HeatSeedEntry{ 0x0F2AC6, kSkyrim, HeatTier::Medium, "BFXFireVolCornerRoundNoFloor" },
            HeatSeedEntry{ 0x013B40, kSkyrim, HeatTier::Medium, "FXFire01", true },
            HeatSeedEntry{ 0x013B42, kSkyrim, HeatTier::Medium, "FXFire02", true },
            HeatSeedEntry{ 0x0877F3, kSkyrim, HeatTier::Medium, "FXFirePillar01" },
            HeatSeedEntry{ 0x1094AB, kSkyrim, HeatTier::Medium, "FXFireSovngarde" },
            HeatSeedEntry{ 0x108D70, kSkyrim, HeatTier::Medium, "MGMagicFirePillarSmall" },
            HeatSeedEntry{ 0x035F4A, kSkyrim, HeatTier::Medium, "FireplaceWood01Burning", true },
            HeatSeedEntry{ 0x0CD823, kSkyrim, HeatTier::Medium, "FXfireWithEmbers01_lite", true },
            HeatSeedEntry{ 0x033DA4, kSkyrim, HeatTier::Medium, "FXfireWithEmbersHeavy", true },
            HeatSeedEntry{ 0x106112, kSkyrim, HeatTier::Medium, "FXfireWithEmbersHeavySCALED", true },
            HeatSeedEntry{ 0x1092E2, kSkyrim, HeatTier::Medium, "FXfireWithEmbersHeavyToggle", true },
            HeatSeedEntry{ 0x04318B, kSkyrim, HeatTier::Medium, "FXfireWithEmbersLogs01", true },
            // --- Small (4) ---
            HeatSeedEntry{ 0x0CD824, kSkyrim, HeatTier::Small, "FXfireWithEmbers01_Cheap" },
            HeatSeedEntry{ 0x0AA71C, kSkyrim, HeatTier::Small, "FXfireWithEmbers02Toggle" },
            HeatSeedEntry{ 0x033DA9, kSkyrim, HeatTier::Small, "FXfireWithEmbersLight" },
            HeatSeedEntry{ 0x03BD2E, kSkyrim, HeatTier::Small, "FXfireWithEmbersOut" },
            // --- Other (10): so em _All ---
            HeatSeedEntry{ 0x0E4E22, kSkyrim, HeatTier::Other, "FXDweSteam01" },
            HeatSeedEntry{ 0x0E4E23, kSkyrim, HeatTier::Other, "FXDweSteam01Erratic" },
            HeatSeedEntry{ 0x0E4E24, kSkyrim, HeatTier::Other, "FXDweSteam01Short" },
            HeatSeedEntry{ 0x030B39, kSkyrim, HeatTier::Other, "FXSteamBillow" },
            HeatSeedEntry{ 0x016D4B, kSkyrim, HeatTier::Other, "FXSteamCrack" },
            HeatSeedEntry{ 0x03103F, kSkyrim, HeatTier::Other, "FXSteamJet" },
            HeatSeedEntry{ 0x03103C, kSkyrim, HeatTier::Other, "FXSteamJetFast" },
            HeatSeedEntry{ 0x05B7F5, kSkyrim, HeatTier::Other, "FXAncientTimeWound" },
            HeatSeedEntry{ 0x0430A4, kSkyrim, HeatTier::Other, "MQ206TimeWound" },
            HeatSeedEntry{ 0x1096D6, kSkyrim, HeatTier::Other, "WinterholdLightSpellStatic" },
        };
    }

    std::span<const HeatSeedEntry> HeatSeed()
    {
        return kSeed;
    }

    std::optional<HandWarmingFire> FindHandWarmingFire(std::span<const NearbyHeat> nearby, std::uint32_t current)
    {
        std::optional<HandWarmingFire> nearest;
        for (const auto& heat : nearby) {
            const auto& fire = heat.hand_warming_fire;
            if (!fire || !fire->ref || !std::isfinite(fire->real_distance_units)
                || fire->real_distance_units < 0.0f) {
                continue;
            }
            if (current) {
                if (fire->ref == current) {
                    return fire;
                }
                continue;
            }
            if (!nearest || fire->real_distance_units < nearest->real_distance_units
                || (fire->real_distance_units == nearest->real_distance_units && fire->ref < nearest->ref)) {
                nearest = fire;
            }
        }
        return nearest;
    }

    bool HandWarmingInReach(const std::optional<HandWarmingFire>& fire)
    {
        return fire && fire->real_distance_units <= 3.0f * kUnitsPerMeter;
    }

    const char* ToString(HeatTier tier)
    {
        switch (tier) {
        case HeatTier::Large:
            return "large";
        case HeatTier::Medium:
            return "medium";
        case HeatTier::Small:
            return "small";
        case HeatTier::Other:
            return "other";
        }
        return "?";
    }

    float HeatTierOutput(HeatTier tier, const MapperParams& params)
    {
        switch (tier) {
        case HeatTier::Large:
            return params.calor_grande;
        case HeatTier::Medium:
            return params.calor_medio;
        case HeatTier::Small:
            return params.calor_pequeno;
        case HeatTier::Other:
            return params.calor_outro;
        }
        return 0.0f;
    }

    namespace
    {
        float RainCoolingProtection(HeatTier tier)
        {
            switch (tier) {
            case HeatTier::Large: return 1.0f;
            case HeatTier::Medium: return 0.5f;
            case HeatTier::Small: return 0.25f;
            case HeatTier::Other: return 0.0f;
            }
            return 0.0f;
        }
    }

    Engine::Thermal::ThermalHeatSources BuildHeatSources(const std::vector<NearbyHeat>& nearby,
        const MapperParams& params, bool own_lit_only)
    {
        Engine::Thermal::ThermalHeatSources out;
        out.reserve(nearby.size());
        for (const auto& source : nearby) {
            if ((own_lit_only && !source.own_lit_fire) || !std::isfinite(source.distance_units)) {
                continue;
            }
            const float meters = std::max(0.0f, source.distance_units) / kUnitsPerMeter;
            if (meters > params.raio_busca_metros) {
                continue;
            }
            out.push_back({ HeatTierOutput(source.tier, params), meters,
                RainCoolingProtection(source.tier), source.tier == HeatTier::Large });
        }
        return out;
    }
}
