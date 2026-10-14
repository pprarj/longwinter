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
#include "Mapper/MapperParams.h"

#include <cstdint>
#include <string>
#include <unordered_map>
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

        void ClearCaches() { _region_share_cache.clear(); }

    private:
        Reader() = default;

        using Share = Mapper::RegionShare;

        void ReadCell(RE::Actor* actor, Mapper::CellSnapshot& out);
        Share RegionSnowShare(RE::TESObjectCELL* cell);
        void ReadClothing(RE::Actor* actor, std::vector<Mapper::ClothingPiece>& out);
        void ReadClothingOnce(RE::Actor* actor, std::vector<Mapper::ClothingPiece>& out);
        // One body for both harvests. The clothing reader is chosen at
        // compile time, so the player's instance has no indirection in it.
        template <bool kOnePassClothing>
        Mapper::Harvest HarvestWith(RE::Actor* actor, const Mapper::MapperParams& params);
        void ReadHeat(RE::Actor* actor, const Mapper::MapperParams& params, std::vector<Mapper::NearbyHeat>& out,
            std::vector<Mapper::NearbyShelter>& shelters, std::vector<Mapper::PlacedPiece>& camp_pieces,
            std::vector<Mapper::ConjuredPiece>& conjured, float& campfire_distance);

        std::unordered_map<RE::FormID, Mapper::HeatTier> _seed;
        std::unordered_map<RE::FormID, Share> _region_share_cache; // por celula exterior
        // Fase 8: perks do CSF
        RE::BGSPerk* _perk_survival_tenacity = nullptr;
        RE::BGSPerk* _perk_survival_sealing = nullptr;
        RE::BGSPerk* _perk_survival_warm_sip = nullptr;
        RE::BGSPerk* _perk_camping_hearth = nullptr;
        RE::BGSPerk* _perk_camping_rest = nullptr;
        RE::BGSPerk* _perk_camping_conjure = nullptr;
    };
}
