#pragma once

// Camp.h
// Longwinter - Mapper (Fase 3a)
//
// O acampamento, puro: o que ha no fardo e quanto ele pesa, qual abrigo o
// acampamento montado oferece, o que sobra no chao ao levantar, e quem do
// grupo doa material ao montar. Vive no Mapper, e nao num alvo proprio,
// porque o abrigo e termo do LUGAR - um passo a mais sobre o CellClimate que
// o Mapper ja deriva (Docs\DECISIONS.md D028). Nenhum header de engine.
//
// O abrigo age em dois termos, e so neles:
//   lugar_abrigado = ambient + (0 - ambient) * fracao
//   vento_abrigado = wind_raw * (1 - corte_vento)
// A primeira e uma contracao em direcao ao conforto: no frio sobe, no calor
// desce, e um abrigo nunca piora o lugar. A segunda e o mesmo termo da
// vedacao da roupa, e as duas compoem - o vento que a tenda deixou passar e
// o que a roupa corta de novo.

#include "Mapper/MapperParams.h"
#include "Mapper/MapperTypes.h"

#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    // Ordenado do pior para o melhor: o maior e o melhor abrigo.
    enum class ShelterGrade
    {
        None,
        Lona,
        Viagem,
        Inverno
    };

    const char* ToString(ShelterGrade grade);

    // Os numeros do grau; None devolve zeros (identidade).
    ShelterValues ShelterValuesOf(ShelterGrade grade, const MapperParams& params);

    // Aplica o abrigo sobre o lugar. Fracao saneada para [0, 0.95] - tenda
    // nao e casa, e nunca leva o lugar a 0 -, corte para [0, 1]; NaN vira 0.
    CellClimate ApplyShelter(const CellClimate& place, const ShelterValues& shelter);

    // Uma referencia de abrigo perto do ator, como o leitor a encontrou.
    struct NearbyShelter
    {
        ShelterGrade grade = ShelterGrade::None;
        float distance_units = 0.0f; // unidades do jogo
    };

    // Em qual abrigo o ator esta: o MELHOR grau entre os que o tem dentro
    // do proprio raio. Abrigos nao somam - duas lonas nao sao uma tenda.
    ShelterGrade ResolveShelter(const std::vector<NearbyShelter>& nearby, const MapperParams& params);

    // --- O acampamento (Q15) ---

    enum class CampPieceKind
    {
        Tent,     // o unico que da abrigo; sempre volta ao fardo
        Campfire, // sempre descartavel: construida, nao se recupera
        Station   // estacao de campo: descartavel ou permanente
    };

    struct CampPiece
    {
        std::string id; // EditorID do item - log e teste
        CampPieceKind kind = CampPieceKind::Station;
        ShelterGrade shelter = ShelterGrade::None; // so Tent
        bool permanent = false;                    // so Station decide
        float weight = 0.0f;                       // do record
    };

    // Tenda sempre; fogueira nunca; estacao conforme a versao. A regra e do
    // TIPO, e nao do campo: uma fogueira marcada permanente continua
    // descartavel (Q15 - "nao faz sentido ter uma fogueira permanente").
    bool IsReusable(const CampPiece& piece);

    // O abrigo que a peca da; so tenda da abrigo.
    ShelterGrade ShelterOf(const CampPiece& piece);

    // O fardo e UM item cujo peso e a soma do que esta nele. Peso negativo
    // ou NaN conta 0.
    float BundleWeight(const std::vector<CampPiece>& bundle);

    // O abrigo do acampamento montado: o melhor, nao a soma.
    ShelterGrade BestShelter(const std::vector<CampPiece>& mounted);

    // Levantar o acampamento: o reutilizavel volta ao fardo, o descartavel
    // fica no chao (a fogueira e a estacao de uma vez so).
    struct StrikeResult
    {
        std::vector<CampPiece> back_to_bundle;
        std::vector<CampPiece> left_behind;
    };

    StrikeResult StrikeCamp(const std::vector<CampPiece>& mounted);

    // --- A varredura do grupo ao montar (Q14 + Q21) ---

    // grupo = jogador + seguidores RECRUTADOS, com raio. Nao bau, nao
    // montaria, nao quem ficou parado na cidade.
    struct GroupMember
    {
        bool is_player = false;
        bool recruited = false;
        float distance_units = 0.0f; // do jogador
    };

    bool CountsForGroupSweep(const GroupMember& member, const MapperParams& params);
}
