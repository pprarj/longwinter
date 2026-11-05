#pragma once

// CampPlan.h
// Longwinter - Mapper (Fase 3a, Etapa B)
//
// Montar e levantar, como PLANO puro: o runtime colhe o que o grupo carrega e
// o que ha montado perto, chama isto, e so executa o que voltou - tirar kit
// de quem, por o que, onde, e apagar o que. Toda regra de escolha mora aqui,
// e por isso a suite de banco a cobre inteira; o runtime nao decide nada.
//
// O catalogo nao e escrito a mao: CampCatalogData.inc e gerado junto com o
// Longwinter_Core.esp por Dev/Python/lw_plugin.py (repositorio privado), e e a
// unica fonte dos ids locais, do grau, do material e do peso de cada kit.
//
// O fardo sao KITS SOLTOS no inventario (D035): cada kit e um item com o
// proprio peso, e "o fardo pesa a soma" sai do inventario sem composicao
// guardada em lugar nenhum - nada no co-save.

#include "Mapper/Assemble.h"
#include "Mapper/Camp.h"
#include "Mapper/MapperParams.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Longwinter::Mapper
{
    enum class StationKind
    {
        None,
        Alchemy,
        Cooking,
        Tanning,
        Grindstone
    };

    const char* ToString(StationKind station);

    // Uma linha do catalogo: um kit (MISC) e o que ele monta (STAT ou FURN).
    // Ids LOCAIS ao Longwinter_Core.esp; o runtime os resolve pelo nome do plugin.
    struct CampCatalogEntry
    {
        const char* editor_id;
        std::uint32_t kit_local;
        std::uint32_t placed_local;
        CampPieceKind kind;
        ShelterGrade grade;       // so Tent
        ShelterMaterial material; // so Tent
        StationKind station;      // so Station
        bool permanent;           // Tent sempre true
        float weight;
        float comfort;            // Fase 3b: o que soma a duracao do descanso
    };

    std::span<const CampCatalogEntry> CampCatalog();
    const CampCatalogEntry* FindCampKit(std::uint32_t kit_local);
    const CampCatalogEntry* FindCampPlaced(std::uint32_t placed_local);

    // A peca do Camp.h que uma linha do catalogo descreve.
    CampPiece ToCampPiece(const CampCatalogEntry& entry);

    // --- Montar ---

    // Um kit no inventario de alguem do grupo. holder 0 e o jogador; os
    // seguidores vem depois, na ordem em que o leitor os achou.
    struct KitHolding
    {
        std::uint32_t kit_local = 0;
        int holder = 0;
        int count = 0;
    };

    struct FirewoodHolding
    {
        int holder = 0;
        int count = 0;
    };

    struct MountRequest
    {
        std::vector<KitHolding> kits;
        std::vector<FirewoodHolding> firewood;
        bool interior = false;
        bool camp_nearby = false; // ja ha tenda nossa no raio de levantar
        // Fase 10G etapa C (D172): the kit the player used from the inventory
        // (0 = none, the power). A carried tent kit is THE tent, ahead of the
        // grade ladder and the model; a carried station kit is the station of
        // its kind, ahead of the permanent-first rule. Not carried: ignored.
        std::uint32_t chosen_kit = 0;
    };

    enum class MountRefusal
    {
        None,
        Interior,
        AlreadyCamped,
        NothingToMount
    };

    const char* ToString(MountRefusal refusal);

    struct MountTake
    {
        const CampCatalogEntry* entry = nullptr;
        int holder = 0;
    };

    // Quanto um abrigo candidato deixa o ator LONGE do conforto, com o estado
    // de agora: menor e melhor. `with_campfire` diz se o plano poe fogueira,
    // para o candidato ser medido com o calor que vai estar la.
    using ShelterScorer = std::function<float(const Shelter& shelter, bool with_campfire)>;

    // Um material avaliado, para o log dizer POR QUE escolheu.
    struct MaterialScore
    {
        ShelterMaterial material = ShelterMaterial::Encerada;
        float score = 0.0f;
    };

    struct MountPlan
    {
        MountRefusal refusal = MountRefusal::None;
        std::optional<MountTake> tent;
        std::vector<MaterialScore> material_scores; // vazio se so havia um material no grau
        std::vector<MountTake> stations;
        bool campfire = false;
        std::vector<FirewoodHolding> firewood_takes;
        bool chosen_used = false; // the chosen kit is in the plan
    };

    // A regra, em ordem:
    //  - interior ou tenda nossa ja no raio: recusa, nada se tira de ninguem;
    //  - TENDA: o melhor GRAU que o grupo carrega (D030 e a escada); dentro
    //    dele, o material que o MODELO diz ser melhor agora (D037) - o
    //    `scorer`, que nao e uma tabela tempo->material de proposito. Empate
    //    (diferenca <= 0.01) fica com o primeiro do catalogo. Sem scorer,
    //    o primeiro do catalogo;
    //  - ESTACAO: uma de cada tipo, a permanente antes da descartavel;
    //  - de quem: o jogador antes dos seguidores, em toda escolha;
    //  - FOGUEIRA: se a lenha do grupo somar `fogueira_lenha`, tirada do
    //    jogador primeiro;
    //  - nada para montar (nem tenda, nem estacao, nem fogueira): recusa.
    MountPlan PlanMount(const MountRequest& request, const MapperParams& params, const ShelterScorer& scorer = {});

    // O scorer de verdade, puro: o encanamento inteiro (Assemble + Tick)
    // rodado com o candidato no lugar do abrigo, com a umidade andada ate
    // assentar e o corpo projetado ate o alvo. Devolve |T_corpo assentado| -
    // a distancia ate o meio da escala, onde Fresco encontra Morno. Nao muda
    // estado nenhum: `cells` e copiado.
    float ScoreShelterByModel(const Shelter& shelter,
        bool with_campfire,
        const Harvest& harvest,
        const ActorThermalState& state,
        const CellTemperatureState& cells,
        const MapperParams& mapper,
        const Engine::Thermal::ThermalParams& thermal);

    // --- Onde cada peca vai ---

    // Deslocamento em unidades do jogo a partir do jogador, e o angulo Z em
    // radianos. `heading` e o angulo Z do jogador (0 = norte, cresce para
    // leste, a convencao do Skyrim). A tenda vai CENTRADA no jogador - ele
    // monta onde esta, e ja fica dentro - item de teste T026.
    struct Placement
    {
        float dx = 0.0f;
        float dy = 0.0f;
        float angle_z = 0.0f;
    };

    Placement PlaceTent(float heading);
    Placement PlaceBed(float heading, const Shelter& tent, const MapperParams& params);
    Placement PlaceCampfire(float heading, const Shelter& tent, const MapperParams& params);
    Placement PlaceStation(float heading, int index, const Shelter& tent, const MapperParams& params);

    // The tent's footprint radius in meters (0 with no tent): the same
    // radius the shelter uses, from the vanilla art's ObjectBounds.
    float TentRadiusMeters(const Shelter& tent, const MapperParams& params);

    // --- Fase 10G: the camp anchored at a point and an angle (D154) ---

    // Where the camp goes: a world point in game units and the camp's heading
    // (radians, the Skyrim convention of PlaceTent). The anchor at the
    // player's position and heading is the mount of before 10G, offset for
    // offset - the Place* above are the anchor at the origin.
    struct SiteAnchor
    {
        float x = 0.0f;
        float y = 0.0f;
        float heading = 0.0f;
    };

    enum class LaidRole
    {
        Tent,
        Campfire,
        Station,
        Bed // Fase 10G etapa C: never in LayoutCamp - see LayoutBed
    };

    const char* ToString(LaidRole role);

    // One piece of a plan, laid out in the world: position in game units,
    // angle, and the footprint radius the site check samples.
    struct LaidPiece
    {
        LaidRole role = LaidRole::Tent;
        int index = 0; // the station's index in MountPlan::stations; 0 otherwise
        float x = 0.0f;
        float y = 0.0f;
        float angle_z = 0.0f;
        float footprint_m = 0.0f;
    };

    // The whole plan (tent, campfire, stations, in that order) at `anchor`.
    // The tent goes on the anchor; the rest offset from it as today.
    std::vector<LaidPiece> LayoutCamp(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params);

    // Fase 10G etapa C (D173): the bedroll inside a mounted tent - the
    // PlaceBed offset (behind the center, half the tent radius) at the
    // anchor. None with no tent in the plan. It is not in LayoutCamp: it
    // sits inside the tent's footprint, which the site check already read,
    // and it has no ghost.
    std::optional<LaidPiece> LayoutBed(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params);

    // The blueprint's anchor: ahead of the player along the player's heading,
    // far enough that the tent clears the player (tent radius, or the no-tent
    // distance, plus `blueprint_distancia_metros`). The camp's heading is the
    // player's plus the turn the player gave it.
    SiteAnchor BlueprintAnchor(float player_x, float player_y, float player_heading, float turn,
        const MountPlan& plan, const MapperParams& params);

    // The points the adapter reads the ground at: the center first, then four
    // points on the footprint circle at the diagonals of the piece's angle.
    struct FootprintPoint
    {
        float x = 0.0f;
        float y = 0.0f;
    };

    constexpr std::size_t kFootprintSamples = 5;
    std::array<FootprintPoint, kFootprintSamples> FootprintSamples(const LaidPiece& piece);

    // What the adapter read at one footprint point. `ground_z` in game units;
    // `obstacle_above_m` is how far above the ground a downward ray first hit
    // something (0 = it reached the ground).
    struct SiteSample
    {
        bool has_ground = false;
        float ground_z = 0.0f;
        float obstacle_above_m = 0.0f;
    };

    struct PieceSurvey
    {
        LaidRole role = LaidRole::Tent;
        float footprint_m = 0.0f;
        std::array<SiteSample, kFootprintSamples> samples{}; // FootprintSamples order
    };

    struct SiteSurvey
    {
        bool interior = false;
        bool in_combat = false;
        float distance_to_player_m = 0.0f;
        bool has_water = false;
        float water_z = 0.0f; // game units
        std::vector<PieceSurvey> pieces;
    };

    enum class SiteRefusal
    {
        None,
        Interior,
        Combat,
        TooFar,
        NoGround,
        Water,
        Obstacle,
        Slope
    };

    const char* ToString(SiteRefusal refusal);

    // The verdict, with the piece that failed (-1 = the site as a whole) and
    // the number that failed it (meters, degrees; 0 when a flag failed).
    struct SiteVerdict
    {
        SiteRefusal refusal = SiteRefusal::None;
        int piece = -1;
        float measured = 0.0f;

        bool Valid() const { return refusal == SiteRefusal::None; }
    };

    // The steepest corner of a piece: atan(|z corner - z center| / radius),
    // in degrees. 0 with no footprint or no center ground.
    float SlopeDegrees(const PieceSurvey& piece);

    // In order: interior, combat, too far from the player; then each piece in
    // order - a point with no ground, a point under water, an obstacle above
    // the limit, a slope above the limit. A value AT a limit passes.
    SiteVerdict ValidateSite(const SiteSurvey& survey, const MapperParams& params);

    // --- Fase 10G etapa C: the kit used from the inventory (D172) ---

    // What a use of `kit_local` does now. Not a camp kit: nothing. A game
    // paused by a menu (the inventory the player clicked in): wait, and ask
    // again when the game runs. Then the blueprint, or with it off the mount
    // at once, as the power does.
    enum class KitUseAction
    {
        Ignore,
        Wait,
        Blueprint,
        MountNow
    };
    const char* ToString(KitUseAction action);
    KitUseAction DecideKitUse(std::uint32_t kit_local, bool game_paused, bool blueprint_on);

    // The kits an install takes, one line per kit and holder: the tent and
    // each station of the plan, one each. The firewood is apart. Giving up
    // takes nothing - there is no take before an install.
    std::vector<KitHolding> KitsTakenOnInstall(const MountPlan& plan);

    // The pitched tent's menu (D174): the button order of the box.
    enum class TentChoice
    {
        Sleep,
        Strike,
        Leave
    };
    const char* ToString(TentChoice choice);
    TentChoice TentChoiceFromButton(int button);

    // The once-per-save lesson (D175): a kit arrived and the save has not
    // been taught.
    bool ShouldTeachCamp(bool taught, bool kit_arrived);

    // --- Levantar ---

    // PlacedPiece - a peca montada perto - mora no Camp.h (Fase 3b).

    struct StrikePlanItem
    {
        const CampCatalogEntry* entry = nullptr;
        std::size_t index = 0; // em `placed`
    };

    // O que e nosso e esta no raio de levantar: a tenda e a estacao
    // permanente voltam ao jogador como kit e a ref some; a descartavel fica.
    // A fogueira nao e do catalogo (e a vanilla) e nunca entra aqui.
    struct StrikePlan
    {
        std::vector<StrikePlanItem> back_to_player;
        std::vector<StrikePlanItem> left_behind;
    };

    StrikePlan PlanStrike(const std::vector<PlacedPiece>& placed, const MapperParams& params);

    // Ha tenda nossa no raio de levantar? E o "ja acampado" do montar.
    bool CampTentNearby(const std::vector<PlacedPiece>& placed, const MapperParams& params);
}
