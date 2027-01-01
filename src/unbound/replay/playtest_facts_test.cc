/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/playtest_facts.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"

// playtest_facts.hpp: agentName, findPlaytestFacts, jsonQuoted and formatPlaytestFacts over
// replays built record by record (a world key every 50 ms, rosters, match events and game events
// as k_message).
namespace unbound::replay {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_s = 1'000 * k_ms;
constexpr std::int64_t k_step_ns = 50 * k_ms;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

std::size_t fireIndex(weapon::WeaponType w) { return static_cast<std::size_t>(w); }

// A replay under construction: a world key every 50 ms over [first, last] with the agents of
// `agents_at(t)` and the flags of `flags_at(t)`, and k_message datagrams.
struct Scene {
    std::function<std::vector<PlayerState>(std::int64_t)> agents_at = [](std::int64_t) {
        return std::vector<PlayerState>{makeAgent(0.0, 1000.0, 1), makeAgent(4000.0, 1000.0, 2)};
    };
    std::function<std::vector<FlagState>(std::int64_t)> flags_at = [](std::int64_t) {
        return std::vector<FlagState>{};
    };
    std::int64_t first_ns = 0;
    std::int64_t last_ns = 10 * k_s;
    std::vector<std::pair<std::int64_t, std::vector<std::byte>>> messages;

    void raw(std::int64_t t, std::vector<std::byte> bytes) {
        messages.emplace_back(t, std::move(bytes));
    }
    void matchEvent(std::int64_t t, MatchEventData const& e) { raw(t, encodeMatchEvent(e)); }
    void roster(std::int64_t t, std::vector<std::pair<std::uint64_t, std::string>> const& rows) {
        std::vector<AgentIdentity> ids;
        for (auto const& [id, name] : rows) {
            AgentIdentity a;
            a.agent_id = id;
            a.name = name;
            ids.push_back(a);
        }
        raw(t, encodeRoster(ids));
    }
    void kill(std::int64_t t, std::uint64_t killer, std::uint64_t victim, std::uint8_t detail,
              std::int32_t value = 0, std::int32_t distance_mm = 0) {
        MatchEventData e;
        e.kind = MatchEventKind::k_kill;
        e.subject_agent = victim;
        e.other_agent = killer;
        e.detail = detail;
        e.value = value;
        e.distance_mm = distance_mm;
        matchEvent(t, e);
    }
    void flagEvent(std::int64_t t, MatchEventKind kind, std::uint64_t subject, std::uint8_t team,
                   std::uint8_t detail, std::int32_t value = 0,
                   std::int32_t zone_index = k_flag_no_zone) {
        MatchEventData e;
        e.kind = kind;
        e.subject_agent = subject;
        e.winner_team = team;
        e.detail = detail;
        e.value = value;
        e.zone_index = zone_index;
        matchEvent(t, e);
    }
    void gameEvent(std::int64_t t, NetEventKind kind, weapon::WeaponType w) {
        NetGameEvent e;
        e.kind = kind;
        e.tick = tickFromNanos(t);
        e.owner = 1;
        e.projectile_id = 7;
        e.weapon = w;
        raw(t, encodeGameEvents({e}));
    }

    std::vector<std::byte> file() const {
        std::vector<Record> records;
        for (std::int64_t t = first_ns; t <= last_ns; t += k_step_ns) {
            WorldState w;
            w.tick = tickFromNanos(t);
            w.agents = agents_at(t);
            w.flags = flags_at(t);
            records.push_back(Record{
                RecordKind::k_world_key, at(t),
                serializeWorldState(w, SnapshotSections::k_full | SnapshotSections::k_loadouts)});
        }
        for (auto const& [t, bytes] : messages) {
            records.push_back(Record{RecordKind::k_message, at(t), bytes});
        }
        std::stable_sort(records.begin(), records.end(),
                         [](Record const& a, Record const& b) { return a.time < b.time; });
        std::vector<std::byte> out =
            encodeHeader(Header{Role::k_server, Fidelity::k_high, "flat", 0});
        for (Record const& r : records) {
            std::vector<std::byte> const one = encodeRecord(r);
            out.insert(out.end(), one.begin(), one.end());
        }
        return out;
    }
    PlaytestFacts facts() const {
        ReplayReader reader(decodeReplay(file()));
        return findPlaytestFacts(reader);
    }
};

FlagState flagOf(std::uint8_t team, FlagPhase phase) {
    FlagState f;
    f.spawn.team_id = team;
    f.live.phase = phase;
    return f;
}

// ---------------------------------------------------------------- agentName

TEST(AgentNameTest, AnIdInTheRosterIsItsName) {
    Scene s;
    s.roster(1 * k_s, {{1, "ada"}, {2, "bo"}});
    ReplayReader reader(decodeReplay(s.file()));
    EXPECT_EQ(agentName(reader, at(2 * k_s), 1), "ada");
    EXPECT_EQ(agentName(reader, at(2 * k_s), 2), "bo");
}

TEST(AgentNameTest, AnIdNotInTheRosterIsHashId) {
    Scene s;
    s.roster(1 * k_s, {{1, "ada"}});
    ReplayReader reader(decodeReplay(s.file()));
    EXPECT_EQ(agentName(reader, at(2 * k_s), 17), "#17");
}

TEST(AgentNameTest, NoRosterBeforeTheTimeIsHashId) {
    Scene s;
    s.roster(5 * k_s, {{1, "ada"}});
    ReplayReader reader(decodeReplay(s.file()));
    EXPECT_EQ(agentName(reader, at(2 * k_s), 1), "#1");
}

TEST(AgentNameTest, AnUndecodableRosterIsHashId) {
    Scene s;
    std::vector<std::byte> cut = encodeRoster({AgentIdentity{1, "ada"}, AgentIdentity{2, "bo"}});
    cut.resize(cut.size() - 3);
    s.raw(1 * k_s, cut);
    ReplayReader reader(decodeReplay(s.file()));
    EXPECT_EQ(agentName(reader, at(2 * k_s), 1), "#1");
}

TEST(AgentNameTest, ARosterChangeGivesTheNameValidAtEachTime) {
    Scene s;
    s.roster(1 * k_s, {{1, "ada"}});
    s.roster(4 * k_s, {{1, "cy"}});
    ReplayReader reader(decodeReplay(s.file()));
    EXPECT_EQ(agentName(reader, at(2 * k_s), 1), "ada");
    EXPECT_EQ(agentName(reader, at(5 * k_s), 1), "cy");
}

// ---------------------------------------------------------------- findPlaytestFacts: kills

TEST(FindPlaytestFactsTest, AFileWithoutMessagesGivesEmptyListsAndZeroFires) {
    Scene s;
    s.agents_at = [](std::int64_t) { return std::vector<PlayerState>{}; };
    PlaytestFacts const f = s.facts();
    EXPECT_TRUE(f.kills.empty());
    EXPECT_TRUE(f.spawns.empty());
    EXPECT_TRUE(f.grabs.empty());
    EXPECT_TRUE(f.passes.empty());
    for (std::int64_t n : f.fires) EXPECT_EQ(n, 0);
}

TEST(FindPlaytestFactsTest, AKillByAnotherAgentIsOneKillFactWithNamesAndWeaponFamily) {
    Scene s;
    s.roster(1 * k_s, {{1, "ada"}, {2, "bo"}});
    auto const disc = weapon::WeaponType::k_disc_launcher_m;
    s.kill((3 * k_s) + 1'999'999, 1, 2, static_cast<std::uint8_t>(disc));
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.kills.size(), 1u);
    EXPECT_EQ(f.kills[0].time_ms, 3001);  // ns / 1'000'000 truncated
    EXPECT_EQ(f.kills[0].killer, "ada");
    EXPECT_EQ(f.kills[0].victim, "bo");
    EXPECT_EQ(f.kills[0].family, weapon::describe(disc).family);
    EXPECT_EQ(f.kills[0].family, "disc_launcher");
}

TEST(FindPlaytestFactsTest, ASelfKillGivesNoKillFact) {
    Scene s;
    s.kill(3 * k_s, 2, 2, k_kill_detail_crater);
    s.kill(4 * k_s, 1, 1, k_kill_detail_environment);
    EXPECT_TRUE(s.facts().kills.empty());
}

TEST(FindPlaytestFactsTest, ANonWeaponDetailGivesItsKillWeaponToken) {
    Scene s;
    s.kill(3 * k_s, 1, 2, k_kill_detail_collision);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.kills.size(), 1u);
    EXPECT_EQ(f.kills[0].family, "collision");
}

TEST(FindPlaytestFactsTest, MidairIsTrueOnlyForTheMidairValueAndFlightIsCopied) {
    Scene s;
    auto const rail = static_cast<std::uint8_t>(weapon::WeaponType::k_railgun);
    s.kill(1 * k_s, 1, 2, rail, k_kill_value_midair, 25'000);
    s.kill(2 * k_s, 1, 2, rail, 0, 12'345);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.kills.size(), 2u);
    EXPECT_TRUE(f.kills[0].midair);
    EXPECT_EQ(f.kills[0].flight_mm, 25'000);
    EXPECT_FALSE(f.kills[1].midair);
    EXPECT_EQ(f.kills[1].flight_mm, 12'345);
}

TEST(FindPlaytestFactsTest, KillsKeepFileOrderAndUnnamedAgentsAreHashIds) {
    Scene s;
    s.kill(1 * k_s, 1, 2, k_kill_detail_melee);
    s.kill(2 * k_s, 2, 9, k_kill_detail_melee);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.kills.size(), 2u);
    EXPECT_EQ(f.kills[0].time_ms, 1000);
    EXPECT_EQ(f.kills[0].killer, "#1");
    EXPECT_EQ(f.kills[1].killer, "#2");
    EXPECT_EQ(f.kills[1].victim, "#9");
}

TEST(FindPlaytestFactsTest, NamesComeFromTheRosterAtTheMessageTime) {
    Scene s;
    s.roster(1 * k_s, {{1, "ada"}, {2, "bo"}});
    s.kill(2 * k_s, 1, 2, k_kill_detail_melee);
    s.roster(3 * k_s, {{1, "cy"}, {2, "bo"}});
    s.kill(4 * k_s, 1, 2, k_kill_detail_melee);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.kills.size(), 2u);
    EXPECT_EQ(f.kills[0].killer, "ada");
    EXPECT_EQ(f.kills[1].killer, "cy");
}

TEST(FindPlaytestFactsTest, UndecodableOneShotsAreSkippedWithoutThrowing) {
    Scene s;
    MatchEventData e;
    e.kind = MatchEventKind::k_kill;
    e.subject_agent = 2;
    e.other_agent = 1;
    std::vector<std::byte> cut = encodeMatchEvent(e);
    cut.resize(2);
    s.raw(1 * k_s, cut);
    std::vector<std::byte> events =
        encodeGameEvents({NetGameEvent{.weapon = weapon::WeaponType::k_railgun}});
    events.resize(events.size() - 1);
    s.raw(2 * k_s, events);
    s.kill(3 * k_s, 1, 2, k_kill_detail_melee);
    PlaytestFacts f;
    ASSERT_NO_THROW(f = s.facts());
    ASSERT_EQ(f.kills.size(), 1u);
    EXPECT_EQ(f.kills[0].time_ms, 3000);
}

// ---------------------------------------------------------------- findPlaytestFacts: grabs

TEST(FindPlaytestFactsTest, AStandGrabIsOneGrabFactWithItsSpeed) {
    Scene s;
    s.roster(1 * k_s, {{1, "ada"}});
    s.flagEvent(2 * k_s, MatchEventKind::k_flag_taken, 1, 2, 0, 64'100);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.grabs.size(), 1u);
    EXPECT_EQ(f.grabs[0], (GrabFact{2000, "ada", 64'100}));
}

TEST(FindPlaytestFactsTest, GroundPickupsAndCatchesAreNoGrabs) {
    Scene s;
    s.flagEvent(2 * k_s, MatchEventKind::k_flag_taken, 1, 2, 1, 30'000);
    s.flagEvent(3 * k_s, MatchEventKind::k_flag_taken, 1, 2, 2, 30'000);
    EXPECT_TRUE(s.facts().grabs.empty());
}

TEST(FindPlaytestFactsTest, GrabsKeepFileOrder) {
    Scene s;
    s.flagEvent(2 * k_s, MatchEventKind::k_flag_taken, 1, 2, 0, 500);
    s.flagEvent(3 * k_s, MatchEventKind::k_flag_taken, 2, 1, 0, 900);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.grabs.size(), 2u);
    EXPECT_EQ(f.grabs[0].speed_mm_s, 500);
    EXPECT_EQ(f.grabs[1].speed_mm_s, 900);
}

// ---------------------------------------------------------------- findPlaytestFacts: passes

constexpr std::int64_t k_throw_ns = 2 * k_s;
constexpr std::int64_t k_catch_ns = k_throw_ns + (8 * k_pass_sample_ms * k_ms);

// Team 1's flag: flying over [k_throw_ns, k_catch_ns), carried otherwise, except at `odd_ns`
// where it has `odd`.
std::function<std::vector<FlagState>(std::int64_t)> flyingBetween(
    std::int64_t from, std::int64_t to, std::int64_t odd_ns = -1,
    FlagPhase odd = FlagPhase::k_dropped) {
    return [=](std::int64_t t) {
        FlagPhase p = (t >= from && t < to) ? FlagPhase::k_flying : FlagPhase::k_carried;
        if (t == odd_ns) p = odd;
        return std::vector<FlagState>{flagOf(1, p)};
    };
}

void throwAndCatch(Scene& s, std::uint64_t thrower, std::uint64_t catcher, std::uint8_t team,
                   std::int64_t throw_ns, std::int64_t catch_ns) {
    s.flagEvent(throw_ns, MatchEventKind::k_flag_dropped, thrower, team, 1);
    s.flagEvent(catch_ns, MatchEventKind::k_flag_taken, catcher, team, 2);
}

TEST(FindPlaytestFactsTest, AThrowCaughtByAnotherWhileFlyingIsOnePass) {
    Scene s;
    s.roster(1 * k_s, {{1, "ada"}, {2, "bo"}});
    s.flags_at = flyingBetween(k_throw_ns, k_catch_ns);
    throwAndCatch(s, 1, 2, 1, k_throw_ns, k_catch_ns);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.passes.size(), 1u);
    EXPECT_EQ(f.passes[0], (PassFact{k_throw_ns / k_ms, k_catch_ns / k_ms, "ada", "bo"}));
}

TEST(FindPlaytestFactsTest, AFlagDroppedInOneSampleBetweenIsNoPass) {
    Scene s;
    s.flags_at = flyingBetween(k_throw_ns, k_catch_ns, k_throw_ns + (3 * k_pass_sample_ms * k_ms),
                               FlagPhase::k_dropped);
    throwAndCatch(s, 1, 2, 1, k_throw_ns, k_catch_ns);
    EXPECT_TRUE(s.facts().passes.empty());
}

TEST(FindPlaytestFactsTest, ASampleWithoutAFlagOfTheTeamIsNoPass) {
    Scene s;
    s.flags_at = [](std::int64_t t) {
        return std::vector<FlagState>{flagOf(
            2, (t >= k_throw_ns && t < k_catch_ns) ? FlagPhase::k_flying : FlagPhase::k_carried)};
    };
    throwAndCatch(s, 1, 2, 1, k_throw_ns, k_catch_ns);
    EXPECT_TRUE(s.facts().passes.empty());
}

TEST(FindPlaytestFactsTest, ACatchByTheThrowerIsNoPass) {
    Scene s;
    s.flags_at = flyingBetween(k_throw_ns, k_catch_ns);
    throwAndCatch(s, 1, 1, 1, k_throw_ns, k_catch_ns);
    EXPECT_TRUE(s.facts().passes.empty());
}

TEST(FindPlaytestFactsTest, ACatchWithoutAnEarlierThrowIsNoPass) {
    Scene s;
    s.flags_at = flyingBetween(k_throw_ns, k_catch_ns);
    s.flagEvent(k_catch_ns, MatchEventKind::k_flag_taken, 2, 1, 2);
    EXPECT_TRUE(s.facts().passes.empty());
}

TEST(FindPlaytestFactsTest, AThrowOfAnotherTeamDoesNotPairWithTheCatch) {
    Scene s;
    s.flags_at = flyingBetween(k_throw_ns, k_catch_ns);
    s.flagEvent(k_throw_ns, MatchEventKind::k_flag_dropped, 1, 2, 1);
    s.flagEvent(k_catch_ns, MatchEventKind::k_flag_taken, 2, 1, 2);
    EXPECT_TRUE(s.facts().passes.empty());
}

TEST(FindPlaytestFactsTest, AReturnOrAPlainDropBetweenThrowAndCatchClearsTheThrow) {
    std::int64_t const mid = k_throw_ns + (2 * k_pass_sample_ms * k_ms);
    for (int which = 0; which < 3; ++which) {
        SCOPED_TRACE(which);
        Scene s;
        s.flags_at = flyingBetween(k_throw_ns, k_catch_ns);
        throwAndCatch(s, 1, 2, 1, k_throw_ns, k_catch_ns);
        if (which == 0) s.flagEvent(mid, MatchEventKind::k_flag_returned, 3, 1, 0);
        if (which == 1) s.flagEvent(mid, MatchEventKind::k_flag_dropped, 3, 1, 0);
        if (which == 2) s.flagEvent(mid, MatchEventKind::k_flag_captured, 3, 1, 0);
        EXPECT_TRUE(s.facts().passes.empty());
    }
}

TEST(FindPlaytestFactsTest, ACatchClearsTheThrowSoASecondCatchIsNoPass) {
    Scene s;
    s.flags_at = flyingBetween(k_throw_ns, k_catch_ns + k_s);
    throwAndCatch(s, 1, 2, 1, k_throw_ns, k_catch_ns);
    s.flagEvent(k_catch_ns + (k_s / 2), MatchEventKind::k_flag_taken, 3, 1, 2);
    EXPECT_EQ(s.facts().passes.size(), 1u);
}

TEST(FindPlaytestFactsTest, ThrowsOfTwoTeamsPendingAtOncePairWithTheirOwnCatches) {
    Scene s;
    s.roster(1 * k_s, {{1, "a1"}, {2, "a2"}, {3, "b1"}, {4, "b2"}});
    std::int64_t const throw1 = k_throw_ns;
    std::int64_t const throw2 = k_throw_ns + (2 * k_pass_sample_ms * k_ms);
    std::int64_t const catch2 = k_throw_ns + (5 * k_pass_sample_ms * k_ms);
    std::int64_t const catch1 = k_throw_ns + (8 * k_pass_sample_ms * k_ms);
    s.flags_at = [=](std::int64_t t) {
        return std::vector<FlagState>{
            flagOf(1, (t >= throw1 && t < catch1) ? FlagPhase::k_flying : FlagPhase::k_carried),
            flagOf(2, (t >= throw2 && t < catch2) ? FlagPhase::k_flying : FlagPhase::k_carried)};
    };
    s.flagEvent(throw1, MatchEventKind::k_flag_dropped, 1, 1, 1);
    s.flagEvent(throw2, MatchEventKind::k_flag_dropped, 3, 2, 1);
    s.flagEvent(catch2, MatchEventKind::k_flag_taken, 4, 2, 2);
    s.flagEvent(catch1, MatchEventKind::k_flag_taken, 2, 1, 2);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.passes.size(), 2u);
    // Catch order.
    EXPECT_EQ(f.passes[0], (PassFact{throw2 / k_ms, catch2 / k_ms, "b1", "b2"}));
    EXPECT_EQ(f.passes[1], (PassFact{throw1 / k_ms, catch1 / k_ms, "a1", "a2"}));
}

TEST(FindPlaytestFactsTest, ACatchTooSoonForASampleIsAPass) {
    Scene s;
    // Never flying in any world: with no sample the flight is not checked.
    s.flags_at = [](std::int64_t) {
        return std::vector<FlagState>{flagOf(1, FlagPhase::k_carried)};
    };
    std::int64_t const catch_ns = k_throw_ns + ((2 * k_pass_sample_ms - 10) * k_ms);
    throwAndCatch(s, 1, 2, 1, k_throw_ns, catch_ns);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.passes.size(), 1u);
    EXPECT_EQ(f.passes[0].catch_ms, catch_ns / k_ms);
}

// ---------------------------------------------------------------- findPlaytestFacts: zone flags

// The flag of zone 0, owned by `owner`.
FlagState zoneFlagOf(std::uint8_t owner, FlagPhase phase) {
    FlagState f = flagOf(0, phase);
    f.spawn.zone_index = 0;
    f.live.owner_team = owner;
    return f;
}

FlagPhase flyingFromThrowToCatch(std::int64_t t) {
    return t >= k_throw_ns && t < k_catch_ns ? FlagPhase::k_flying : FlagPhase::k_carried;
}

TEST(FindPlaytestFactsTest, EventsOfAZoneFlagOfTheSameTeamBetweenThrowAndCatchLeaveThePass) {
    struct Case {
        MatchEventKind kind;
        std::uint8_t detail;
    };
    std::int64_t const mid = k_throw_ns + (2 * k_pass_sample_ms * k_ms);
    for (Case const c :
         {Case{MatchEventKind::k_flag_taken, 0}, Case{MatchEventKind::k_flag_taken, 1},
          Case{MatchEventKind::k_flag_taken, 2}, Case{MatchEventKind::k_flag_dropped, 0},
          Case{MatchEventKind::k_flag_dropped, 1}, Case{MatchEventKind::k_flag_returned, 0},
          Case{MatchEventKind::k_flag_captured, 0}}) {
        SCOPED_TRACE(::testing::Message()
                     << "kind " << static_cast<int>(c.kind) << " detail " << int{c.detail});
        Scene s;
        s.flags_at = [](std::int64_t t) {
            return std::vector<FlagState>{zoneFlagOf(1, FlagPhase::k_carried),
                                          flagOf(1, flyingFromThrowToCatch(t))};
        };
        throwAndCatch(s, 1, 2, 1, k_throw_ns, k_catch_ns);
        s.flagEvent(mid, c.kind, 3, 1, c.detail, 0, 0);
        PlaytestFacts const f = s.facts();
        ASSERT_EQ(f.passes.size(), 1u);
        EXPECT_EQ(f.passes[0], (PassFact{k_throw_ns / k_ms, k_catch_ns / k_ms, "#1", "#2"}));
    }
}

TEST(FindPlaytestFactsTest, AThrownAndCaughtZoneFlagIsNoPass) {
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}}) {
        SCOPED_TRACE(int{owner});
        Scene s;
        // The owner's own flag flies too, so the samples alone would not refuse the pass.
        s.flags_at = [owner](std::int64_t t) {
            return std::vector<FlagState>{zoneFlagOf(owner, flyingFromThrowToCatch(t)),
                                          flagOf(owner, flyingFromThrowToCatch(t))};
        };
        s.flagEvent(k_throw_ns, MatchEventKind::k_flag_dropped, 1, owner, 1, 0, 0);
        s.flagEvent(k_catch_ns, MatchEventKind::k_flag_taken, 2, owner, 2, 0, 0);
        EXPECT_TRUE(s.facts().passes.empty());
    }
}

TEST(FindPlaytestFactsTest, AZoneFlagsThrowOrCatchDoesNotPairWithATeamFlags) {
    for (bool const zone_thrown : {true, false}) {
        SCOPED_TRACE(zone_thrown ? "zone flag thrown" : "zone flag caught");
        Scene s;
        s.flags_at = flyingBetween(k_throw_ns, k_catch_ns);
        s.flagEvent(k_throw_ns, MatchEventKind::k_flag_dropped, 1, 1, 1, 0,
                    zone_thrown ? 0 : k_flag_no_zone);
        s.flagEvent(k_catch_ns, MatchEventKind::k_flag_taken, 2, 1, 2, 0,
                    zone_thrown ? k_flag_no_zone : 0);
        EXPECT_TRUE(s.facts().passes.empty());
    }
}

TEST(FindPlaytestFactsTest, AZoneFlagsStandGrabCountsAsAGrab) {
    Scene s;
    s.flagEvent(2 * k_s, MatchEventKind::k_flag_taken, 1, 2, 0, 64'100, 0);
    s.flagEvent(3 * k_s, MatchEventKind::k_flag_taken, 2, 2, 1, 500, 0);
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.grabs.size(), 1u) << "a ground pickup is none";
    EXPECT_EQ(f.grabs[0], (GrabFact{2000, "#1", 64'100}));
}

// The MERC flag and a zone's flag share spawn.team_id 0.
TEST(FindPlaytestFactsTest, AMercFlagsPassIsJudgedByTheMercFlagWithAZoneFlagListedFirst) {
    struct Case {
        char const* name;
        bool zone_flies;
        bool merc_flies;
        std::size_t passes;
    };
    for (Case const c : {Case{"only the MERC flag flies", false, true, 1},
                         Case{"only the zone flag flies", true, false, 0}}) {
        SCOPED_TRACE(c.name);
        Scene s;
        s.flags_at = [c](std::int64_t t) {
            FlagPhase const flying = flyingFromThrowToCatch(t);
            return std::vector<FlagState>{zoneFlagOf(0, c.zone_flies ? flying : FlagPhase::k_home),
                                          flagOf(0, c.merc_flies ? flying : FlagPhase::k_dropped)};
        };
        throwAndCatch(s, 1, 2, 0, k_throw_ns, k_catch_ns);
        EXPECT_EQ(s.facts().passes.size(), c.passes);
    }
}

TEST(FindPlaytestFactsTest, AZoneFlagIsNotTheFlagOfASampleWithoutOne) {
    Scene s;
    s.flags_at = [](std::int64_t t) {
        return std::vector<FlagState>{zoneFlagOf(0, flyingFromThrowToCatch(t))};
    };
    throwAndCatch(s, 1, 2, 0, k_throw_ns, k_catch_ns);
    EXPECT_TRUE(s.facts().passes.empty());
}

// ---------------------------------------------------------------- findPlaytestFacts: fires

TEST(FindPlaytestFactsTest, EveryFireEventCountsForItsWeapon) {
    Scene s;
    auto const cg = weapon::WeaponType::k_chaingun_m;
    for (int i = 0; i < 5; ++i) s.gameEvent((2 * k_s) + (i * k_ms), NetEventKind::k_fire, cg);
    s.gameEvent(3 * k_s, NetEventKind::k_fire, weapon::WeaponType::k_railgun);
    PlaytestFacts const f = s.facts();
    EXPECT_EQ(f.fires[fireIndex(cg)], 5);
    EXPECT_EQ(f.fires[fireIndex(weapon::WeaponType::k_railgun)], 1);
    EXPECT_EQ(f.fires[fireIndex(weapon::WeaponType::k_chaingun_s)], 0);
}

TEST(FindPlaytestFactsTest, SeveralFiresInOneMessageEachCount) {
    Scene s;
    auto const cg = weapon::WeaponType::k_chaingun_l;
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.weapon = cg;
    s.raw(2 * k_s, encodeGameEvents({e, e, e}));
    EXPECT_EQ(s.facts().fires[fireIndex(cg)], 3);
}

TEST(FindPlaytestFactsTest, ExplosionAndBounceEventsAddNoFires) {
    Scene s;
    auto const disc = weapon::WeaponType::k_disc_launcher_m;
    s.gameEvent(2 * k_s, NetEventKind::k_explosion, disc);
    s.gameEvent(3 * k_s, NetEventKind::k_bounce, disc);
    for (std::int64_t n : s.facts().fires) EXPECT_EQ(n, 0);
}

TEST(FindPlaytestFactsTest, OneShotsAtTheVeryStartAndEndAreRead) {
    Scene s;
    s.first_ns = 400 * k_ms;
    auto const cg = weapon::WeaponType::k_chaingun_m;
    s.gameEvent(s.first_ns, NetEventKind::k_fire, cg);
    s.gameEvent(s.last_ns, NetEventKind::k_fire, cg);
    s.kill(s.first_ns, 1, 2, k_kill_detail_melee);
    PlaytestFacts const f = s.facts();
    EXPECT_EQ(f.fires[fireIndex(cg)], 2);
    EXPECT_EQ(f.kills.size(), 1u);
}

TEST(FindPlaytestFactsTest, OneShotsOutsideTheWorldRangeAreNotRead) {
    Scene s;
    s.first_ns = 400 * k_ms;
    s.last_ns = 5 * k_s;
    auto const cg = weapon::WeaponType::k_chaingun_m;
    s.gameEvent(s.first_ns - k_ms, NetEventKind::k_fire, cg);
    s.gameEvent(s.last_ns + k_ms, NetEventKind::k_fire, cg);
    EXPECT_EQ(s.facts().fires[fireIndex(cg)], 0);
}

// ---------------------------------------------------------------- findPlaytestFacts: spawns

TEST(FindPlaytestFactsTest, AnAgentPresentThroughoutIsOneSpawnAtTheFirstSample) {
    Scene s;
    s.first_ns = 400 * k_ms;
    s.roster(0, {{1, "ada"}});
    s.agents_at = [](std::int64_t) {
        return std::vector<PlayerState>{makeAgent(0.0, 1000.0, 1, suit::SuitType::k_heavy)};
    };
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.spawns.size(), 1u);
    EXPECT_EQ(f.spawns[0], (SpawnFact{400, "ada", suit::SuitType::k_heavy}));
}

TEST(FindPlaytestFactsTest, AnAgentAbsentForOneSampleSpawnsAgainWithItsNewSuit) {
    Scene s;
    std::int64_t const gone = 3 * k_s;
    s.agents_at = [=](std::int64_t t) {
        std::vector<PlayerState> v{makeAgent(0.0, 1000.0, 2, suit::SuitType::k_medium)};
        if (t < gone) v.push_back(makeAgent(4000.0, 1000.0, 1, suit::SuitType::k_light));
        if (t > gone) v.push_back(makeAgent(4000.0, 1000.0, 1, suit::SuitType::k_heavy));
        return v;
    };
    PlaytestFacts const f = s.facts();
    std::vector<SpawnFact> ones;
    for (SpawnFact const& sp : f.spawns) {
        if (sp.agent == "#1") ones.push_back(sp);
    }
    ASSERT_EQ(ones.size(), 2u);
    EXPECT_EQ(ones[0].time_ms, 0);
    EXPECT_EQ(ones[0].suit, suit::SuitType::k_light);
    EXPECT_EQ(ones[1].time_ms, (gone / k_ms) + k_spawn_sample_ms);
    EXPECT_EQ(ones[1].suit, suit::SuitType::k_heavy);
    // The agent that never leaves spawns once.
    EXPECT_EQ(std::count_if(f.spawns.begin(), f.spawns.end(),
                            [](SpawnFact const& sp) { return sp.agent == "#2"; }),
              1);
}

TEST(FindPlaytestFactsTest, SpawnsAreInTimeThenWorldAgentOrder) {
    Scene s;
    std::int64_t const later = 2 * k_s;
    s.agents_at = [=](std::int64_t t) {
        std::vector<PlayerState> v{makeAgent(0.0, 1000.0, 5), makeAgent(0.0, 1000.0, 3)};
        if (t >= later) v.push_back(makeAgent(0.0, 1000.0, 4));
        return v;
    };
    PlaytestFacts const f = s.facts();
    ASSERT_EQ(f.spawns.size(), 3u);
    EXPECT_EQ(f.spawns[0].agent, "#5");
    EXPECT_EQ(f.spawns[1].agent, "#3");
    EXPECT_EQ(f.spawns[2].agent, "#4");
    EXPECT_EQ(f.spawns[2].time_ms, later / k_ms);
}

// ---------------------------------------------------------------- jsonQuoted

TEST(JsonQuotedTest, PlainTextIsQuoted) { EXPECT_EQ(jsonQuoted("ada 7"), "\"ada 7\""); }

TEST(JsonQuotedTest, QuoteAndBackslashAreEscaped) {
    EXPECT_EQ(jsonQuoted("a\"b\\c"), "\"a\\\"b\\\\c\"");
}

TEST(JsonQuotedTest, ControlBytesAreLowercaseUnicodeEscapes) {
    EXPECT_EQ(jsonQuoted(std::string_view("\x01", 1)), "\"\\u0001\"");
    EXPECT_EQ(jsonQuoted("\x1f\n"), "\"\\u001f\\u000a\"");
    EXPECT_EQ(jsonQuoted(std::string_view("\0", 1)), "\"\\u0000\"");
}

TEST(JsonQuotedTest, MultibyteUtf8IsVerbatim) {
    EXPECT_EQ(jsonQuoted("J\xc3\xbcrgen\xe2\x82\xac"), "\"J\xc3\xbcrgen\xe2\x82\xac\"");
}

TEST(JsonQuotedTest, EmptyIsTwoQuotes) { EXPECT_EQ(jsonQuoted(""), "\"\""); }

// ---------------------------------------------------------------- formatPlaytestFacts

TEST(FormatPlaytestFactsTest, EmptyFactsGiveNoLines) {
    EXPECT_TRUE(formatPlaytestFacts(PlaytestFacts{}).empty());
}

TEST(FormatPlaytestFactsTest, OneLineOfEachKindInKindOrderAndExactShape) {
    PlaytestFacts f;
    f.fires[fireIndex(weapon::WeaponType::k_chaingun_m)] = 19'151;
    f.passes.push_back(PassFact{100, 2350, "a\"b", "c"});
    f.grabs.push_back(GrabFact{42, "bo", 64'100});
    f.spawns.push_back(SpawnFact{0, "ada", suit::SuitType::k_medium});
    f.kills.push_back(KillFact{3001, "ada", "bo", "disc_launcher", true, 25'000});
    std::string const cg_name(weapon::name(weapon::WeaponType::k_chaingun_m));
    std::string const cg_family(weapon::describe(weapon::WeaponType::k_chaingun_m).family);
    std::vector<std::string> const want = {
        R"({"fact":"kill","time_ms":3001,"killer":"ada","victim":"bo","family":"disc_launcher",)"
        R"("midair":true,"flight_mm":25000})",
        R"({"fact":"spawn","time_ms":0,"agent":"ada","suit":")" +
            std::string(suit::name(suit::SuitType::k_medium)) + "\"}",
        R"({"fact":"grab","time_ms":42,"agent":"bo","speed_mm_s":64100})",
        R"({"fact":"pass","throw_ms":100,"catch_ms":2350,"thrower":"a\"b","catcher":"c"})",
        R"({"fact":"fires","weapon":")" + cg_name + R"(","family":")" + cg_family +
            R"(","count":19151})",
    };
    EXPECT_EQ(formatPlaytestFacts(f), want);
}

TEST(FormatPlaytestFactsTest, MidairFalseAndNegativeIntegersInDecimal) {
    PlaytestFacts f;
    f.kills.push_back(KillFact{-5, "x", "y", "collision", false, 0});
    std::vector<std::string> const lines = formatPlaytestFacts(f);
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_EQ(lines[0],
              R"({"fact":"kill","time_ms":-5,"killer":"x","victim":"y","family":"collision",)"
              R"("midair":false,"flight_mm":0})");
}

TEST(FormatPlaytestFactsTest, WeaponsWithoutFiresPrintNoLineAndTheRestFollowWeaponOrder) {
    PlaytestFacts f;
    f.fires[fireIndex(weapon::WeaponType::k_chaingun_l)] = 2;
    f.fires[fireIndex(weapon::WeaponType::k_chaingun_s)] = 1;
    std::vector<std::string> const lines = formatPlaytestFacts(f);
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_NE(lines[0].find(std::string(weapon::name(weapon::WeaponType::k_chaingun_s))),
              std::string::npos);
    EXPECT_NE(lines[1].find(std::string(weapon::name(weapon::WeaponType::k_chaingun_l))),
              std::string::npos);
}

TEST(FormatPlaytestFactsTest, EachListKeepsItsOrderAndLinesHaveNoNewline) {
    PlaytestFacts f;
    f.grabs.push_back(GrabFact{9, "z", 1});
    f.grabs.push_back(GrabFact{1, "a", 2});
    std::vector<std::string> const lines = formatPlaytestFacts(f);
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(lines[0], R"({"fact":"grab","time_ms":9,"agent":"z","speed_mm_s":1})");
    EXPECT_EQ(lines[1], R"({"fact":"grab","time_ms":1,"agent":"a","speed_mm_s":2})");
}

TEST(FormatPlaytestFactsTest, NamesAreJsonQuoted) {
    PlaytestFacts f;
    f.grabs.push_back(GrabFact{0, std::string("a\x01", 2), 1});
    std::vector<std::string> const lines = formatPlaytestFacts(f);
    ASSERT_EQ(lines.size(), 1u);
    EXPECT_NE(lines[0].find("\"agent\":" + jsonQuoted(std::string("a\x01", 2))), std::string::npos);
}

}  // namespace
}  // namespace unbound::replay
