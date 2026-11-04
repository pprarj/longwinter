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

#include <string>
#include <string_view>

namespace Longwinter::Apply
{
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
        Saida     // calor, interior: na porta de saida
    };

    inline constexpr int kFaintOutcomeCount = 8;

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

        // O regime deste lado e Letal no nivel (e a chave da morte esta ligada).
        bool death_enabled = false;

        // A umidade no instante do desmaio, [0, 1].
        float wetness = 0.0f;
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
    std::string FaintWakeText(const FaintDecision& decision, int gold_taken);

    // D162: the three timings of the sequence, sanitized: the fall before
    // the black, the black, and the fade back. NaN or infinite falls back to
    // the default (3, 6, 3); the fall and the fade stay in [0, 15], the
    // black is at least 1.
    struct FaintTimes
    {
        float fall = 3.0f;
        float black = 6.0f;
        float fade_in = 3.0f;
    };
    FaintTimes FaintTimesOf(const ConsequenceParams& params);
}
