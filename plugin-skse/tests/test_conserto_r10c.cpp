// test_conserto_r10c.cpp
// Longwinter - conserto da rodada 10, etapa C: interface e magia (D343-D348).
//
// The first run once per game, with the seen kept outside the save (D343);
// the menus that hide the HUD and the two bars' places (D344); the drink's
// length (D345); no Alteration XP for a recast (D346); the rescue's place
// filter (D347); the Campfire in place of the kit (D348).

#include "TestFramework.h"

#include "Apply/ConsequenceParams.h"
#include "Apply/Faint.h"
#include "Apply/Intro.h"
#include "Apply/IntroMemory.h"
#include "Apply/Thermometer.h"
#include "Apply/Visual.h"
#include "Mapper/CampPlan.h"
#include "Mapper/CampWheel.h"
#include "Mapper/Magic.h"
#include "Mapper/MapperParams.h"

#include <array>
#include <string>
#include <vector>

namespace
{
    namespace A = Longwinter::Apply;
    namespace M = Longwinter::Mapper;
    using A::IntroEvent;

    constexpr std::uint32_t kKitCampfire = 0x8C1;

    std::array<bool, A::kIntroEventCount> NoFlags() { return {}; }

    // A moment where anything may show.
    A::IntroMoment Clear()
    {
        A::IntroMoment m;
        m.seconds_since_load = 100.0f;
        return m;
    }

    // The runtime's rule in one place: shown = file bits of the game or the save's flags.
    bool Shown(const A::IntroMemory& memory, std::uint64_t game, const std::array<bool, A::kIntroEventCount>& save, IntroEvent e)
    {
        return A::MergeSeen(A::SeenBits(memory, game), save)[static_cast<std::size_t>(e)];
    }
}

// --- D343: once per game ---

LW_TEST(ConsertoR10C_Intro_GameIdHalvesRoundTripIn24Bits)
{
    const std::uint64_t id = A::NewGameId(0xFEDCBA9876543210ull);
    LW_CHECK(id != 0);
    LW_CHECK(!A::IsLegacyGameId(id));
    LW_CHECK(A::GameIdHigh(id) <= A::kGameIdHalfMask);
    LW_CHECK(A::GameIdLow(id) <= A::kGameIdHalfMask);
    // A GLOB float carries each half exactly.
    const float hi = static_cast<float>(A::GameIdHigh(id));
    const float lo = static_cast<float>(A::GameIdLow(id));
    LW_CHECK_EQ(A::ComposeGameId(static_cast<std::uint32_t>(hi), static_cast<std::uint32_t>(lo)), id);
    LW_CHECK_EQ(A::NewGameId(0), std::uint64_t{ 1 }); // never "no id"
}

LW_TEST(ConsertoR10C_Intro_LegacyIdIsStableAndMarked)
{
    const auto a = A::LegacyGameId("Hadvar's friend");
    LW_CHECK_EQ(a, A::LegacyGameId("Hadvar's friend"));
    LW_CHECK(A::IsLegacyGameId(a));
    LW_CHECK(a != A::LegacyGameId("Another"));
    LW_CHECK((a & ~A::kGameIdMask) == 0);
}

LW_TEST(ConsertoR10C_Intro_NewGameShowsEverything)
{
    // Case 1 of the T: a new game, a file that knows another game.
    A::IntroMemory memory;
    const std::uint64_t old_game = A::NewGameId(111);
    A::MarkSeen(memory, old_game, IntroEvent::Welcome);
    A::MarkSeen(memory, old_game, IntroEvent::Cold);
    const std::uint64_t new_game = A::NewGameId(222);
    LW_CHECK(!Shown(memory, new_game, NoFlags(), IntroEvent::Welcome));
    LW_CHECK(!Shown(memory, new_game, NoFlags(), IntroEvent::Cold));
    A::IntroParams params;
    const auto d = A::DecideIntro(IntroEvent::Welcome, Shown(memory, new_game, NoFlags(), IntroEvent::Welcome), params, Clear());
    LW_CHECK(d.verdict == A::IntroVerdict::Show);
}

LW_TEST(ConsertoR10C_Intro_OldSaveOfTheSameGameDoesNotShowAgain)
{
    // Case 2: the hint shown after the save; the save, loaded again, has its
    // flag at 0, and the file still knows.
    A::IntroMemory memory;
    const std::uint64_t game = A::NewGameId(333);
    A::MarkSeen(memory, game, IntroEvent::Cold);
    const auto save_from_before = NoFlags();
    LW_CHECK(Shown(memory, game, save_from_before, IntroEvent::Cold));
    const auto d = A::DecideIntro(IntroEvent::Cold, Shown(memory, game, save_from_before, IntroEvent::Cold), A::IntroParams{}, Clear());
    LW_CHECK(d.verdict == A::IntroVerdict::Skip);
    LW_CHECK(d.reason == A::IntroReason::AlreadyShown);
}

LW_TEST(ConsertoR10C_Intro_SecondLoadThroughTheFile)
{
    // Case 3: what was written is what is read on the next load.
    A::IntroMemory memory;
    const std::uint64_t game = A::NewGameId(444);
    LW_CHECK(A::MarkSeen(memory, game, IntroEvent::Book));
    LW_CHECK(A::MarkSeen(memory, game, IntroEvent::Welcome));
    LW_CHECK(!A::MarkSeen(memory, game, IntroEvent::Welcome)); // twice is one change
    const std::string text = A::SerializeIntroMemory(memory);
    const A::IntroMemory again = A::ParseIntroMemory(text);
    LW_CHECK(again == memory);
    LW_CHECK(Shown(again, game, NoFlags(), IntroEvent::Welcome));
    LW_CHECK(!Shown(again, game, NoFlags(), IntroEvent::Wet));
    // A legacy save's flags move into the file once.
    A::IntroMemory fresh;
    std::array<bool, A::kIntroEventCount> legacy{};
    legacy[static_cast<std::size_t>(IntroEvent::Welcome)] = true;
    const auto lid = A::LegacyGameId("Prisoner");
    LW_CHECK(A::MarkSeenBits(fresh, lid, A::BitsOf(legacy)));
    LW_CHECK(!A::MarkSeenBits(fresh, lid, A::BitsOf(legacy)));
    LW_CHECK(Shown(fresh, lid, NoFlags(), IntroEvent::Welcome));
}

LW_TEST(ConsertoR10C_Intro_FileReadsBadLinesAway)
{
    const auto m = A::ParseIntroMemory("# c\r\nrefused=1\r\ngame=zz seen=0x1\ngame=00000000000A seen=0x005\nnoise\ngame=0 seen=0x1\n");
    LW_CHECK(m.refused);
    LW_CHECK_EQ(m.seen.size(), std::size_t{ 1 });
    LW_CHECK_EQ(A::SeenBits(m, 0xA), std::uint32_t{ 5 });
    LW_CHECK(A::ParseIntroMemory("").seen.empty());
    LW_CHECK(!A::ParseIntroMemory("").refused);
}

LW_TEST(ConsertoR10C_Intro_RefusalDropsEveryEventInAnyGame)
{
    // Case 4: the refusal.
    A::IntroParams params;
    params.recusado = true;
    for (std::size_t i = 0; i < A::kIntroEventCount; ++i) {
        const auto d = A::DecideIntro(static_cast<IntroEvent>(i), false, params, Clear());
        LW_CHECK(d.verdict == A::IntroVerdict::Skip);
        LW_CHECK(d.reason == A::IntroReason::Refused);
    }
    LW_CHECK(A::ToString(A::IntroReason::Refused) == "refused");
    // It survives the file.
    A::IntroMemory memory;
    memory.refused = true;
    LW_CHECK(A::ParseIntroMemory(A::SerializeIntroMemory(memory)).refused);
}

LW_TEST(ConsertoR10C_Intro_McmResetBringsThisGameBackButTheBook)
{
    A::IntroMemory memory;
    const std::uint64_t game = A::NewGameId(555);
    const std::uint64_t other = A::NewGameId(666);
    A::MarkSeen(memory, game, IntroEvent::Book);
    A::MarkSeen(memory, game, IntroEvent::Welcome);
    A::MarkSeen(memory, game, IntroEvent::Cold);
    A::MarkSeen(memory, other, IntroEvent::Cold);
    LW_CHECK(A::ForgetSeen(memory, game));
    LW_CHECK(Shown(memory, game, NoFlags(), IntroEvent::Book));
    LW_CHECK(!Shown(memory, game, NoFlags(), IntroEvent::Welcome));
    LW_CHECK(!Shown(memory, game, NoFlags(), IntroEvent::Cold));
    LW_CHECK(Shown(memory, other, NoFlags(), IntroEvent::Cold)); // the other game keeps its own
    LW_CHECK(!A::ForgetSeen(memory, game));
}

// --- D344: the HUD and the menus, the bars' places ---

LW_TEST(ConsertoR10C_Hud_ConsoleAndAnyModMenuHide)
{
    LW_CHECK(A::MenuHidesHud("Console", 0));
    LW_CHECK(A::MenuHidesHud("InventoryMenu", 0));
    LW_CHECK(A::MenuHidesHud("Journal Menu", 0));
    // Another mod's menu, by what it does.
    LW_CHECK(A::MenuHidesHud("SomeModMenu", A::kMenuPausesGame));
    LW_CHECK(A::MenuHidesHud("SomeModMenu", A::kMenuUsesCursor));
    LW_CHECK(A::MenuHidesHud("SomeModMenu", A::kMenuModal));
    // An always-open overlay (another mod's HUD) does not.
    LW_CHECK(!A::MenuHidesHud("SomeModHud", A::kMenuAlwaysOpen | A::kMenuUsesCursor));
    LW_CHECK(!A::MenuHidesHud("SomeModHud", 0));
    LW_CHECK(!A::MenuHidesHud("HUD Menu", A::kMenuAlwaysOpen));
    LW_CHECK(!A::MenuHidesHud("Cursor Menu", A::kMenuUsesCursor));
}

LW_TEST(ConsertoR10C_Hud_BarsDefaultWhereTheyWere)
{
    const A::ThermometerParams p;
    const auto at = A::PlaceBars(p, 1920.0f, 1080.0f);
    LW_CHECK_NEAR(at.bar_x, 960.0f - 150.0f, 1e-3f);
    LW_CHECK_NEAR(at.bar_y, 40.0f, 1e-3f);
    LW_CHECK_NEAR(at.wet_x, at.bar_x, 1e-3f);
    LW_CHECK_NEAR(at.wet_y, 40.0f + 14.0f + 4.0f, 1e-3f);
}

LW_TEST(ConsertoR10C_Hud_BarsMoveAndStayOnScreen)
{
    A::ThermometerParams p;
    p.barra_x = 0.10f;
    p.barra_y = 900.0f;
    auto at = A::PlaceBars(p, 1920.0f, 1080.0f);
    LW_CHECK_NEAR(at.bar_x, 192.0f - 150.0f, 1e-3f);
    LW_CHECK_NEAR(at.wet_y, 900.0f + 18.0f, 1e-3f); // the wetness follows
    p.umidade_lugar = true;
    p.umidade_x = 0.90f;
    p.umidade_y = 100.0f;
    at = A::PlaceBars(p, 1920.0f, 1080.0f);
    LW_CHECK_NEAR(at.wet_x, 1728.0f - 150.0f, 1e-3f);
    LW_CHECK_NEAR(at.wet_y, 100.0f, 1e-3f);
    p.barra_x = 0.0f;
    p.barra_y = 5000.0f;
    at = A::PlaceBars(p, 1920.0f, 1080.0f);
    LW_CHECK_NEAR(at.bar_x, 0.0f, 1e-3f);
    LW_CHECK_NEAR(at.bar_y, 1080.0f - 14.0f, 1e-3f);
}

// --- D345: the drink lasts the clip ---

LW_TEST(ConsertoR10C_Drink_IdleStopWaitsForTheClip)
{
    const A::VisualParams v;
    LW_CHECK_NEAR(v.beber_idle_segundos, 5.7f, 1e-6f);
    LW_CHECK(v.beber_idle_segundos >= 5.67f); // idledrinkpotion.hkx, read in its header
}

// --- D346: no Alteration XP for a recast ---

LW_TEST(ConsertoR10C_Magic_RecastGivesNoXpWhileTheLineIsActive)
{
    M::ActiveMagic none;
    LW_CHECK(M::RecastGivesXp(none) == M::RecastXp{});
    M::ActiveMagic skin;
    skin.skin = M::MagicTier::Aprendiz;
    const auto xp = M::RecastGivesXp(skin);
    LW_CHECK(!xp.skin);
    LW_CHECK(xp.cooling);
    LW_CHECK(xp.ward);
    M::ActiveMagic all;
    all.skin = M::MagicTier::Novato;
    all.cooling = M::MagicTier::Adepto;
    all.ward = M::MagicTier::Novato;
    const auto off = M::RecastGivesXp(all);
    LW_CHECK(!off.skin && !off.cooling && !off.ward);
}

// --- D347: the rescue never takes you to a castle ---

LW_TEST(ConsertoR10C_Rescue_JarlsSeatIsLeftOut)
{
    const A::ConsequenceParams q;
    const auto wanted = A::SplitKeywordList(q.resgate_interiores);
    const auto left = A::SplitKeywordList(q.resgate_interiores_fora);
    // WinterholdJarlsLonghouseLocation 01EB7D, read in Skyrim.esm: house and castle both.
    const std::vector<std::string> jarl{ "LocTypeDwelling", "LocTypeHouse", "LocTypeCastle" };
    LW_CHECK_NEAR(A::RescueInteriorWeight(jarl, wanted, left, q), 0.0f, 1e-6f);
    // Inn over temple over house.
    const float inn = A::RescueInteriorWeight({ "LocTypeInn" }, wanted, left, q);
    const float temple = A::RescueInteriorWeight({ "LocTypeTemple" }, wanted, left, q);
    const float house = A::RescueInteriorWeight({ "LocTypeHouse", "LocTypeDwelling" }, wanted, left, q);
    LW_CHECK_NEAR(inn, 2.0f, 1e-6f);
    LW_CHECK_NEAR(temple, 1.5f, 1e-6f);
    LW_CHECK_NEAR(house, 1.0f, 1e-6f);
    LW_CHECK(inn > temple && temple > house);
    // A place with no wanted keyword, and a player house.
    LW_CHECK_NEAR(A::RescueInteriorWeight({ "LocTypeDwelling" }, wanted, left, q), 0.0f, 1e-6f);
    LW_CHECK_NEAR(A::RescueInteriorWeight({ "LocTypeHouse", "LocTypePlayerHouse" }, wanted, left, q), 0.0f, 1e-6f);
    // A bad weight is no weight.
    A::ConsequenceParams bad = q;
    bad.resgate_peso_templo = -1.0f;
    LW_CHECK_NEAR(A::RescueInteriorWeight({ "LocTypeTemple" }, wanted, left, bad), 0.0f, 1e-6f);
}

// --- D348: the Campfire in place of the kit ---

LW_TEST(ConsertoR10C_Wheel_CampfireFromTwoFirewoodOfTheGroup)
{
    const M::MapperParams p;
    M::MountRequest g;
    g.kits = { { kKitCampfire, 0, 3 } }; // kits in the pack make no slice
    auto slices = M::BuildWheel(g, p);
    LW_CHECK(slices.empty());
    g.firewood = { { 0, 1 }, { 2, 1 } }; // one on the player, one on a follower near
    slices = M::BuildWheel(g, p);
    LW_CHECK_EQ(slices.size(), std::size_t{ 1 });
    LW_CHECK(slices[0].option == M::MountOption::FirewoodFire);
    LW_CHECK(slices[0].Available());
    LW_CHECK_EQ(slices[0].firewood_needed, 2);
    LW_CHECK_EQ(slices[0].count, 2);
}

LW_TEST(ConsertoR10C_Wheel_KitInThePackComesBackAsItsMaterial)
{
    LW_CHECK_EQ(M::RefundCampfireKits(0).firewood, 0);
    LW_CHECK_EQ(M::RefundCampfireKits(-2).leather_strips, 0);
    const auto r = M::RefundCampfireKits(3);
    LW_CHECK_EQ(r.firewood, 3);
    LW_CHECK_EQ(r.leather_strips, 3);
}