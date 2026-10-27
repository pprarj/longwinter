// test_mapper_contract.cpp
// The public Papyrus contract v1 (D140 P6, Fase 10F Etapa B): what each of
// the four getters answers, by state. The registration in the VM and the
// actor lookup only the game proves (TESTPLAN T096); the mapping is here.

#include "TestFramework.h"

#include "Mapper/Contract.h"

#include <limits>

using namespace Longwinter::Mapper;
using Longwinter::Engine::Thermal::Stage;

// The neutral is exactly what the v1 stubs returned: a caller written
// against the stubs sees no change for an actor nobody tracks.
LW_TEST(Mapper_Contract_Neutral_IsTheV1Stub)
{
    LW_CHECK_NEAR(kContractNeutral.temperature, 0.0f, 1e-6f);
    LW_CHECK_EQ(kContractNeutral.stage, 5);
    LW_CHECK(!kContractNeutral.sheltered);
    LW_CHECK_EQ(ContractStageIndex(Stage::Morno), 5);
}

// The index is the enum order the contract header documents:
// 0=Morte 1=Hipotermia 2=Congelando 3=ComFrio 4=Fresco 5=Morno
// 6=Quente 7=Superaquecido 8=Exaustao 9=Desmaio.
LW_TEST(Mapper_Contract_StageIndex_FollowsTheDocumentedScale)
{
    LW_CHECK_EQ(ContractStageIndex(Stage::Morte), 0);
    LW_CHECK_EQ(ContractStageIndex(Stage::Hipotermia), 1);
    LW_CHECK_EQ(ContractStageIndex(Stage::Congelando), 2);
    LW_CHECK_EQ(ContractStageIndex(Stage::ComFrio), 3);
    LW_CHECK_EQ(ContractStageIndex(Stage::Fresco), 4);
    LW_CHECK_EQ(ContractStageIndex(Stage::Morno), 5);
    LW_CHECK_EQ(ContractStageIndex(Stage::Quente), 6);
    LW_CHECK_EQ(ContractStageIndex(Stage::Superaquecido), 7);
    LW_CHECK_EQ(ContractStageIndex(Stage::Exaustao), 8);
    LW_CHECK_EQ(ContractStageIndex(Stage::Desmaio), 9);
    // Out of range never escapes as a number the contract does not define.
    LW_CHECK_EQ(ContractStageIndex(static_cast<Stage>(42)), 5);
}

LW_TEST(Mapper_Contract_ReadingOf_CarriesBodyStageAndShelter)
{
    const ContractReading cold = ContractReadingOf(-37.5f, Stage::Congelando, ShelterGrade::None);
    LW_CHECK_NEAR(cold.temperature, -37.5f, 1e-6f);
    LW_CHECK_EQ(cold.stage, 2);
    LW_CHECK(!cold.sheltered);

    // Any shelter grade is "sheltered"; only None is not.
    LW_CHECK(ContractReadingOf(10.0f, Stage::Morno, ShelterGrade::Basica).sheltered);
    LW_CHECK(ContractReadingOf(10.0f, Stage::Morno, ShelterGrade::Avancada).sheltered);
    LW_CHECK(ContractReadingOf(10.0f, Stage::Morno, ShelterGrade::Especial).sheltered);
}

LW_TEST(Mapper_Contract_ReadingOf_NonFiniteBody_ReadsNeutral)
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    LW_CHECK_NEAR(ContractReadingOf(nan, Stage::Morno, ShelterGrade::None).temperature, 0.0f, 1e-6f);
    LW_CHECK_NEAR(ContractReadingOf(-inf, Stage::Morte, ShelterGrade::None).temperature, 0.0f, 1e-6f);
}

LW_TEST(Mapper_Contract_Board_UntrackedAndNone_ReadNeutral)
{
    ContractBoard board;
    board.Publish(0x14, ContractReadingOf(-60.0f, Stage::Hipotermia, ShelterGrade::None));

    const ContractReading stranger = board.Read(0x000A2C94);
    LW_CHECK_NEAR(stranger.temperature, 0.0f, 1e-6f);
    LW_CHECK_EQ(stranger.stage, 5);
    LW_CHECK(!stranger.sheltered);

    // None arrives as form id 0, and 0 is never published.
    board.Publish(0, ContractReadingOf(-60.0f, Stage::Hipotermia, ShelterGrade::Basica));
    LW_CHECK(!board.Holds(0));
    LW_CHECK_EQ(board.Read(0).stage, 5);
    LW_CHECK_EQ(board.Size(), static_cast<std::size_t>(1));
}

LW_TEST(Mapper_Contract_Board_TrackedActor_ReadsLastPublished)
{
    ContractBoard board;
    board.Publish(0x14, ContractReadingOf(-20.0f, Stage::ComFrio, ShelterGrade::None));
    board.Publish(0x14, ContractReadingOf(-45.0f, Stage::Congelando, ShelterGrade::Basica));
    const ContractReading player = board.Read(0x14);
    LW_CHECK(board.Holds(0x14));
    LW_CHECK_NEAR(player.temperature, -45.0f, 1e-6f);
    LW_CHECK_EQ(player.stage, 2);
    LW_CHECK(player.sheltered);
}

// The tick replaces the board whole: an actor served last tick and not this
// one falls back to neutral instead of keeping a stale reading.
LW_TEST(Mapper_Contract_Board_Clear_DropsToNeutral)
{
    ContractBoard board;
    board.Publish(0x14, ContractReadingOf(30.0f, Stage::Quente, ShelterGrade::None));
    board.Clear();
    LW_CHECK(!board.Holds(0x14));
    LW_CHECK_EQ(board.Read(0x14).stage, 5);
}

LW_TEST(Mapper_Contract_Calibration_IsOneForEveryClass)
{
    LW_CHECK_NEAR(CalibrationForActorClass(0), 1.0f, 1e-6f);
    LW_CHECK_NEAR(CalibrationForActorClass(1), 1.0f, 1e-6f);
    LW_CHECK_NEAR(CalibrationForActorClass(-1), 1.0f, 1e-6f);
    LW_CHECK_NEAR(CalibrationForActorClass(7), 1.0f, 1e-6f);
}
