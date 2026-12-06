#pragma once

// Faint.h
// Longwinter - Apply (camada de aplicacao, pura)
//
// O que acontece DEPOIS do desmaio (D134, D156). O runtime le o mundo no
// instante do desmaio - povoado e estrada perto, seguidor de pe ou caido,
// agua, sombra, saida do interior - e entrega aqui como numeros. Isto
// devolve o desfecho, quantas horas passam, quanto ouro se perde e o estado
// com que o jogador acorda. Nada aqui toca ator nem mundo: o sorteio entra
// como numeros ja sorteados, e o banco prova cada desfecho e cada borda.
//
// Frio: o resgate e SOCIAL. A chance soma o povoado E a estrada (D134, "tem
// que ser dos dois"); o seguidor de pe soma, o caido nao resgata. Falhar na
// estrada e ser roubado; falhar fora e acordar onde caiu com a hipotermia no
// talo (A); morrer (B) so onde o nivel liga a morte.
//
// Calor: o resgate e GEOGRAFICO. Quem acolhe e o lugar - a sombra, a agua,
// e no interior a saida. O seguidor e transporte: alarga o alcance.

#include "Apply/ConsequenceParams.h"
#include "Apply/Visual.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Longwinter::Apply
{
    // D185: a place a rescue does not take the player to while it is closed
    // to them. The key is a faction the player must be in, or a quest that
    // must have reached `stage` (-1 = the key is a faction).
    // D193: the place may also be a keyword (every settlement carrying it),
    // the key may be a race the player is, and an entry with no key closes
    // the place unless another entry for it opens it.
    struct ClosedPlace
    {
        FormRef place;
        FormRef key;
        int stage = -1;
        bool has_key = true;
    };

    struct ClosedPlaceList
    {
        std::vector<ClosedPlace> places;
        int rejected = 0; // entries that did not read
    };

    // "Place>Key, Place>Key@stage, Place, ..." - each side "Plugin|FormID".
    // Empty entries are skipped; an unreadable one counts in `rejected`.
    ClosedPlaceList ParseClosedPlaces(std::string_view text);

    enum class FaintSide
    {
        Frio,
        Calor
    };

    enum class FaintOutcome
    {
        Aldeia,   // frio: levado ao povoado mais proximo (estalagem quando houver)
        Seguidor, // frio: o seguidor acende a fogueira e o jogador acorda ao lado
        Roubado,  // frio: ninguem socorreu na estrada, e alguem roubou
        NoLugar,  // A: acorda onde caiu, no fundo do estagio
        Morte,    // B: so onde o nivel liga a morte
        Sombra,   // calor, exterior
        Agua,     // calor, na margem
        Saida,    // calor, interior sem gente (mina, caverna, ruina): na porta de saida
        Dentro    // calor, interior habitado (D215): dentro, longe do fogo
    };

    inline constexpr int kFaintOutcomeCount = 9;

    const char* ToString(FaintOutcome outcome);
    const char* ToString(FaintSide side);

    // O nome do .ini/harness ("aldeia", "seguidor", ...), sem caixa.
    bool ParseFaintOutcome(std::string_view text, FaintOutcome& out);

    // O mundo no instante do desmaio, como a camada leu. Distancia em metros;
    // negativo = o leitor nao achou nada no alcance dele.
    struct FaintWorld
    {
        FaintSide side = FaintSide::Frio;
        bool interior = false;

        // Frio.
        float settlement_m = -1.0f;      // ate o povoado mais proximo (marcador da Location)
        bool settlement_destination = false; // ha povoado para onde levar, a qualquer distancia
        bool road_reader = false;        // o eixo da estrada tem leitor ligado
        float road_m = -1.0f;            // ate a peca de estrada mais proxima

        // Seguidor: de pe soma, caido (bleedout) nao resgata.
        bool follower_standing = false;
        bool follower_down = false;

        // Calor.
        float water_m = -1.0f; // ate a margem mais proxima
        float shade_m = -1.0f; // ate a sombra mais proxima
        float exit_m = -1.0f;  // interior: ate a porta que leva ao exterior
        // D215: interior habitado (estalagem, casa, templo - sInterioresResgate
        // e nenhuma de sInterioresFora) e a distancia ate o ponto dele mais
        // longe das fontes de calor; negativo = nenhum ponto achado.
        bool inhabited = false;
        float cool_m = -1.0f;

        // O regime deste lado e Letal no nivel (e a chave da morte esta ligada).
        bool death_enabled = false;

        // A umidade no instante do desmaio, [0, 1].
        float wetness = 0.0f;

        // D234: in water at the faint (swimming, or water above the feet),
        // and the distance to the nearest dry point; negative = none found.
        bool in_water = false;
        float dry_m = -1.0f;
    };

    // Os numeros ja sorteados, cada um em [0, 1). O runtime tira do gerador;
    // o banco escolhe.
    struct FaintRolls
    {
        float rescue = 0.5f; // contra a chance de resgate
        float who = 0.5f;    // qual eixo resgatou, pelo peso de cada um
        float robbery = 0.5f;
        float death = 0.5f;
        float hours = 0.5f;
        float gold = 0.5f;
    };

    struct FaintDecision
    {
        FaintSide side = FaintSide::Frio;
        FaintOutcome outcome = FaintOutcome::NoLugar;

        // A chance de resgate que valeu, e de onde veio (frio: os tres eixos;
        // calor: base + seguidor).
        float chance = 0.0f;
        float part_settlement = 0.0f;
        float part_road = 0.0f;
        float part_follower = 0.0f;
        bool on_road = false;

        float hours = 0.0f;         // horas de jogo que passam, 0 na morte
        float gold_fraction = 0.0f; // fracao do ouro levada, so no roubo

        // Onde acorda: true = outro lugar (o destino do desfecho); false = onde caiu.
        bool moves = false;
        // O seguidor de pe vai junto quando o jogador e levado.
        bool follower_goes = false;
        // D234: a faint in water that would wake where it fell wakes at the
        // nearest dry point instead (moves = true); `water_redirected` = there
        // was no dry point and the outcome became the next one of the draw.
        bool to_dry = false;
        bool water_redirected = false;

        // O estado ao acordar.
        float body_temp = 0.0f;
        float wetness = 0.0f;
    };

    // A chance de resgate no frio e as tres parcelas. Linear com a distancia:
    // cheia em 0, nada no alcance. Teto `resgate_chance_teto`.
    float ColdRescueChance(const FaintWorld& world, const ConsequenceParams& params,
        float& settlement, float& road, float& follower);

    // O destino do calor: o mais perto dos que o lugar tem dentro do alcance
    // (no interior so a saida). false = nenhum.
    bool HeatDestination(const FaintWorld& world, const ConsequenceParams& params, FaintOutcome& out, float& distance_m);

    FaintDecision DecideFaint(const FaintWorld& world, const ConsequenceParams& params, const FaintRolls& rolls);

    // D230: the death draw of a failed rescue, as the decision reads it -
    // the roll, the chance that applied (0 where the level does not kill)
    // and whether it kills. It is drawn on every faint and only counts when
    // the rescue fails; the log says it either way.
    struct RescueDeathDraw
    {
        float roll = 0.0f;
        float chance = 0.0f;
        bool dies = false;
    };
    RescueDeathDraw RescueDeath(const FaintWorld& world, const ConsequenceParams& params, const FaintRolls& rolls);

    // O harness (D038): o desfecho imposto, com horas, ouro e estado pela
    // mesma regra. O lado sai do mundo.
    // A estrada do Skyrim e malha, nao textura: as pecas de pedra e de terra
    // batida usam modelos de `Landscape\Roads\`. Derivado do caminho do
    // modelo, nao de lista curada - estrada de mod que use as mesmas pecas
    // funciona sem patch. Sem caixa, `/` ou `\`, com ou sem `meshes\`.
    bool IsRoadModel(std::string_view model_path);

    FaintDecision ForceFaint(FaintOutcome outcome, const FaintWorld& world, const ConsequenceParams& params,
        const FaintRolls& rolls);

    // O aviso ao acordar: o que aconteceu, e no roubo quanto ouro se foi.
    std::string FaintMessage(const FaintDecision& decision, int gold_taken);

    // D162: the waking text - what happened (FaintMessage) and the hours
    // that passed, rounded: "About 3 hours have passed."
    std::string FaintWakeText(const FaintDecision& decision, int gold_taken, bool fire_confirmed = false);

    // D162: the three timings of the sequence, sanitized: the fall before
    // the black, the black, and the fade back. NaN or infinite falls back to
    // the default (3, 6, 3); the fall and the fade stay in [0, 15], the
    // black is at least 1.
    struct FaintTimes
    {
        float fall = 3.0f;
        float black = 6.0f;
        float fade_in = 3.0f;
        // D199: when the full black takes over from the fade to black - a
        // little before the fall ends, so the fade never runs out and pops
        // the picture back for a frame before the black (the fade IMOD and
        // the fall have the same 3 s). Never negative.
        float black_start = 2.75f;
        // D260: first person - no fall; the screen darkens to black over
        // `fall`, and the full black takes over at its end.
        bool blackout = false;
    };
    FaintTimes FaintTimesOf(const ConsequenceParams& params);

    // D315: the cues of the animated cold fall, on the clock since the ACK
    // the OAR casts when the clip starts. `done` holds the cues already
    // handled; `fire` the ones to act on now (a sound to play, the black to
    // start), `late` the sounds dropped because the frame came more than
    // resgate_queda_som_atraso after their time.
    inline constexpr unsigned kCollapseKnees = 1u;
    inline constexpr unsigned kCollapseBody = 2u;
    inline constexpr unsigned kCollapseBlack = 4u;
    struct CollapseStep
    {
        unsigned fire = 0;
        unsigned late = 0;
    };
    CollapseStep CollapseCues(float since_ack, unsigned done, const ConsequenceParams& params);
    // D260: the same, knowing the camera. In first person, with
    // resgate_blackout_primeira_pessoa on, the fall becomes a fade to black
    // of resgate_blackout_segundos (0.5 to 15) and black_start is its end.
    FaintTimes FaintTimesOf(const ConsequenceParams& params, bool first_person, bool comparison_fade = false);

    // D199: how long before the fall ends the black takes over.
    constexpr float kBlackLeadSeconds = 0.25f;

    // --- D210: the rescue that varies ---

    // The weight of a settlement `distance_m` away: 1 / (1 + d / scale).
    // A scale of zero or less, or a negative distance, reads as weight 1.
    float RescueSettlementWeight(float distance_m, float scale_m);

    // Which settlements enter the draw, as indices into `distances_m` (the
    // open settlements of the player's world, any order), nearest first: the
    // nearest always, then the next ones within the radius, at most the
    // count (a count below 1 reads as 1). Empty input, empty output.
    std::vector<std::size_t> RescueCandidates(const std::vector<float>& distances_m, const ConsequenceParams& params);
    inline constexpr float kRescueNeighbourhoodMeters = 250.0f;

    // D216: the settlements of the hold the player fell in. `holds[i]` is the
    // hold of settlement i (0 = none known), `player_hold` the player's (0 =
    // unknown). Unknown, or no settlement in that hold: every index, as the
    // filter was before. Order kept.
    std::vector<std::size_t> SameHold(const std::vector<std::uint32_t>& holds, std::uint32_t player_hold);

    // D215: among the spots an inhabited interior offers, the one farthest
    // from the heat. `nearest_heat_m[i]` is the distance from spot i to its
    // nearest heat source (non-finite or negative = no source found, the
    // coolest there is). The index of the largest; SIZE_MAX when empty.
    std::size_t CoolestSpot(const std::vector<float>& nearest_heat_m);

    // One weighted draw: the index whose share of the total holds `roll`
    // (0 <= roll < 1; out of range is clamped). All weights zero or
    // negative: index 0. Empty: npos.
    std::size_t PickWeighted(const std::vector<float>& weights, float roll);

    // "LocTypeInn, LocTypeHouse" -> { "LocTypeInn", "LocTypeHouse" }: comma
    // separated, spaces trimmed, empties dropped.
    std::vector<std::string> SplitKeywordList(std::string_view text);

    // Conserto rodada 10 C (D347): the weight of one interior in the rescue
    // draw, from the location keywords it carries (`present`, EditorIDs).
    // 0 = left out: a keyword of `left_out`, or none of `wanted`. Otherwise
    // the inn weighs resgate_peso_estalagem, the temple resgate_peso_templo
    // (an inn that is also a temple counts as the inn), the rest 1.
    float RescueInteriorWeight(const std::vector<std::string>& present, const std::vector<std::string>& wanted,
        const std::vector<std::string>& left_out, const ConsequenceParams& params);
}
