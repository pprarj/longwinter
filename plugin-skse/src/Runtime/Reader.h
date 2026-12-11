#pragma once

// Reader.h
// Longwinter - Runtime (Fase 2)
//
// O LEITOR: a unica camada que fala com a engine. Le o que o ator veste,
// onde esta, o tempo, o que ha de quente por perto e o que ele esta fazendo,
// e devolve tudo como Mapper::Harvest - struct simples, sem ponteiro do
// jogo. Nenhuma decisao de numero mora aqui: isso e do mapeador, que roda no
// banco.
//
// Recebe Actor, e nao PlayerCharacter: tudo o que se chama no ator e membro
// de Actor ou de TESObjectREFR, e o jogador passa pelo mesmo caminho. O ceu
// e o relogio sao do mundo, e para um NPC perto do jogador sao os mesmos.

#include "Mapper/Assemble.h"
#include "Mapper/CellClimate.h"
#include "Mapper/ExternalFire.h"
#include "Mapper/ExternalTent.h"
#include "Mapper/MapperParams.h"
#include "Runtime/RegionWeatherCache.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Longwinter::Runtime
{
    class Reader
    {
    public:
        static Reader& Get();

        // kDataLoaded: resolve a semente de calor (FormID local + master ->
        // FormID em jogo). Objeto de master ausente fica de fora, com log.
        void ResolveHeatSeed();
        // Fase 8: resolve os perks do CSF (Longwinter_CSF.esp).
        void ResolvePerks();
        Mapper::Harvest Harvest(RE::Actor* actor, const Mapper::MapperParams& params);

        // The harvest of an actor other than the player: the same reading,
        // except the clothing, which is read in ONE pass over an inventory
        // that the read never initialises (the player's asks the engine once
        // per slot, rebuilding the whole inventory each time - fine for one
        // actor, not for every actor near the player).
        Mapper::Harvest HarvestNpc(RE::Actor* actor, const Mapper::MapperParams& params);

        // The editor IDs of the actor's race keywords - where a person is
        // told apart from a creature.
        std::vector<std::string> RaceKeywordIds(RE::Actor* actor);

        // T010: lista tudo no raio de busca, com base object, arquivo e tipo,
        // e diz o que casou com a semente.
        void LogNearby(RE::Actor* actor, const Mapper::MapperParams& params);

        // D215: where the heat sources of a cell stand (the seed's bases and
        // the camp fire), enabled ones only - for the rescue that carries the
        // player away from the fire.
        std::vector<RE::NiPoint3> HeatPositionsInCell(RE::TESObjectCELL* cell) const;

        // D194: kDataLoaded - the statics whose model sits under
        // Landscape\Ice\ (floes, icebergs, frozen marsh), read from the
        // load order, so a mod's ice counts the same.
        void ResolveIceBases();
        void ResolveNaturalHeat();
        void ResolveExternalColdTents();

        void ClearCaches()
        {
            _region_share_cache.clear();
            _ice_cache.clear();
            _last_external_tent = 0;
        }

        // Game thread. Includes equipped accessories that the thermal selection drops.
        std::vector<Mapper::ClothingPiece> ReadWornClothing(RE::Actor* actor, bool no_init, bool for_editor = false);
        Mapper::ClothingPiece ReadClothingPiece(const RE::TESObjectARMO* armor, bool use_personal);
        static bool ClothingAvailable(const Mapper::ClothingKey& key);

    private:
        Reader() = default;

        using Share = Mapper::RegionShare;

        void ReadCell(RE::Actor* actor, Mapper::CellSnapshot& out);
        // D194: the ice placed near the actor, cached per 1024-unit square.
        void CountFloatingIce(RE::Actor* actor, const Mapper::MapperParams& params, Mapper::CellSnapshot& out);
        Share RegionSnowShare(RE::TESObjectCELL* cell);
        void ReadClothing(RE::Actor* actor, std::vector<Mapper::ClothingPiece>& out, bool no_init);
        // One body for both harvests. The clothing reader is chosen at
        // compile time, so the player's instance has no indirection in it.
        template <bool kNoInventoryInit>
        Mapper::Harvest HarvestWith(RE::Actor* actor, const Mapper::MapperParams& params);
        void ReadHeat(RE::Actor* actor, const Mapper::MapperParams& params, std::vector<Mapper::NearbyHeat>& out,
            std::vector<Mapper::NearbyHeat>& external_fires,
            std::vector<Mapper::NearbyShelter>& shelters, std::vector<Mapper::PlacedPiece>& camp_pieces,
            std::vector<Mapper::ConjuredPiece>& conjured, float& campfire_distance,
            std::optional<Mapper::GreaterCanvasHeat>& greater_canvas, bool& lesser_canvas,
            std::optional<Mapper::LavaSource>& lava);
        Mapper::NaturalHeatCatalog _natural_heat;
        Mapper::Shelter ReadExternalColdTent(RE::Actor* actor, bool exterior);

        struct ExternalTentBase
        {
            Mapper::ExternalTent tent;
            std::string_view plugin;
        };
        std::unordered_map<RE::FormID, ExternalTentBase> _external_cold_tents;
        RE::FormID _last_external_tent = 0;

        struct ExternalFireType
        {
            Mapper::ExternalCamp camp;
            Mapper::HeatTier tier;
        };
        std::unordered_map<RE::FormID, ExternalFireType> _external_fires;

        struct HeatType
        {
            Mapper::HeatTier tier;
            bool warms_hands;
        };
        std::unordered_map<RE::FormID, HeatType> _seed;
        std::unordered_map<RE::FormID, RegionWeatherCacheEntry> _region_share_cache; // by exterior cell
        std::array<RE::TESRegion*, 2> _volcanic_regions{};
        RE::TESWaterForm* _volcanic_water = nullptr;
        std::array<RE::TESObjectCELL*, 3> _hot_mines{};
        std::unordered_set<RE::FormID> _ice_bases;                 // D194
        std::unordered_map<std::uint64_t, int> _ice_cache;         // D194: square -> pieces
        // Fase 8: perks do CSF
        RE::BGSPerk* _perk_survival_tenacity = nullptr;
        RE::BGSPerk* _perk_survival_sealing = nullptr;
        RE::BGSPerk* _perk_survival_warm_sip = nullptr;
        RE::BGSPerk* _perk_camping_hearth = nullptr;
        RE::BGSPerk* _perk_camping_rest = nullptr;
        RE::BGSPerk* _perk_camping_conjure = nullptr;
        RE::BGSPerk* _perk_rainwise = nullptr;
        RE::BGSPerk* _perk_trail_cook = nullptr;
        RE::BGSPerk* _perk_dry_gear = nullptr;
        RE::BGSPerk* _perk_seasoned_rest = nullptr;
    };
}
