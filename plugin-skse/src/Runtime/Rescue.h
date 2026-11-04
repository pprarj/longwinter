#pragma once

// Rescue.h
// Longwinter - Runtime (conserto do desmaio, D134 e D156)
//
// O lado da engine do desmaio: le o mundo no instante em que o jogador cai
// (povoado, estrada, seguidor, agua, sombra, saida - so sob demanda, nunca
// por tique, D153 item 6), entrega ao sorteio puro (Apply/Faint) e EXECUTA o
// desfecho: tela preta, horas que passam, transporte do jogador e do
// seguidor, roubo, fogueira do seguidor e o estado ao acordar. A regra de
// escolha mora no Apply; aqui so se le e se aplica.

#include "Apply/Faint.h"
#include "Mapper/Assemble.h"

#include <optional>
#include <string>

namespace Longwinter::Runtime::Rescue
{
    // kDataLoaded: os povoados e as estalagens, uma vez.
    void Initialize();

    // Carga e jogo novo: aborta uma sequencia no meio e devolve os controles.
    void Reset(const char* reason);

    // O desmaio do jogador acabou de acontecer (o ragdoll ja comecou). Le o
    // mundo, sorteia e abre a sequencia. Na Morte devolve a decisao e nao
    // abre nada: quem mata e quem chamou.
    Apply::FaintDecision Begin(RE::PlayerCharacter* player, Apply::FaintSide side, bool death_enabled, float wetness,
        const char* reason, std::optional<Apply::FaintOutcome> forced = std::nullopt);

    // Ha uma sequencia em curso (entre cair e acordar).
    bool Active();

    // A cada quadro, do update do jogador, antes do teste de celula.
    void Update(RE::PlayerCharacter* player, float frame_delta);

    // A cada tique, antes de qualquer leitura do estado: o corpo e a umidade
    // com que o desfecho mandou acordar, uma vez.
    bool TakeWake(Mapper::ActorThermalState& state);

    // [Debug] sDesmaio (D038): "<desfecho>/N" impoe o desfecho; "frio/N" e
    // "calor/N" sorteiam de verdade. Executa quando o texto MUDA.
    void PollDebugOrder(RE::PlayerCharacter* player, const std::string& order, float wetness);
}
