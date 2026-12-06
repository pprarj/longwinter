#pragma once

// Camp.h
// Longwinter - Mapper (Fase 3a)
//
// O acampamento, puro: o que ha no fardo e quanto ele pesa, qual abrigo o
// acampamento montado oferece, o que sobra no chao ao levantar, e quem do
// grupo doa material ao montar. Vive no Mapper, e nao num alvo proprio,
// porque o abrigo e termo do LUGAR - um passo a mais sobre o CellClimate que
// o Mapper ja deriva (decisao D028). Nenhum header de engine.
//
// O abrigo tem dois eixos (D030, D031): o GRAU, que e um piso no ambiente,
// e o MATERIAL, que troca chuva por calor. Ele age em tres termos:
//   lugar_abrigado = max(lugar, (piso_do_grau + desloca_do_material) / severidade)
//   vento_abrigado = vento * (1 - veda_vento do material) (D245)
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
#include <optional>
#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    // Ordenado do pior para o melhor: o maior e o melhor abrigo.
    enum class ShelterGrade
    {
        None,
        Improvisada, // Fase 12 C (D244): the single-use tent
        Basica,
        Avancada,
        Especial
    };

    enum class ShelterMaterial
    {
        Encerada,
        Forrada,
        Simples // Fase 12 C (D245): the single-use tent's plain canvas
    };

    // Um abrigo: grau e material. Grau None e "nenhum abrigo", e o material
    // entao nao significa nada.
    // Fase 12 E (D278): which art a tent of ours is - the vanilla Nordic
    // tents of the catalog (Atual) or the Longwinter ones (Proprio).
    enum class TentModel
    {
        Atual = 0,
        Proprio = 1,
        // Fase 12 F2 (D354): the ethereal art of the conjured shelters. Never
        // read from the .ini (TentModelOf); only the conjured bases carry it.
        Conjurado = 2
    };

    struct Shelter
    {
        ShelterGrade grade = ShelterGrade::None;
        ShelterMaterial material = ShelterMaterial::Encerada;
        TentModel model = TentModel::Atual; // D278: the art, for its size
        bool original_size = false; // Existing references pitched at scale 1.
    };

    const char* ToString(TentModel model);
    TentModel TentModelOf(int value); // 1 = Proprio; anything else Atual

    // D278: the size of an own tent, measured on its mesh (meters): the
    // collision's reach, the canvas ahead of the center, the canvas to the
    // side. None for a grade/material without an own tent.
    constexpr float kMediumTentScale = 2.95f / 4.14f;
    constexpr float kLargeTentScale = 4.24f / 6.22f;
    float OwnShellScale(ShelterGrade grade);
    struct TentGeometry
    {
        float raio_metros = 0.0f;
        float frente_metros = 0.0f;
        float lado_metros = 0.0f;
    };
    std::optional<TentGeometry> OwnTentGeometryOf(ShelterGrade grade, ShelterMaterial material, bool original_size = false);
    // Fase 12 F2 (D354): the measured size of a conjured shelter - Avancada
    // the lesser (lw_ethereal_shelter_small), Especial the greater (the
    // large Spectral shell at kConjuredShellScaleMaior); none otherwise.
    std::optional<TentGeometry> ConjuredGeometryOf(ShelterGrade grade);
    constexpr float kConjuredShellScaleMaior = 1.5f;
    // D354: the scale of the conjured shell (the greater 1.5, the lesser 1).
    float ConjuredShellScale(ShelterGrade grade);

    // Fase 12 F (D349): where the middle of an own tent's collision is, from
    // the mesh origin along the mesh's +Y, in units: the large meshes have the
    // origin at the entrance. 0 for every other tent (and the Nordic ones).
    float OwnTentArtCenterUnits(const Shelter& shelter);

    struct GroundPoint
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    // D349: the camp point (the middle the radius is measured from) of a tent
    // whose reference stands at (ref_x, ref_y) with angle ref_angle_z, and the
    // way back. The same point for every tent whose art center is 0.
    GroundPoint TentCenterFromRef(float ref_x, float ref_y, float ref_angle_z, const Shelter& shelter, float ref_angle_x = 0.0f);
    GroundPoint TentRefFromCenter(float center_x, float center_y, float ref_angle_z, const Shelter& shelter);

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

    // Inside a shelter the non-fire heat received - hot food and drink,
    // magic, race (NonFireHeat; D212: the fire is never scaled, anywhere) -
    // does NOT scale with the level; the place still does. The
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

    // The spell field takes precedence inside its boundary. Physical
    // shelters use the highest grade, then the nearest.
    Shelter ResolveShelter(const std::vector<NearbyShelter>& nearby, const MapperParams& params);

    bool WithinConjuredHeight(ShelterGrade grade, float relative_z);
    float LinedCanvasCoverage(ShelterGrade grade, float across, float along, float height);
    float LinedFireDistance(float distance_units, float covered_fraction);
    bool UnderLesserCanvas(float dx, float dy, float dz, float yaw = 0.0f, float scale = 1.0f);
    float GreaterCanvasCoverage(float across, float along, float height);
    float GreaterFireDistance(float distance_units, float covered_fraction);

    // Seed silently on load and when a field appears, fades or is dismissed.
    // Confirm a changed side on the next sample to suppress edge jitter.
    struct ConjuredCrossing
    {
        const char* Update(std::uint32_t field, bool inside);
        std::uint32_t field_id = 0;
        bool announced_inside = false;
        bool pending = false;
    };

    // The shelter's radius in meters: the grade's [Abrigo] radius, or the
    // measured one of the own tent (D278).
    float ShelterRadiusMeters(const Shelter& shelter, const MapperParams& params);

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
        bool permanent = false;                    // Station; Tent desde a 12 C (D246)
        float weight = 0.0f;                       // do record
        float comfort = 0.0f;                      // Fase 3b: soma, nao melhor
    };

    // Fogueira nunca; estacao e tenda conforme a versao (a tenda de uso unico
    // e da Fase 12 C, D246). A regra da fogueira e do TIPO, e nao do campo:
    // uma fogueira marcada permanente continua descartavel (Q15).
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

    // D213 (was D207): what a menu opening does to the blueprint. The
    // system menu (Esc) CANCELS it: the mode ends and the menu is closed at
    // once, so Esc reads as "cancel" and leaves the player in the world. A
    // save made from the system menu then takes a second Esc, with no ghost
    // to carry. Any other menu that pauses or takes the cursor ends it, as
    // before. Suspend stays for the quick save, which opens no menu.
    enum class BlueprintMenuReaction
    {
        Keep,
        Suspend,
        End,
        Cancel
    };

    BlueprintMenuReaction ReactToMenu(const std::string& menu_name, bool pauses_game, bool uses_cursor);
}
