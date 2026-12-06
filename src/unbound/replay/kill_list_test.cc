/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/kill_list.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/world.hpp"

// kill_list.hpp: killWeaponToken, formatKillLine and findKills over replays built record by
// record (a world key every 100 ms, match events as k_message).
namespace unbound::replay {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_s = 1'000 * k_ms;
constexpr std::int64_t k_step_ns = 100 * k_ms;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

// ---------------------------------------------------------------- killWeaponToken

TEST(KillWeaponTokenTest, AWeaponByteIsTheWeaponsName) {
    for (auto w : {weapon::WeaponType::k_railgun, weapon::WeaponType::k_disc_launcher_m,
                   weapon::WeaponType::k_chaingun_s}) {
        EXPECT_EQ(killWeaponToken(static_cast<std::uint8_t>(w)), weapon::name(w));
    }
}

TEST(KillWeaponTokenTest, EveryWeaponByteBelowTheCountIsItsName) {
    for (std::uint8_t b = 0; b < static_cast<std::uint8_t>(weapon::WeaponType::k_count); ++b) {
        EXPECT_EQ(killWeaponToken(b), weapon::name(static_cast<weapon::WeaponType>(b)));
    }
}

TEST(KillWeaponTokenTest, TheSpecialDetailsHaveTheirWords) {
    EXPECT_EQ(killWeaponToken(k_kill_detail_melee), "melee");
    EXPECT_EQ(killWeaponToken(k_kill_detail_environment), "environment");
    EXPECT_EQ(killWeaponToken(k_kill_detail_collision), "collision");
    EXPECT_EQ(killWeaponToken(k_kill_detail_crater), "crater");
}

TEST(KillWeaponTokenTest, TheWeaponCountAndAnyOtherByteAreUnknown) {
    EXPECT_EQ(killWeaponToken(static_cast<std::uint8_t>(weapon::WeaponType::k_count)), "unknown");
    EXPECT_EQ(killWeaponToken(254), "unknown");
    EXPECT_EQ(killWeaponToken(255), "unknown");
}

// ---------------------------------------------------------------- formatKillLine

TEST(FormatKillLineTest, AllValuesPresentGiveEveryFieldInOrder) {
    KillRecord k;
    k.time_ns = 12'345'678'901;
    k.killer = 3;
    k.victim = 4;
    k.detail = static_cast<std::uint8_t>(weapon::WeaponType::k_railgun);
    k.midair = true;
    k.flight_mm = 25'000;
    k.gap_mm = 4321.2;
    k.killer_mps = 12.34;
    k.victim_mps = 0.0;
    k.rel_mps = 7.06;
    EXPECT_EQ(formatKillLine(k), "kill time_ms=12345 killer=3 victim=4 weapon=" +
                                     std::string(weapon::name(weapon::WeaponType::k_railgun)) +
                                     " midair=yes flight_mm=25000 gap_mm=4321 killer_mps=12.3 "
                                     "victim_mps=0.0 rel_mps=7.1");
}

TEST(FormatKillLineTest, AbsentValuesPrintADash) {
    KillRecord k;
    k.time_ns = 2 * k_s;
    k.killer = 1;
    k.victim = 2;
    k.detail = k_kill_detail_environment;
    EXPECT_EQ(formatKillLine(k),
              "kill time_ms=2000 killer=1 victim=2 weapon=environment midair=no flight_mm=0 "
              "gap_mm=- killer_mps=- victim_mps=- rel_mps=-");
}

TEST(FormatKillLineTest, MillisecondsTruncateTowardZero) {
    KillRecord k;
    k.time_ns = 1'999'999;
    std::string const line = formatKillLine(k);
    EXPECT_EQ(line.rfind("kill time_ms=1 ", 0), 0u) << line;
}

TEST(FormatKillLineTest, TheGapRoundsToWholeMillimetresAsLround) {
    for (double g : {1234.5, 1234.4999, 0.5, 999.6}) {
        KillRecord k;
        k.gap_mm = g;
        std::string const line = formatKillLine(k);
        std::string const want = " gap_mm=" + std::to_string(std::lround(g)) + " ";
        EXPECT_NE(line.find(want), std::string::npos) << line << " want" << want;
    }
}

TEST(FormatKillLineTest, MidairIsYesOrNo) {
    KillRecord k;
    k.midair = false;
    EXPECT_NE(formatKillLine(k).find(" midair=no "), std::string::npos);
    k.midair = true;
    EXPECT_NE(formatKillLine(k).find(" midair=yes "), std::string::npos);
}

TEST(FormatKillLineTest, HasNoTrailingNewline) {
    KillRecord k;
    std::string const line = formatKillLine(k);
    ASSERT_FALSE(line.empty());
    EXPECT_EQ(line.find('\n'), std::string::npos);
}

// ---------------------------------------------------------------- findKills

constexpr std::uint64_t k_killer = 1;
constexpr std::uint64_t k_victim = 2;

ExactSpeed speedMm(std::int64_t v) { return v * mm / s; }

PlayerState placed(std::uint64_t id, std::int64_t x, std::int64_t y, std::int64_t z,
                   std::int64_t vx, std::int64_t vy, std::int64_t vz) {
    PlayerState p = makeAgent(0.0, 0.0, id);
    p.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(x), exactLengthFromMm(y), exactLengthFromMm(z)};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity = Vec3<ExactSpeed>{speedMm(vx), speedMm(vy), speedMm(vz)};
    return p;
}

// The agents of the "A" worlds: 5 m apart, killer at 5 m/s, victim at 12 m/s.
std::vector<PlayerState> sceneA() {
    return {placed(k_killer, 0, 0, 1000, 3000, 0, 4000),
            placed(k_victim, 3000, 0, 5000, 0, 0, -12'000)};
}
// The agents of the "B" worlds: different positions and velocities.
std::vector<PlayerState> sceneB() {
    return {placed(k_killer, 20'000, 0, 1000, 0, 0, 0), placed(k_victim, 0, 0, 1000, 30'000, 0, 0)};
}

// A replay under construction: a world key every 100 ms over [first, last] whose agents
// `agents_at(t)` gives, and k_message match events.
struct Scene {
    std::function<std::vector<PlayerState>(std::int64_t)> agents_at = [](std::int64_t) {
        return sceneA();
    };
    std::int64_t first_ns = 0;
    std::int64_t last_ns = 10 * k_s;
    std::vector<std::pair<std::int64_t, std::vector<std::byte>>> messages;

    void matchEvent(std::int64_t t, MatchEventData const& e) {
        messages.emplace_back(t, encodeMatchEvent(e));
    }
    void kill(std::int64_t t, std::uint64_t killer, std::uint64_t victim, std::uint8_t detail = 0,
              bool midair = false, std::int32_t distance_mm = 0) {
        MatchEventData e;
        e.kind = MatchEventKind::k_kill;
        e.subject_agent = victim;
        e.other_agent = killer;
        e.detail = detail;
        e.value = midair ? k_kill_value_midair : 0;
        e.distance_mm = distance_mm;
        matchEvent(t, e);
    }

    std::vector<KillRecord> kills() const {
        std::vector<Record> records;
        for (std::int64_t t = first_ns; t <= last_ns; t += k_step_ns) {
            WorldState w;
            w.tick = tickFromNanos(t);
            w.agents = agents_at(t);
            records.push_back(Record{
                RecordKind::k_world_key, at(t),
                serializeWorldState(w, SnapshotSections::k_full | SnapshotSections::k_loadouts)});
        }
        for (auto const& [t, bytes] : messages) {
            records.push_back(Record{RecordKind::k_message, at(t), bytes});
        }
        std::stable_sort(records.begin(), records.end(),
                         [](Record const& a, Record const& b) { return a.time < b.time; });
        std::vector<std::byte> file =
            encodeHeader(Header{Role::k_server, Fidelity::k_high, "flat", 0});
        for (Record const& r : records) {
            std::vector<std::byte> const one = encodeRecord(r);
            file.insert(file.end(), one.begin(), one.end());
        }
        ReplayReader reader(decodeReplay(file));
        return findKills(reader);
    }
};

// The expected A-world readings.
constexpr double k_gap_a = 5000.0;  // |(3000, 0, 4000)|
constexpr double k_killer_mps_a = 5.0;
constexpr double k_victim_mps_a = 12.0;
double relMpsA() { return std::hypot(-3000.0, 0.0, -16'000.0) / 1000.0; }

void expectSceneA(KillRecord const& k) {
    ASSERT_TRUE(k.gap_mm.has_value());
    ASSERT_TRUE(k.killer_mps.has_value());
    ASSERT_TRUE(k.victim_mps.has_value());
    ASSERT_TRUE(k.rel_mps.has_value());
    EXPECT_NEAR(*k.gap_mm, k_gap_a, 1e-6);
    EXPECT_NEAR(*k.killer_mps, k_killer_mps_a, 1e-9);
    EXPECT_NEAR(*k.victim_mps, k_victim_mps_a, 1e-9);
    EXPECT_NEAR(*k.rel_mps, relMpsA(), 1e-9);
}

TEST(FindKillsTest, AFileWithoutKillsGivesAnEmptyList) { EXPECT_TRUE(Scene{}.kills().empty()); }

TEST(FindKillsTest, AKillCarriesItsEventFields) {
    Scene s;
    auto const rail = static_cast<std::uint8_t>(weapon::WeaponType::k_railgun);
    s.kill(3 * k_s, k_killer, k_victim, rail, true, 25'000);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].time_ns, 3 * k_s);
    EXPECT_EQ(all[0].killer, k_killer);
    EXPECT_EQ(all[0].victim, k_victim);
    EXPECT_EQ(all[0].detail, rail);
    EXPECT_TRUE(all[0].midair);
    EXPECT_EQ(all[0].flight_mm, 25'000);
}

TEST(FindKillsTest, ANonMidairKillIsNotMidair) {
    Scene s;
    s.kill(3 * k_s, k_killer, k_victim);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_FALSE(all[0].midair);
    EXPECT_EQ(all[0].flight_mm, 0);
}

TEST(FindKillsTest, GapAndSpeedsComeFromTheWorldOneHundredMillisecondsBefore) {
    Scene s;
    std::int64_t const kill_ns = 2 * k_s;
    // Only the world 100 ms before the kill holds the A agents.
    s.agents_at = [&](std::int64_t t) { return t == kill_ns - k_step_ns ? sceneA() : sceneB(); };
    s.kill(kill_ns, k_killer, k_victim);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    expectSceneA(all[0]);
}

TEST(FindKillsTest, AKillWhoseKillerLeftTheWorldHasNoGapOrSpeeds) {
    Scene s;
    s.agents_at = [](std::int64_t) {
        return std::vector<PlayerState>{placed(k_victim, 0, 0, 1000, 0, 0, 0)};
    };
    s.kill(3 * k_s, k_killer, k_victim);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].killer, k_killer);
    EXPECT_FALSE(all[0].gap_mm.has_value());
    EXPECT_FALSE(all[0].killer_mps.has_value());
    EXPECT_FALSE(all[0].victim_mps.has_value());
    EXPECT_FALSE(all[0].rel_mps.has_value());
}

TEST(FindKillsTest, AKillWhoseVictimIsNotInTheWorldHasNoGapOrSpeeds) {
    Scene s;
    s.agents_at = [](std::int64_t) {
        return std::vector<PlayerState>{placed(k_killer, 0, 0, 1000, 0, 0, 0)};
    };
    s.kill(3 * k_s, k_killer, k_victim);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_FALSE(all[0].gap_mm.has_value());
    EXPECT_FALSE(all[0].killer_mps.has_value());
    EXPECT_FALSE(all[0].victim_mps.has_value());
    EXPECT_FALSE(all[0].rel_mps.has_value());
}

TEST(FindKillsTest, ASelfKillIsListedWithGapAndRelativeSpeedZero) {
    Scene s;
    s.kill(3 * k_s, k_killer, k_killer, k_kill_detail_crater);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].killer, all[0].victim);
    ASSERT_TRUE(all[0].gap_mm.has_value());
    ASSERT_TRUE(all[0].rel_mps.has_value());
    EXPECT_DOUBLE_EQ(*all[0].gap_mm, 0.0);
    EXPECT_DOUBLE_EQ(*all[0].rel_mps, 0.0);
    ASSERT_TRUE(all[0].killer_mps.has_value());
    ASSERT_TRUE(all[0].victim_mps.has_value());
    EXPECT_DOUBLE_EQ(*all[0].killer_mps, *all[0].victim_mps);
}

TEST(FindKillsTest, AKillInTheFirstHundredMillisecondsReadsTheWorldAtTheStart) {
    Scene s;
    s.first_ns = 400 * k_ms;
    s.agents_at = [&](std::int64_t t) { return t == s.first_ns ? sceneA() : sceneB(); };
    s.kill(s.first_ns + (50 * k_ms), k_killer, k_victim);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    expectSceneA(all[0]);
}

TEST(FindKillsTest, AKillAtTheVeryStartIsListedAndReadsTheWorldAtTheStart) {
    // The header reads one-shots over [start, end]: a kill stamped at start is included.
    Scene s;
    s.first_ns = 400 * k_ms;
    s.agents_at = [&](std::int64_t t) { return t == s.first_ns ? sceneA() : sceneB(); };
    s.kill(s.first_ns, k_killer, k_victim);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].time_ns, s.first_ns);
    expectSceneA(all[0]);
}

TEST(FindKillsTest, AKillAtTheVeryEndIsListed) {
    Scene s;
    s.kill(s.last_ns, k_killer, k_victim);
    EXPECT_EQ(s.kills().size(), 1u);
}

TEST(FindKillsTest, ANonKillMatchEventIsIgnored) {
    Scene s;
    MatchEventData capture;
    capture.kind = MatchEventKind::k_flag_captured;
    capture.subject_agent = k_killer;
    capture.winner_team = 1;
    s.matchEvent(2 * k_s, capture);
    s.kill(3 * k_s, k_killer, k_victim);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].time_ns, 3 * k_s);
}

TEST(FindKillsTest, KillsKeepFileOrderSelfKillsIncluded) {
    Scene s;
    s.kill(1 * k_s, k_killer, k_victim);
    s.kill(4 * k_s, k_victim, k_victim);
    s.kill(4 * k_s, k_victim, k_killer);
    s.kill(7 * k_s, k_killer, 9);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 4u);
    EXPECT_EQ(all[0].time_ns, 1 * k_s);
    EXPECT_EQ(all[1].victim, k_victim);
    EXPECT_EQ(all[1].killer, k_victim);
    EXPECT_EQ(all[2].victim, k_killer);
    EXPECT_EQ(all[3].victim, 9u);
}

TEST(FindKillsTest, EachKillsLineFormatsFromItsRecord) {
    Scene s;
    s.kill(3 * k_s, k_killer, k_victim, k_kill_detail_melee);
    std::vector<KillRecord> const all = s.kills();
    ASSERT_EQ(all.size(), 1u);
    std::string const line = formatKillLine(all[0]);
    EXPECT_EQ(line.rfind("kill time_ms=3000 killer=1 victim=2 weapon=melee midair=no ", 0), 0u)
        << line;
}

}  // namespace
}  // namespace unbound::replay
