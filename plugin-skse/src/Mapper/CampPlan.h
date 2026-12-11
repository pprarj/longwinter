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
#include "Mapper/Campfire.h"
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
        Grindstone,
        Workbench // Fase 12 D (D270): the armorer's workbench, outside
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
        // D191: where the mesh's entrance faces, in degrees added to the
        // camp's heading (0 = the mesh's local +Y). Only a Tent; 0 otherwise.
        float entrance_degrees = 0.0f;
        // Fase 12 C (D244): the scale the tent's ref is set to (the art of
        // the three larger tents is the large Nordic tent at 1.0 / 1.3 /
        // 1.5) and how many bedrolls go inside it (D247). Only a Tent; 1 and
        // 0 otherwise.
        float scale = 1.0f;
        int beds = 0;
        // D249: the kit's value in gold - the record's, written here by the
        // generator so the suite sees the price list. Only a Tent; 0 otherwise.
        int value = 0;
        // Fase 12 E (D276): the own model of the tent - its ACTI and its
        // ghost STAT. Only a Tent; 0 otherwise.
        std::uint32_t own_placed_local = 0;
        std::uint32_t own_ghost_local = 0;
    };

    std::span<const CampCatalogEntry> CampCatalog();
    const CampCatalogEntry* FindCampKit(std::uint32_t kit_local);
    // Either model of a tent finds its line (D276).
    const CampCatalogEntry* FindCampPlaced(std::uint32_t placed_local);
    // D278: which model a placed local is (Proprio only for an own tent's ACTI).
    TentModel ModelOfPlaced(std::uint32_t placed_local);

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

    // FirewoodHolding lives in Campfire.h since Fase 12 A: lighting a fire
    // takes from the group the same way the mount does.

    struct FloorPlane
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        float grade_x = 0.0f;
        float grade_y = 0.0f;

        float At(float px, float py) const;
        float SlopeDegrees() const;
    };

    // ZXY angles for a reference at a fixed clockwise Skyrim heading.
    struct FloorTilt { float x = 0.0f; float y = 0.0f; };
    FloorTilt TiltOnFloor(const FloorPlane& floor, float heading);
    FloorPlane LinedFloorFromRef(float x, float y, float z, float pitch, float roll, float yaw, bool original_size = false);

    // Fase 12 D (D272): our pitched tent near the player - world point,
    // angle and size - so a table used alone goes inside it.
    struct NearbyTent
    {
        float x = 0.0f;
        float y = 0.0f;
        float angle_z = 0.0f;
        ShelterGrade grade = ShelterGrade::None;
        TentModel model = TentModel::Atual; // D278
        ShelterMaterial material = ShelterMaterial::Simples; // Fase 12 F (D350): the table art
        float entrance_degrees = 0.0f;
        float z = 0.0f;
        std::optional<FloorPlane> floor; // tilted or legacy own Especial Forrada
        bool grounded_lined = false;    // new standing shell, no mesh floor
        bool original_size = false;
    };

    // Conserto rodada 10 A (D327, D328): what the wheel asked for. Full is the
    // kit (or the power) as before; TentOnly the chosen tent alone, with no
    // fire and no station; FirewoodFire a campfire from firewood alone, no
    // kit, unlit, for fogueira_lenha (the cost of the fire kit, D239).
    enum class MountOption
    {
        Full,
        TentOnly,
        FirewoodFire
    };

    const char* ToString(MountOption option);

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
        // Fase 12 A (D241): the nearest fire of ours within
        // `fogueira_panela_raio_metros` of the player (FireForPot), lit or not.
        std::optional<NearbyFire> fire_nearby;
        std::optional<NearbyTent> tent_nearby; // D272
        // Fase 12 F (D351): the stations already standing at the pitched tent
        // nearby (one per piece), so a kit used alone keeps to its size.
        std::vector<StationKind> stations_nearby;
        MountOption option = MountOption::Full; // D327, D328
        // D328: the nearest fire of ours within fogueira_existente_metros of
        // the player, lit or not: a whole camp builds no second one.
        std::optional<NearbyFire> fire_existing;
    };

    enum class MountRefusal
    {
        None,
        Interior,
        AlreadyCamped,
        NothingToMount,
        NeedsFire, // D241: the cooking kit used with no fire of ours nearby
        NeedsTent, // D240: a field station kit used with no pitched tent nearby
        // Fase 12 F (D351): a station kit used alone beside a tent that holds
        // no more stations, or a station that does not go in that size.
        StationLimit,
        StationNotInTent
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
        // D197: the group did not carry the firewood a campfire needs
        // (`fogueira_lenha` > 0 and the sum below it) - the mount says so.
        bool firewood_short = false;
        int firewood_needed = 0;
        int firewood_carried = 0; // D231: what the group carried, for the log
        // D196: a cooking kit was carried but no campfire goes up - the pot
        // only goes over the fire, and the kit stays in the inventory.
        bool cooking_without_fire = false;
        // Fase 12 A. D240: the fire the camp puts up goes up lit (6 firewood);
        // D239: the fire kit puts it up unlit (2) and is spent.
        bool campfire_lit = false;
        std::optional<MountTake> campfire_kit;
        bool fire_kit = false; // the plan is the fire kit, refused or not (the message)
        // D241: no fire in the plan, and the pot goes on the fire nearby.
        std::optional<NearbyFire> pot_fire;
        // D240: a field station (not the pot) was carried with no tent in the
        // plan - it goes up only beside a pitched tent, and stays in the pack.
        bool stations_without_tent = false;
        // D272: a station kit used alone beside this tent (the alchemy table
        // goes inside it).
        std::optional<NearbyTent> station_tent;
        // Fase 12 E (D278): the model the tent goes up in ([Acampamento] iModeloTenda).
        TentModel tent_model = TentModel::Atual;
        bool original_size = false;
        // Conserto rodada 10 A. D327: the fire from firewood alone (fire_kit
        // is set too: the same fire, the same refusals). D328: the tent
        // alone; and a fire of ours already near, so none was built.
        bool firewood_fire = false;
        bool tent_only = false;
        bool fire_kept = false;
        // Fase 12 F (D351): the stations the tent of the plan has room for
        // (-1: no tent, no limit) and how many carried kits stay packed.
        int station_limit = -1;
        int stations_left_out = 0;
    };

    // Fase 12 F (D351): how many stations a tent of a size takes - the
    // makeshift none, the small one, the medium two, the large five - and
    // whether a station goes with that size at all (the small tent has no
    // alchemy table: the table goes inside, and there is no room).
    int StationLimitOf(ShelterGrade grade);
    bool StationFitsTent(StationKind station, ShelterGrade grade);

    // Fase 12 F (D350): which bedroll art a tent lays - the vanilla bedroll
    // (the Nordic tents, and the makeshift one of the Codex), or the Codex
    // bedroll, full or compact, over an invisible bed.
    enum class BedArt
    {
        Vanilla,
        Normal,
        Compact,
        Spectral // Fase 12 F2 (D354): lw_ethereal_bedroll, the greater conjured shelter
    };
    const char* ToString(BedArt art);
    BedArt BedArtOf(ShelterGrade grade, TentModel model, bool original_size = false);
    // D350: the lift of the bedroll at its spot (units, the Codex layout z).
    float BedSpotLiftUnits(ShelterGrade grade, TentModel model);
    // D350: where the invisible bed goes in the frame of a Codex bedroll
    // (forward along it, and up): the sleeper head under the pillow, as the
    // vanilla Bedroll01 puts its marker 20 short of its roll.
    struct BedMarkerOffset
    {
        float forward = 0.0f;
        float up = 0.0f;
    };
    BedMarkerOffset BedMarkerOffsetOf(BedArt art);
    // D350: the Codex table stands this far ahead of the station FURN (the
    // use point, where its marker is), along the FURN's angle.
    constexpr float kAlchemyArtForwardUnits = 73.0f;
    bool FitsAlchemyArt(float bench_x, float bench_y, float bench_z, float bench_angle,
        float art_x, float art_y, float art_z, float art_angle);

    enum class AlchemyVisibility { NoBench, ShowBench, HideBench };
    AlchemyVisibility AlchemyVisibilityOf(bool bench_3d, bool art_3d);
    // D350: the piece `forward` units ahead of `from` along its angle, raised by `up`.
    struct ArtSpot
    {
        float x = 0.0f;
        float y = 0.0f;
        float angle_z = 0.0f;
    };
    ArtSpot AheadOf(float x, float y, float angle_z, float forward);

    // A regra, em ordem:
    //  - interior ou tenda nossa ja no raio: recusa, nada se tira de ninguem;
    //  - TENDA: o melhor GRAU que o grupo carrega (D030 e a escada); dentro
    //    dele, o material que o MODELO diz ser melhor agora (D037) - o
    //    `scorer`, que nao e uma tabela tempo->material de proposito. Empate
    //    (diferenca <= 0.01) fica com o primeiro do catalogo. Sem scorer,
    //    o primeiro do catalogo;
    //  - ESTACAO: uma de cada tipo, a descartavel antes da permanente
    //    (D188); a panela (Cooking) so com fogueira no plano (D196);
    //  - de quem: o jogador antes dos seguidores, em toda escolha;
    //  - FOGUEIRA: se a lenha do grupo somar `CampfireFirewood` (montar mais
    //    acender, D223), tirada do jogador primeiro;
    //  - nada para montar (nem tenda, nem estacao, nem fogueira): recusa.
    // Fase 12 A. Antes de tudo isso (menos o interior), o kit usado que fica
    // fora do acampamento:
    //  - o kit de fogueira: so a fogueira, APAGADA, por fogueira_lenha, e
    //    tenda perto nao recusa - fogueira sozinha nao e acampamento (D239);
    //  - o kit de cozinha: so a panela, sobre a fogueira nossa perto
    //    (`fire_nearby`); sem ela, recusa NeedsFire (D241);
    //  - o kit de estacao de campo: so a estacao, com tenda nossa armada perto
    //    (`camp_nearby`); sem ela, recusa NeedsTent (D240).
    // E no plano de sempre: a fogueira sobe ACESA (D240); a estacao de campo
    // so sobe com tenda no plano, senao fica na mochila (stations_without_tent);
    // a panela sem fogueira no plano vai na fogueira perto, se houver (D241).
    MountPlan PlanMount(const MountRequest& request, const MapperParams& params, const ShelterScorer& scorer = {});

    // D223: the firewood a campfire takes from the group - to build it
    // (fogueira_lenha) plus to light it (fogueira_lenha_acender), each rounded
    // up. A build cost of zero means no campfire, and the total is zero.
    int CampfireFirewood(const MapperParams& params);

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
    // D198: where the bedroll lies inside each tent, in the tent's own
    // frame (units; angle in radians, added to the tent's).
    struct BedSpot
    {
        float x = 0.0f;
        float y = 0.0f;
        float angle = 0.0f;
    };
    BedSpot BedSpotOf(ShelterGrade grade);
    // D247: every bedroll spot of a tent, the player's first (BedSpotOf is
    // that first one). In the tent's frame, in game units, for the tent at
    // its catalog scale - the bedroll itself is never scaled.
    std::vector<BedSpot> BedSpotsOf(ShelterGrade grade, TentModel model = TentModel::Atual, bool original_size = false);

    // Fase 12 D (D272): where each station stands. The cooking pot goes on
    // the fire; the alchemy table inside a tent that has room for it (the
    // three Nordic sizes, not the makeshift one); the rest outside, beside
    // the canvas.
    enum class StationSide
    {
        Fire,
        Inside,
        Outside
    };
    const char* ToString(StationSide side);
    StationSide StationSideOf(StationKind station, ShelterGrade grade, TentModel model = TentModel::Atual);
    // The table's spot inside, in the tent's own frame (angle in radians),
    // or none when the tent has no room for it.
    std::optional<BedSpot> InsideStationSpot(ShelterGrade grade, TentModel model = TentModel::Atual, bool original_size = false);
    // D271: the lantern's spot inside a permanent tent, in the tent's frame.
    std::optional<BedSpot> LanternSpotOf(ShelterGrade grade, TentModel model = TentModel::Atual);
    // D278: the turn of the tent's ref from the camp's frame - pi for the own
    // meshes, which open at their -Y; 0 for the Nordic ones.
    float TentArtTurn(TentModel model);
    Placement PlaceBed(float heading, const Shelter& tent, const MapperParams& params);
    Placement PlaceCampfire(float heading, const Shelter& tent, const MapperParams& params);
    Placement PlaceStation(float heading, int index, const Shelter& tent, const MapperParams& params);

    // The tent's footprint radius in meters (0 with no tent): the same
    // radius the shelter uses, from the vanilla art's ObjectBounds.
    float TentRadiusMeters(const Shelter& tent, const MapperParams& params);
    // Where the canvas ends ahead of the center (D250): the grade front,
    // or its radius when the front is 0. 0 without a tent.
    float TentFrontMeters(const Shelter& tent, const MapperParams& params);
    // D272: the canvas edge to the side ([Abrigo] f*LadoMetros); 0 = the radius.
    float TentSideMeters(const Shelter& tent, const MapperParams& params);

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
        Bed,    // Fase 10G etapa C: never in LayoutCamp - see LayoutBed
        Lantern // Fase 12 D (D271): never in LayoutCamp - see LayoutLantern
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
        // D244: the ref's scale - the tent's catalog scale; 1 for the rest.
        float scale = 1.0f;
        // D241: the pot on a fire already standing - laid at the fire, not at
        // the anchor, and the site check skips it (the fire is there).
        bool fixed = false;
        bool on_existing_fire = false;
        bool on_existing_floor = false;
        bool follows_fire = false;
        // Conserto rodada 9 A (D305): the tent door, where the front of the
        // canvas meets the ground, out along the entrance.
        bool has_door = false;
        float door_x = 0.0f;
        float door_y = 0.0f;
        // Fase 12 F (D349): where the ref goes, from (x, y): the tent whose
        // art has its origin off its middle. 0 for every other piece.
        float ref_dx = 0.0f;
        float ref_dy = 0.0f;
        std::optional<float> support_z;
        bool on_planned_floor = false;
        FloorTilt tilt;
        std::optional<FloorPlane> floor;
        bool grounded_lined = false; // the standing shell or its interior alchemy station
        std::optional<float> companion_support_z; // alchemy art or the shell's separate rear clutter
    };
    void SeatOnFloor(LaidPiece& piece, const FloorPlane& floor, float lift);

    enum class WardrobeStyle { Fur, Waxed, Spirit };
    struct WardrobePlacement
    {
        WardrobeStyle style;
        std::array<float, 3> position;
        FloorTilt tilt;
        float heading;
    };
    std::optional<WardrobePlacement> PlanWardrobe(const LaidPiece& shell, const Shelter& shelter);

    LaidPiece BedMarkerPose(const LaidPiece& bed, BedArt art, bool player_sleep = false);
    enum class BedMarkerMatch { Unknown, Layout, PlayerSleep };
    BedMarkerMatch MatchSpectralBedMarker(const LaidPiece& mat, const LaidPiece& marker, bool player_slot);
    LaidPiece AlchemyArtPose(const LaidPiece& bench);

    // The whole plan (tent, campfire, stations, in that order) at `anchor`.
    // The tent goes on the anchor; the rest offset from it as today. D196:
    // the cooking station goes ON the campfire, at the fire's point and
    // angle; the other stations take the side slots in their order, as if
    // the pot were not there.
    std::vector<LaidPiece> LayoutCamp(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params);

    // D191: the heading the campfire and the stations are laid by - the
    // camp's heading turned to the planned tent's entrance (unchanged with
    // no tent). The bed keeps the camp's heading.
    float EntranceHeading(float heading, const MountPlan& plan);

    // Fase 10G etapa C (D173): the bedroll inside a mounted tent - the
    // PlaceBed offset (the measured spot of each tent, D198) at the
    // anchor. None with no tent in the plan. It is not in LayoutCamp: it
    // sits inside the tent's footprint, which the site check already read,
    // and it has no ghost.
    std::optional<LaidPiece> LayoutBed(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params);

    // D247: all the bedrolls inside a mounted tent - the first `beds` spots
    // of BedSpotsOf for the planned tent; the first (index 0) is the
    // player's. LayoutBed is that first one. Empty with no tent.
    std::vector<LaidPiece> LayoutBeds(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params, bool original_size = false);
    bool FitsBedArt(const LaidPiece& slot, const LaidPiece& art);
    bool FitsBedMarker(const LaidPiece& art, const LaidPiece& marker, BedArt kind, bool player_sleep = false);
    bool HasFittedWaxedFloor(const MountPlan& plan);
    bool HasLinedFloor(const MountPlan& plan);
    bool HasResizedTent(const MountPlan& plan);
    std::vector<LaidPiece> LayoutBlueprint(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params);

    // D271: the lantern inside a permanent tent, at its measured spot; none
    // without a tent, for the single-use one, or with bLuzNaTenda off.
    std::optional<LaidPiece> LayoutLantern(const SiteAnchor& anchor, const MountPlan& plan, const MapperParams& params);

    // The blueprint's anchor: ahead of the player along the player's heading,
    // far enough that the tent clears the player (tent radius, or the no-tent
    // distance, plus `blueprint_distancia_metros`). The camp's heading is the
    // player's plus the turn the player gave it. Conserto rodada 10 A (D330):
    // with a tent, the camp is turned so its entrance faces the player, and
    // the anchor goes far enough that the fire and the pot, now between the
    // tent and the player, clear the player too.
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
    std::array<SiteAnchor, 7> ConjuredCampAnchors(const SiteAnchor& original);

    std::vector<FootprintPoint> LinedFloorPoints(const SiteAnchor& anchor, const std::vector<LaidPiece>& laid, bool spectral = false);
    std::array<FootprintPoint, 6> LinedApproachPoints(const SiteAnchor& anchor, float shell_scale = kLargeTentScale, bool spectral = false);
    FootprintPoint GroundedClutterPoint(const LaidPiece& tent);

    // What the adapter read at one footprint point. `ground_z` in game units;
    // `obstacle_above_m` is how far above the ground a downward ray first hit
    // something (0 = it reached the ground).
    struct SiteSample
    {
        bool has_ground = false;
        float ground_z = 0.0f;
        float obstacle_above_m = 0.0f;
        float x = 0.0f;
        float y = 0.0f;
        float land_z = 0.0f;
        float solid_z = 0.0f;
        float water_depth_m = 0.0f;
        int layer = -1;
        std::uint32_t ref = 0;
        std::uint32_t base = 0;
        const char* purpose = "footprint";
        int ignored_hits = 0;
        float normal_z = 0.0f;
        bool fixed_support = false;
        std::optional<float> water_z;
        float normal_x = 0.0f;
        float normal_y = 0.0f;
    };
    void ApplyGroundHit(SiteSample& sample, bool continuous_land);
    enum class SiteContactKind { Ignore, Land, FixedSurface, Obstruction };
    struct SiteContact
    {
        SiteContactKind kind;
        float z;
        float normal_z;
        int layer;
        std::uint32_t ref;
        std::uint32_t base;
        float normal_x = 0.0f;
        float normal_y = 0.0f;
    };
    void ConsiderSiteContact(std::optional<SiteContact>& nearest, SiteSample& sample, SiteContact contact);
    void ApplySiteContact(SiteSample& sample, const SiteContact& contact, bool fixed_plane, const MapperParams& params);
    void ConfirmSiteSupports(std::span<SiteSample> samples, const MapperParams& params);
    void ConfirmLinedSupports(std::span<SiteSample> samples, const MapperParams& params);

    struct PieceSurvey
    {
        LaidRole role = LaidRole::Tent;
        float footprint_m = 0.0f;
        std::array<SiteSample, kFootprintSamples> samples{}; // FootprintSamples order
        // D305: the ground under the tent door, when the piece has one.
        bool has_door = false;
        SiteSample door{};
        bool on_lined_floor = false;
        bool has_grounded_alchemy = false;
        std::array<SiteSample, kFootprintSamples> alchemy_art{};
    };

    struct SiteSurvey
    {
        bool interior = false;
        bool in_combat = false;
        float distance_to_player_m = 0.0f;
        bool has_water = false;
        float water_z = 0.0f; // game units
        std::vector<PieceSurvey> pieces;
        std::vector<SiteSample> lined_floor;
        std::array<SiteSample, 6> lined_approach{};
        SiteAnchor lined_anchor;
        bool grounded_lined = false;
        bool fitted_floor = false;
        std::optional<SiteSample> lined_clutter;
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
        Slope,
        DoorSlope, // D305
        FoundationGap
    };

    const char* ToString(SiteRefusal refusal);

    // The verdict, with the piece that failed (-1 = the site as a whole) and
    // the number that failed it (meters, degrees; 0 when a flag failed).
    struct SiteVerdict
    {
        SiteRefusal refusal = SiteRefusal::None;
        int piece = -1;
        float measured = 0.0f;
        std::optional<SiteSample> sample;

        bool Valid() const { return refusal == SiteRefusal::None; }
    };

    // The steepest corner of a piece: atan(|z corner - z center| / radius),
    // in degrees. 0 with no footprint or no center ground.
    float SlopeDegrees(const PieceSurvey& piece);

    // D305: the ground under the door less the ground under the center, in
    // meters (positive: the door uphill). 0 without both grounds.
    float DoorRiseMeters(const PieceSurvey& piece);

    // D305: how far the tent goes up, in game units, so its door stands on
    // the ground: the rise when the door is uphill and within
    // blueprint_porta_desnivel_metros; 0 otherwise (a door downhill stays
    // open over the ground, and past the limit the site is refused).
    float TentLiftUnits(const PieceSurvey& piece, const MapperParams& params);

    // In order: interior, combat, too far from the player; then each piece in
    // order - a point with no ground, a point under water, an obstacle above
    // the limit, a slope above the limit. A value AT a limit passes.
    SiteVerdict ValidateSite(const SiteSurvey& survey, const MapperParams& params);
    bool CanPitchTentAlone(const SiteSurvey& survey, const SiteVerdict& full, const MapperParams& params);
    struct LinedSeat
    {
        float floor_z = 0.0f;
        float gap_units = 0.0f;
        float bearing_gap_units = 0.0f;
        std::size_t lowest_bearing = 0;
        FloorPlane plane;
    };
    LinedSeat MeasureLinedSeat(const SiteSurvey& survey);
    SiteVerdict LinedEntrance(const SiteSurvey& survey, const FloorPlane& floor, const MapperParams& params);
    SiteVerdict GroundedLinedEntrance(const SiteSurvey& survey, const MapperParams& params);
    void AssignSupports(std::vector<LaidPiece>& laid, const SiteSurvey& survey, const MountPlan& plan, const MapperParams& params);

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
        Leave,
        Sit,
        LieDown,
        Dismiss,
        GetUp,
        Stay
    };
    const char* ToString(TentChoice choice);

    // Fase 12 C (D248): two menus. The pitched tent's has no Sleep any more
    // (Pack up, Leave); the player's bedroll has Sleep, Pack up, Leave. A
    // button out of range is Leave.
    enum class CampMenu
    {
        Tent,
        Bed,
        BedWithRest,
        ConjuredBed,
        ConjuredBedWithRest,
        Sitting,
        LyingDown,
        Sleeping
    };
    const char* ToString(CampMenu menu);
    // The button's text in the game.
    const char* ChoiceLabel(TentChoice choice);
    std::span<const TentChoice> CampMenuChoices(CampMenu menu);
    TentChoice CampMenuChoiceFromButton(CampMenu menu, int button);
    bool IsBedRestFollowUp(TentChoice choice);
    std::optional<CampMenu> PlayerBedMenu(bool conjured, bool poses_available, std::uint32_t target,
        std::uint32_t occupied, bool sleeping, bool transitioning);

    enum class CampCreation { Other, PhysicalTent, ConjuredShelter };
    bool CanCreateCamp(CampCreation creation, bool physical_active, bool conjured_active);

    // The awake furniture uses the mat's centre and the sleeping heading.
    LaidPiece BedRestPlacement(const LaidPiece& mat, BedArt art, TentChoice choice = TentChoice::Sit);
    bool FitsBedRestPlacement(const LaidPiece& mat, const LaidPiece& marker, BedArt art);

    enum class BedSleepAction { Wait, RestoreCamera, Activate, Confirm, Fallback };
    struct BedSleepProgress
    {
        float elapsed = 0.0f;
        float stable = 0.0f;
        bool attempted = false;
        float standing = 0.0f;
        bool camera_requested = false;
    };
    struct BedSleepObservation
    {
        bool target_valid = false;
        bool recovered = false;
        bool controls_ready = false;
        bool native_acknowledged = false;
        bool standing_after_recovery = false;
        bool can_restore_camera = false;
    };
    BedSleepAction StepBedSleepHandoff(BedSleepProgress& progress, const BedSleepObservation& observation, float delta);
    bool ConfirmsBedSleep(std::uint32_t destination, std::uint32_t occupied, bool sleeping_pose, bool sleeping_menu);

    enum class BedRestPhase { Loading, Entering, Resting, Leaving, Reloading };
    enum class BedRestAction { Wait, Enter, Rest, Leave, Retire, Recover };

    struct BedRestObservation
    {
        float elapsed = 0.0f;
        bool marker_ready = false;
        bool occupied = false;
        bool seated = false;
        bool detached = false;
        bool stop = false;
    };
    BedRestAction StepBedRest(BedRestPhase phase, const BedRestObservation& reading);
    bool BedRestCanReturnCamera(BedRestPhase phase, const BedRestObservation& reading,
        bool same_camera, bool furniture_camera, bool looking);
    bool BedRestKeepEntryCamera(bool player_target, bool third_person, bool furniture_camera, bool carried_root_matches);
    std::optional<TentChoice> BedRestAfterRelease(BedRestPhase phase, std::optional<TentChoice> requested,
        bool furniture_clear);

    std::uint32_t ObserveCampFurniture(std::uint32_t previous, std::uint32_t current, bool in_furniture_transition,
        std::uint32_t accepted_sleep_entry = 0);
    bool BedRestInUse(BedRestPhase phase, bool entry_accepted, bool exact, bool another, bool in_furniture_transition);
    bool CampRemovalTouchesUse(std::uint32_t furniture, std::uint32_t rest_tent,
        std::span<const std::uint32_t> removing, std::span<const std::uint32_t> tents);
    bool NoteDeferredCampExpiry(bool& already_deferred);

    // Fase 12 D (D274): what activating a piece of the camp does. Only the
    // player's bedroll has the camp menu (sleep, pack up, leave); the tent
    // has none and says so; the other bedrolls are refused to the player and
    // left to the followers. `sleep_pass` is the one activation Sleep lets
    // through to the engine's bed.
    enum class ActivatedPiece
    {
        Other,
        Tent,
        PlayerBed,
        CompanionBed
    };
    enum class CampActivation
    {
        Engine,
        BedMenu,
        RefuseBed,
        TentNotice
    };
    const char* ToString(CampActivation activation);
    CampActivation DecideCampActivation(ActivatedPiece piece, bool by_player, bool sleep_pass);

    // Conserto rodada 9 A (D301): the cooking pot beside a fire, from the
    // fire point and angle: fogueira_panela_recuo_metros out along the fire
    // angle (our fire angle is the tent entrance, so the pot goes to the side
    // away from the tent), turned to face the fire.
    Placement PotOverFire(const Placement& fire);

    // Conserto rodada 9 A (D303): the blueprint question and its button.
    // With a tent it is a camp; a fire with no tent (the pot may sit by it)
    // is a campfire; stations alone are set up.
    struct MountPrompt
    {
        const char* question = "";
        const char* button = "";
    };
    MountPrompt MountPromptFor(const MountPlan& plan);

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
    // permanente voltam ao jogador como kit e a ref some; a descartavel
    // (uso unico) some do mundo e NAO volta (D195). A fogueira nao e do
    // catalogo (e a vanilla) e nunca entra aqui: ela fica.
    struct StrikePlan
    {
        std::vector<StrikePlanItem> back_to_player;
        std::vector<StrikePlanItem> removed;

        bool Empty() const { return back_to_player.empty() && removed.empty(); }
    };

    StrikePlan PlanStrike(const std::vector<PlacedPiece>& placed, const MapperParams& params);

    // D246: packing up spends a single-use tent - the menu asks first.
    bool StrikeSpendsTent(const StrikePlan& plan);

    // Fase 12 D (D273): the cooking pot on a fire comes back when the fire is
    // put out or taken apart, or by its own button. `near_fire` are our
    // pieces with their distance FROM THE FIRE. A permanent pot comes back as
    // its kit; a single-use one is spent and only goes.
    struct PotBackPlan
    {
        std::vector<StrikePlanItem> back_to_player;
        std::vector<StrikePlanItem> removed;

        bool Empty() const { return back_to_player.empty() && removed.empty(); }
    };

    PotBackPlan PlanPotBack(const std::vector<PlacedPiece>& near_fire, const MapperParams& params);

    // The HUD line after a mount (D196, D197): "You make camp." plus, when
    // it applies, that no campfire went up for want of firewood and that
    // the cooking pot waits for a fire. A refusal for nothing to mount
    // says what a campfire needs when firewood was short.
    std::string MountMessage(const MountPlan& plan);

    // D231: the log of a campfire that did not go up for want of firewood -
    // "carried=5 needed=6 missing=1" - or empty when it was not short.
    std::string FirewoodShortLine(const MountPlan& plan);

    // Conserto rodada 10 A (D328): the nearest of the fires, or none.
    std::optional<NearbyFire> NearestFire(const std::vector<NearbyFire>& fires);

    // D329: the followers a plan takes from - holder > 0, in holder order,
    // once each: the tent, the stations, the fire kit and the firewood.
    std::vector<int> FollowerHoldersOf(const MountPlan& plan);

    // D329: the sentence the mount message ends with when a follower gave
    // something (From NAME's pack. / From the packs of A and B.), empty
    // for no one. An empty name reads as a follower.
    std::string FollowerTakesLine(const std::vector<std::string>& names);

    // D331: where a conjured shelter goes - ahead of the caster along the
    // heading, the tent radius plus magia_conjurado_distancia_metros away,
    // its door turned back to the caster (heading + pi, as D330).
    // With a fire (the greater shelter), far enough that the fire before the
    // door clears the caster too.
    SiteAnchor ConjureAnchor(float player_x, float player_y, float player_heading, const Shelter& tent,
        const MapperParams& params, bool with_fire = false);

    // D331: the conjured tent as a laid piece for the site check of D305:
    // its footprint, and the door out along the heading of the anchor.
    LaidPiece ConjureTentPiece(const SiteAnchor& anchor, const Shelter& tent, const MapperParams& params);

    // Fase 12 F2 (D355): the force field of a conjured shelter - the vanilla
    // Eye of Magnus barrier (MGEyeBarrierSmall for the lesser, Large for the
    // greater), scaled so its ring wall stands 35 units past the reach of
    // the shell, and lifted so its foot meets the ground; measured by
    // Dev/Sondas/fase12-f2/medir_barreira.py (medida-barreira.txt).
    enum class BarrierMesh
    {
        Small,
        Large
    };
    const char* ToString(BarrierMesh mesh);
    struct BarrierFit
    {
        BarrierMesh mesh = BarrierMesh::Small;
        float scale = 1.0f;
        float lift_units = 0.0f;
        float inner_wall_units = 0.0f;
        float top_units = 0.0f;

        float Radius() const { return inner_wall_units * scale; }
        float Height() const { return lift_units + top_units * scale; }
        float Relift(float prior_scale) const { return lift_units * (1.0f - prior_scale / scale); }
    };
    BarrierFit ConjuredBarrierOf(ShelterGrade grade);
    bool InsideLesserField(float local_x, float local_y, float height);

    // Fase 12 F2 (D354, D355): what a conjured shelter lays, in world units,
    // from the anchor of ConjureAnchor. The tent is a Shelter of model
    // Conjurado. The greater one carries the four bedrolls and the table of
    // the Codex INTEGRACAO.txt at their offsets (never multiplied by the
    // shell scale), each over the invisible bed or station of D350; the
    // lesser one is the shell alone. Neither carries a lantern, and no kit
    // installs a station by them (their bases are not of the catalog, D099).
    struct ConjuredLayout
    {
        LaidPiece shell;                    // as ConjureTentPiece
        std::vector<LaidPiece> bed_art;     // the ethereal bedrolls, the first for the player
        std::vector<LaidPiece> beds;        // the invisible bed under each
        float bed_art_lift_units = 0.0f;
        float bed_lift_units = 0.0f;        // the art lift plus the marker lift
        std::optional<LaidPiece> station;   // the alchemy station, at the use point
        std::optional<LaidPiece> table_art; // the ethereal table, ahead of it
        float table_lift_units = 0.0f;
        std::optional<LaidPiece> fire;
        LaidPiece barrier;                  // at the camp point, its scale in .scale
        BarrierMesh barrier_mesh = BarrierMesh::Small;
        float barrier_lift_units = 0.0f;
    };
    struct SpectralFloorFrame
    {
        std::array<float, 3> origin, across, along, up;
        float scale;
    };
    std::array<LaidPiece, 4> SpectralBedsOnFloor(const SpectralFloorFrame& frame);
    struct SpectralBearing
    {
        float x, y, z;
    };
    struct SpectralBedSeat
    {
        LaidPiece art;
        float min_clearance, max_clearance;
    };
    std::array<FootprintPoint, 9> SpectralBedBearingPoints(const LaidPiece& bed);
    std::optional<SpectralBedSeat> FitSpectralBedToSupport(const LaidPiece& bed,
        const std::array<SpectralBearing, 9>& support);
    bool IsInsideSpectralCanopy(const std::array<float, 3>& feet);
    constexpr bool SpectralAimCanReplace(std::uint32_t target, std::uint32_t player, std::uint32_t shell)
    {
        return shell != 0 && (target == 0 || target == player || target == shell);
    }
    std::optional<float> SpectralBedAimDistance(const std::array<float, 3>& origin,
        const std::array<float, 3>& direction, float limit);
    void SeatConjuredCamp(ConjuredLayout& lay, const SiteSurvey& accepted);
    ConjuredLayout LayoutConjured(const SiteAnchor& anchor, const Shelter& tent, bool with_fire, const MapperParams& params);

    // Fase 12 F2 (D357): a station standing near the player, and the
    // stations of one camp among them - each station belongs to the tent
    // whose camp point is nearest it (a tie stays with `camp`), so the
    // stations of a neighbour camp no longer count toward the limit here.
    struct StationPoint
    {
        StationKind station = StationKind::Alchemy;
        float x = 0.0f;
        float y = 0.0f;
    };
    std::vector<StationKind> StationsOfCamp(const GroundPoint& camp, std::span<const GroundPoint> other_tents,
        std::span<const StationPoint> stations);

    // Ha tenda nossa no raio de levantar? E o "ja acampado" do montar.
    bool CampTentNearby(const std::vector<PlacedPiece>& placed, const MapperParams& params);
}
