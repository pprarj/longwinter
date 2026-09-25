#pragma once

// Reader.h
// Longwinter - Runtime (Fase 2)
//
// O LEITOR: a unica camada que fala com a engine. Le o que o jogador veste,
// onde esta, o tempo, o que ha de quente por perto e o que ele esta fazendo,
// e devolve tudo como Mapper::Harvest - struct simples, sem ponteiro do
// jogo. Nenhuma decisao de numero mora aqui: isso e do mapeador, que roda no
// banco.

#include "Mapper/Assemble.h"
#include "Mapper/CellClimate.h"
#include "Mapper/MapperParams.h"

#include <cstdint>
#include <unordered_map>

namespace Longwinter::Runtime
{
    class Reader
    {
    public:
        static Reader& Get();

        // kDataLoaded: resolve a semente de calor (FormID local + master ->
        // FormID em jogo). Objeto de master ausente fica de fora, com log.
        void ResolveHeatSeed();

        Mapper::Harvest Harvest(RE::PlayerCharacter* player, const Mapper::MapperParams& params);

        // T010: lista tudo no raio de busca, com base object, arquivo e tipo,
        // e diz o que casou com a semente.
        void LogNearby(RE::PlayerCharacter* player, const Mapper::MapperParams& params);

        void ClearCaches() { _region_share_cache.clear(); }

    private:
        Reader() = default;

        using Share = Mapper::RegionShare;

        void ReadCell(RE::PlayerCharacter* player, Mapper::CellSnapshot& out);
        Share RegionSnowShare(RE::TESObjectCELL* cell);
        void ReadClothing(RE::PlayerCharacter* player, std::vector<Mapper::ClothingPiece>& out);
        void ReadHeat(RE::PlayerCharacter* player, const Mapper::MapperParams& params, std::vector<Mapper::NearbyHeat>& out,
            std::vector<Mapper::NearbyShelter>& shelters, std::vector<Mapper::PlacedPiece>& camp_pieces,
            float& campfire_distance);

        std::unordered_map<RE::FormID, Mapper::HeatTier> _seed;
        std::unordered_map<RE::FormID, Share> _region_share_cache; // por celula exterior
    };
}
