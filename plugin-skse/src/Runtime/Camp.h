#pragma once

// Camp.h
// Longwinter - Runtime (Fase 3a, Etapa B)
//
// Montar e levantar, do lado da engine: resolve as formas do Longwinter_Core.esp,
// colhe o que o grupo carrega e o que esta montado perto, chama o plano puro
// (Mapper/CampPlan) e EXECUTA o que ele devolveu. Nenhuma regra de escolha
// mora aqui - ela e do Mapper, que roda no banco.
//
// Dois caminhos chegam na mesma funcao: os dois poderes menores (evento de
// conjuracao) e o canal [Debug] sAcampamento do harness (D038).

#include "Mapper/Camp.h"
#include "Mapper/CampPlan.h"
#include "Mapper/MagicCatalog.h"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>

namespace Longwinter::Runtime::Camp
{
    // kDataLoaded: resolve os ids locais do catalogo contra o Longwinter_Core.esp,
    // a lenha e a fogueira vanilla, e registra o evento de conjuracao.
    void Initialize();

    // kPostLoadGame / kNewGame: da os dois poderes a quem nao os tem, e
    // prepara o canal do harness para nao executar a ordem que ja estava no
    // .ini antes da carga.
    void OnGameLoaded(const char* reason);
    struct ConjuredFieldPose
    {
        RE::NiPoint3 ground;
        float heading;
    };
    std::optional<ConjuredFieldPose> ConjuredFieldAt(Mapper::ConjuredShelter kind, const RE::TESObjectREFR* shell);
    RE::FormID ActiveConjuredField();
    bool HasConjuredShelter(Mapper::ConjuredShelter kind);
    RE::TESObjectREFR* GreaterCampfire();
    std::optional<float> RescueFireSupport(RE::PlayerCharacter* player, const RE::NiPoint3& at);

    // Chamado a cada tique, depois da releitura do .ini: executa a ordem do
    // canal [Debug] sAcampamento quando o texto MUDA.
    void PollDebugOrder(RE::PlayerCharacter* player, const std::string& order);

    // The pitch power: with [Acampamento] bBlueprint on, enters the blueprint
    // (Fase 10G, D155); off, or from the harness `montar`, mounts at once at
    // the player, as before 10G.
    void Mount(RE::PlayerCharacter* player, const char* source);
    void Strike(RE::PlayerCharacter* player, const char* source, RE::TESObjectREFR* camp = nullptr);

    // --- The blueprint (Fase 10G, D155) ---

    // Every frame, from the player's update: the ghost follows, the site is
    // checked, and the mode ends on combat, a drawn weapon or a cell change.
    void UpdateBlueprint(RE::PlayerCharacter* player, float frame_delta);

    // --- The camp wheel (Fase 12 B) ---

    // What the mount gathers, without the plan: the group's kits and
    // firewood (the player first, then the followers near), interior, our
    // tent near, our fire near. Empty with the forms unresolved.
    Mapper::MountRequest GatherForWheel(RE::PlayerCharacter* player);

    // A slice chosen: the kit used, the same path as the inventory click
    // (D172) - the blueprint, or with bBlueprint off the mount at once.
    // Conserto rodada 10 A (D328): with TentOnly, the tent alone.
    void UseKitFromWheel(RE::PlayerCharacter* player, std::uint32_t kit_local,
        Mapper::MountOption option = Mapper::MountOption::Full);

    // D327: the campfire from firewood alone, no kit.
    void UseFirewoodFireFromWheel(RE::PlayerCharacter* player);

    bool BlueprintActive();

    // Conserto rodada 9 A (D308): the Pack Up Camp power from the wheel -
    // held or not, and the same strike the power asks for.
    bool PackUpPowerHeld(RE::PlayerCharacter* player);
    void StrikeFromWheel(RE::PlayerCharacter* player);

    // The kit's name from the plugin (its EditorID if it has none).
    std::string KitDisplayName(std::uint32_t kit_local);

    // kSaveGame and kPreLoadGame: the mode ends and the ghost goes, so no
    // save carries it. A ghost a save carried anyway is swept on load.
    void EndBlueprint(const char* reason);

    // D207: kSaveGame - the ghost goes so no save carries it, and the mode
    // stays: the next frame the game runs it is laid again where the player
    // stands (T108 still holds: the save has no ghost).
    void SuspendBlueprint(const char* reason);

    // base form da tenda montada -> o abrigo que ela da. O leitor usa isto
    // para achar o abrigo perto do jogador sem conhecer o catalogo.
    const std::unordered_map<RE::FormID, Mapper::Shelter>& TentBases();

    // Fase 3b: base form de TODA peca nossa montavel -> o id local dela no
    // catalogo, e o base form da fogueira vanilla (0 se nao resolveu). O
    // leitor usa isto para o descanso somar o acampamento.
    const std::unordered_map<RE::FormID, std::uint32_t>& PlacedLocals();
    RE::FormID CampfireBase();
    // Fase 12 A (D238): the base of our own LIT campfire (0 if unresolved) -
    // the reader sees it as a fire (heat, comfort); the unlit base is not one.
    RE::FormID OwnLitCampfireBase();
    // Every tick: our fires burn out and go by the game clock (D239).
    void UpdateCampfires();

    // Fase 5 (D099, D101): the conjured shelters. Their tents shelter like any
    // tent (they are in TentBases), and the greater one rests like a camp -
    // but they are NEVER in PlacedLocals, which is what breaking camp reads:
    // a conjured piece recognized there would hand the player a kit.
    //
    // Conjured tent base -> which shelter. The reader uses this for the rest.
    const std::unordered_map<RE::FormID, Mapper::ConjuredShelter>& ConjuredBases();

    // The shelter spell landed: place the shelter at the player, replacing
    // the previous one of the same kind, and write the game hour and the
    // references into the GLOBs so a load finds them again.
    void ConjureShelter(RE::PlayerCharacter* player, Mapper::ConjuredShelter kind, const char* source);

    // Every tick: a conjured shelter whose game hours ran out is deleted.
    struct SpectralBedSight
    {
        RE::NiPoint3 origin, direction;
    };
    const char* SpectralBedPrompt(RE::PlayerCharacter* player, const SpectralBedSight& sight);
    bool QueueSpectralBedActivation(RE::PlayerCharacter* player, const SpectralBedSight& sight);
    bool QueueBedRestMenu();
    bool IsOwnPhysicalBed(RE::FormID marker);

    void UpdateConjured();

    // Fase 13 (D251): a box with one "OK" button through the same safe queue
    // as the camp boxes (D178). False when the engine refused it.
    bool ShowInfoBox(const char* text);

    // Conserto rodada 10 C (D343): a box with the caller's buttons and
    // callback, through the same queue.
    bool ShowBox(const char* text, std::initializer_list<const char*> buttons,
        const RE::BSTSmartPointer<RE::IMessageBoxCallback>& callback);
}
