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
// O abrigo tem dois eixos (D030, D031): o GRAU, que e um piso no ambiente,
// e o MATERIAL, que troca chuva por calor. Ele age em tres termos:
//   lugar_abrigado = max(lugar, (piso_do_grau + desloca_do_material) / severidade)
//   vento_abrigado = 0
//   umidade: a neve nao entra; a chuva entra na proporcao que o material nao
//   barra; e o abrigo seca por si, somado ao que a roupa ja seca (Body.cpp).
// O piso e dividido pela severidade porque o nucleo multiplica o ambiente
// por ela: entregue cru, o -80 viraria -112 no Realista, e a garantia
// quebraria no nivel onde mais importa. Dividido, o alvo de um pelado seco
// e o piso nos tres niveis. O `max` faz o abrigo nunca piorar nada - e
// tambem faz dele um dispositivo so de FRIO: no calor ele nao refresca.

#include "Engine/Thermal/ThermalTypes.h"
#include "Mapper/MapperParams.h"
#include "Mapper/MapperTypes.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    // Ordenado do pior para o melhor: o maior e o melhor abrigo.
    enum class ShelterGrade
    {
        None,
        Basica,
        Avancada,
        Especial
    };

    enum class ShelterMaterial
    {
        Encerada,
        Forrada
    };

    // Um abrigo: grau e material. Grau None e "nenhum abrigo", e o material
    // entao nao significa nada.
    struct Shelter
    {
        ShelterGrade grade = ShelterGrade::None;
        ShelterMaterial material = ShelterMaterial::Encerada;
    };

    const char* ToString(ShelterGrade grade);
    const char* ToString(ShelterMaterial material);

    // Os numeros do grau; None devolve zeros.
    ShelterGradeValues GradeValuesOf(ShelterGrade grade, const MapperParams& params);
    ShelterMaterialValues MaterialValuesOf(ShelterMaterial material, const MapperParams& params);

    // O piso efetivo, na escala do ALVO: o do grau mais o deslocamento do
    // material. Zero para None - so tem sentido com grau.
    float ShelterFloor(const Shelter& shelter, const MapperParams& params);

    // O sol que a tenda retem naquele nivel, na escala do lugar (D046): o
    // do nivel vezes o `retem_sol` do material. Lixo conta como zero.
    float ShelterSunOf(const Shelter& shelter, Engine::Thermal::Difficulty level,
        const MapperParams& params);

    // Aplica o abrigo sobre o lugar, no nivel dado - dele saem a severidade
    // que divide o piso E o sol que o sobe, e por isso os dois nunca
    // discordam (D046). None e identidade; piso nao finito conta como sem
    // piso.
    CellClimate ApplyShelter(const CellClimate& place, const Shelter& shelter, Engine::Thermal::Difficulty level,
        const MapperParams& params);

    // Inside a shelter the heat received - fire, hot food and drink, magic,
    // race - does NOT scale with the level; the place still does. The
    // difficulty keeps weighing on what the player brought and on the world
    // outside, and the three levels give the same number from what the camp
    // itself provides. The core multiplies the whole environment by the
    // severity, so this returns what to ADD to the heat received for it to
    // reach the target unscaled: heat * (1 / severity - 1). Zero outside a
    // shelter and for non-finite input.
    float ShelterHeatOffset(float heat_received, const CellClimate& place, Engine::Thermal::Difficulty level);

    // O que o abrigo faz com a umidade: quanto da chuva e da neve ele barra
    // [0,1], e quanto seca por si, por segundo. None e tudo zero.
    struct ShelterWetness
    {
        float rain_block = 0.0f;
        float snow_block = 0.0f;
        float dry = 0.0f;
    };

    ShelterWetness ShelterWetnessOf(const Shelter& shelter, const MapperParams& params);

    // Uma referencia de abrigo perto do ator, como o leitor a encontrou.
    struct NearbyShelter
    {
        Shelter shelter;
        float distance_units = 0.0f; // unidades do jogo
    };

    // Em qual abrigo o ator esta: o MELHOR grau entre os que o tem dentro
    // do proprio raio; no empate de grau, o mais perto. Abrigos nao somam -
    // duas basicas nao sao uma especial.
    Shelter ResolveShelter(const std::vector<NearbyShelter>& nearby, const MapperParams& params);

    // Uma peca montada perto, como o leitor a achou pelo base form. Mora
    // aqui, e nao no CampPlan.h, desde a Fase 3b: a Harvest a carrega para o
    // descanso, e o Assemble.h nao pode incluir o CampPlan.h, que o inclui.
    struct PlacedPiece
    {
        std::uint32_t placed_local = 0;
        float distance_units = 0.0f;
    };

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
        Shelter shelter;                           // so Tent
        bool permanent = false;                    // so Station decide
        float weight = 0.0f;                       // do record
        float comfort = 0.0f;                      // Fase 3b: soma, nao melhor
    };

    // Tenda sempre; fogueira nunca; estacao conforme a versao. A regra e do
    // TIPO, e nao do campo: uma fogueira marcada permanente continua
    // descartavel (Q15 - "nao faz sentido ter uma fogueira permanente").
    bool IsReusable(const CampPiece& piece);

    // O abrigo que a peca da; so tenda da abrigo.
    Shelter ShelterOf(const CampPiece& piece);

    // O fardo e UM item cujo peso e a soma do que esta nele. Peso negativo
    // ou NaN conta 0.
    float BundleWeight(const std::vector<CampPiece>& bundle);

    // O abrigo do acampamento montado: o melhor grau, nao a soma; no empate
    // de grau, o primeiro montado.
    Shelter BestShelter(const std::vector<CampPiece>& mounted);

    // Fase 3b: o conforto do acampamento montado e a SOMA de todas as
    // pecas - o contrario do abrigo, que e o melhor. O abrigo responde "o
    // lugar esta ruim?"; o conforto, "voce se estabeleceu?". Conforto
    // negativo ou NaN conta 0.
    float ComfortSum(const std::vector<CampPiece>& mounted);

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
