/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// excessStepMm, SoakTally and formatSoakCounts of tests/loopback/soak_monitor.hpp against their
// contracts, on hand-built SessionViews and a hand-advanced steady clock.

#include "tests/loopback/soak_monitor.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::loopback {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr std::int64_t k_ns_per_s = 1'000'000'000;

/// \brief Whole mm one tick moves at `v_mm_s`; the test only uses speeds where this is exact.
constexpr std::int64_t stepMm(std::int64_t v_mm_s) {
    return v_mm_s * k_physics_tick_ns / k_ns_per_s;
}

static_assert(10'000 * k_physics_tick_ns % k_ns_per_s == 0, "10 m/s must move whole mm per tick");

/// \brief A state at (x, y) mm moving `vx` mm/s along x, whose step is velocity * tick plus
///   (ex, ey) mm.
PlayerState makeState(std::uint64_t id, std::int64_t x, std::int64_t y, std::int64_t vx,
                      std::int64_t ex = 0, std::int64_t ey = 0) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = Vec3Point<ExactLength>{x * mm, y * mm, 0 * mm};
    std::int64_t const sx = vx == 0 ? 0 : stepMm(vx);
    p.live.body.prev_position = Vec3Point<ExactLength>{(x - sx - ex) * mm, (y - ey) * mm, 0 * mm};
    p.live.body.velocity = Vec3<ExactSpeed>{vx * mm / s, 0 * mm / s, 0 * mm / s};
    return p;
}

/// \brief A remote standing still at `x` while reporting speed `vx` (the stall shape).
PlayerState stuckRemote(std::uint64_t id, std::int64_t x, std::int64_t vx, bool hold = false) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = Vec3Point<ExactLength>{x * mm, 0 * mm, 0 * mm};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity = Vec3<ExactSpeed>{vx * mm / s, 0 * mm / s, 0 * mm / s};
    if (hold) {
        p.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
    }
    return p;
}

PlayerState held(PlayerState p) {
    p.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
    return p;
}

SessionView makeView(std::int64_t tick, bool has_body, PlayerState ego,
                     std::vector<PlayerState> others = {}) {
    SessionView v;
    v.local.world_tick = tickFromNanos(tick * k_physics_tick_ns);
    v.local.has_body = has_body;
    v.local.state = ego;
    v.others = std::make_shared<std::vector<PlayerState> const>(std::move(others));
    return v;
}

SessionView bodiless(std::int64_t tick, std::vector<PlayerState> others = {}) {
    return makeView(tick, false, PlayerState{}, std::move(others));
}

bool startsWith(std::string const& s, std::string const& prefix) { return s.rfind(prefix, 0) == 0; }

// ---- excessStepMm ----

TEST(ExcessStepMm, StillDefaultStateIsZero) { EXPECT_EQ(excessStepMm(PlayerState{}), 0); }

TEST(ExcessStepMm, StepEqualToVelocityTimesOneTickIsZero) {
    EXPECT_EQ(excessStepMm(makeState(1, 5000, 0, 10'000)), 0);
}

TEST(ExcessStepMm, ExtraStepAlongXIsItsLength) {
    EXPECT_EQ(excessStepMm(makeState(1, 5000, 0, 10'000, 2000)), 2000);
}

TEST(ExcessStepMm, ExtraStepOverTwoAxesIsEuclidean) {
    EXPECT_EQ(excessStepMm(makeState(1, 5000, 0, 10'000, 180, 240)), 300);
}

// ---- SoakTally ----

TEST(SoakTally, FirstCallCountsOneTickAndNothingElse) {
    SoakTally tally;
    tally.add(makeView(7, true, makeState(0, 0, 0, 0, 500), {makeState(1, 0, 0, 0, 500)}),
              Clock::time_point{});
    SoakCounts const& c = tally.counts();
    EXPECT_EQ(c.ticks_seen, 1);
    EXPECT_EQ(c.pairs, 0);
    EXPECT_EQ(c.ego_excess.samples, 0);
    EXPECT_EQ(c.remote_excess.samples, 0);
    EXPECT_EQ(c.first_tick_ns, 7 * k_physics_tick_ns);
    EXPECT_EQ(c.last_tick_ns, c.first_tick_ns);
    EXPECT_EQ(c.wall_ns, 0);
    EXPECT_TRUE(tally.log().empty());
}

TEST(SoakTally, SameTickTwiceChangesNothing) {
    SoakTally tally;
    Clock::time_point const t0{};
    tally.add(bodiless(0), t0);
    tally.add(makeView(1, true, makeState(0, 0, 0, 0, 500), {makeState(1, 0, 0, 0, 500)}),
              t0 + milliseconds(10));
    SoakCounts const before = tally.counts();
    std::size_t const log_before = tally.log().size();
    tally.add(makeView(1, true, makeState(0, 0, 0, 0, 900), {makeState(1, 0, 0, 0, 900)}),
              t0 + milliseconds(900));
    SoakCounts const& after = tally.counts();
    EXPECT_EQ(after.ticks_seen, before.ticks_seen);
    EXPECT_EQ(after.pairs, before.pairs);
    EXPECT_EQ(after.ego_excess.samples, before.ego_excess.samples);
    EXPECT_EQ(after.remote_excess.samples, before.remote_excess.samples);
    EXPECT_EQ(after.freezes, before.freezes);
    EXPECT_EQ(after.longest_gap_ms, before.longest_gap_ms);
    EXPECT_EQ(after.wall_ns, before.wall_ns);
    EXPECT_EQ(tally.log().size(), log_before);
}

TEST(SoakTally, OneTickAdvancesCountPairsAndWallTime) {
    SoakTally tally;
    Clock::time_point const t0{};
    for (std::int64_t t = 0; t <= 3; ++t) {
        tally.add(bodiless(t), t0 + milliseconds(10 * t));
    }
    SoakCounts const& c = tally.counts();
    EXPECT_EQ(c.pairs, 3);
    EXPECT_EQ(c.ticks_seen, 4);
    EXPECT_EQ(c.missed_ticks, 0);
    EXPECT_EQ(c.last_tick_ns, 3 * k_physics_tick_ns);
    EXPECT_EQ(c.wall_ns, 30'000'000);
    EXPECT_EQ(c.freezes, 0);
}

TEST(SoakTally, EgoSampledOnlyWithBodyAndUnheld) {
    SoakTally tally;
    Clock::time_point const t0{};
    PlayerState const ego = makeState(0, 0, 0, 0);
    tally.add(makeView(0, true, ego), t0);
    tally.add(makeView(1, false, ego), t0 + milliseconds(10));
    EXPECT_EQ(tally.counts().ego_excess.samples, 0);
    tally.add(makeView(2, true, held(ego)), t0 + milliseconds(20));
    EXPECT_EQ(tally.counts().ego_excess.samples, 0);
    tally.add(makeView(3, true, ego), t0 + milliseconds(30));
    EXPECT_EQ(tally.counts().ego_excess.samples, 1);
}

TEST(SoakTally, EveryUnheldRemoteSampledEachNewTick) {
    SoakTally tally;
    Clock::time_point const t0{};
    auto const others = [] {
        return std::vector<PlayerState>{makeState(1, 0, 0, 0), makeState(2, 900, 0, 0),
                                        held(makeState(3, 1800, 0, 0))};
    };
    tally.add(bodiless(0, others()), t0);
    tally.add(bodiless(1, others()), t0 + milliseconds(10));
    tally.add(bodiless(1, others()), t0 + milliseconds(15));  // same tick: no sample
    tally.add(bodiless(2, others()), t0 + milliseconds(20));
    EXPECT_EQ(tally.counts().remote_excess.samples, 4);
}

TEST(SoakTally, ThreeTickAdvanceCountsTwoMissedAndNoPair) {
    SoakTally tally;
    Clock::time_point const t0{};
    tally.add(bodiless(0), t0);
    tally.add(bodiless(1), t0 + milliseconds(10));
    tally.add(bodiless(4), t0 + milliseconds(20));
    EXPECT_EQ(tally.counts().missed_ticks, 2);
    EXPECT_EQ(tally.counts().pairs, 1);
    EXPECT_EQ(tally.counts().ticks_seen, 3);
}

TEST(SoakTally, LowerTickCountsARestart) {
    SoakTally tally;
    Clock::time_point const t0{};
    tally.add(bodiless(50), t0);
    tally.add(bodiless(51), t0 + milliseconds(10));
    tally.add(bodiless(3), t0 + milliseconds(20));
    EXPECT_EQ(tally.counts().restarts, 1);
    EXPECT_EQ(tally.counts().pairs, 1);
    EXPECT_EQ(tally.counts().missed_ticks, 0);
    // The restarted view is recorded: the next tick is a pair again.
    tally.add(bodiless(4), t0 + milliseconds(30));
    EXPECT_EQ(tally.counts().pairs, 2);
}

TEST(SoakTally, GapAtFreezeBoundIsNotAFreeze) {
    SoakTally tally;
    Clock::time_point const t0{};
    tally.add(bodiless(0), t0);
    tally.add(bodiless(1), t0 + milliseconds(10));
    tally.add(bodiless(2), t0 + milliseconds(10 + 250));
    EXPECT_EQ(tally.counts().freezes, 0);
    EXPECT_EQ(tally.counts().longest_gap_ms, 250);
    EXPECT_TRUE(tally.log().empty());
}

TEST(SoakTally, GapAboveFreezeBoundIsAFreezeAndLongestGapIsTheLarger) {
    SoakTally tally;
    Clock::time_point const t0{};
    tally.add(bodiless(0), t0);
    tally.add(bodiless(1), t0 + milliseconds(10));
    tally.add(bodiless(2), t0 + milliseconds(10 + 251));
    tally.add(bodiless(3), t0 + milliseconds(10 + 251 + 120));
    EXPECT_EQ(tally.counts().freezes, 1);
    EXPECT_EQ(tally.counts().longest_gap_ms, 251);
    ASSERT_EQ(tally.log().size(), 1U);
    EXPECT_TRUE(startsWith(tally.log()[0], "FREEZE"));
}

/// \brief Feeds tick 0, then `stuck` pairs of a remote standing still at speed `vx`, then one
///   pair in which it moves.
SoakTally runStall(int stuck, std::int64_t vx, bool hold = false) {
    SoakTally tally;
    Clock::time_point const t0{};
    std::int64_t t = 0;
    for (; t <= stuck; ++t) {
        tally.add(bodiless(t, {stuckRemote(9, 1000, vx, hold)}), t0 + milliseconds(10 * t));
    }
    tally.add(bodiless(t, {stuckRemote(9, 1500, vx, hold)}), t0 + milliseconds(10 * t));
    return tally;
}

TEST(SoakTally, TenStalledPairsThenMovingCountOneStall) {
    SoakTally const tally = runStall(10, 2001);
    EXPECT_EQ(tally.counts().remote_stalls, 1);
    EXPECT_EQ(tally.counts().longest_remote_stall_ticks, 10);
    bool stall_line = false;
    for (auto const& line : tally.log()) {
        stall_line = stall_line || startsWith(line, "STALL");
    }
    EXPECT_TRUE(stall_line);
}

TEST(SoakTally, NineStalledPairsAreNotAStall) {
    SoakTally const tally = runStall(9, 2001);
    EXPECT_EQ(tally.counts().remote_stalls, 0);
    EXPECT_EQ(tally.counts().longest_remote_stall_ticks, 9);
}

TEST(SoakTally, SpeedAtStallBoundNeverStalls) {
    SoakTally const tally = runStall(20, 2000);
    EXPECT_EQ(tally.counts().remote_stalls, 0);
    EXPECT_EQ(tally.counts().longest_remote_stall_ticks, 0);
}

TEST(SoakTally, HeldRemoteIsNeitherSampledNorStalled) {
    SoakTally const tally = runStall(12, 2001, true);
    EXPECT_EQ(tally.counts().remote_stalls, 0);
    EXPECT_EQ(tally.counts().longest_remote_stall_ticks, 0);
    EXPECT_EQ(tally.counts().remote_excess.samples, 0);
}

TEST(SoakTally, MultiTickAdvanceClearsAStallRun) {
    SoakTally tally;
    Clock::time_point const t0{};
    std::int64_t ms = 0;
    auto feed = [&](std::int64_t tick, std::int64_t x) {
        ms += 10;
        tally.add(bodiless(tick, {stuckRemote(9, x, 2001)}), t0 + milliseconds(ms));
    };
    for (std::int64_t t = 0; t <= 6; ++t) {
        feed(t, 1000);  // 6 stalled pairs
    }
    for (std::int64_t t = 9; t <= 15; ++t) {
        feed(t, 1000);  // a three-tick advance, then 6 stalled pairs
    }
    feed(16, 1500);
    EXPECT_EQ(tally.counts().missed_ticks, 2);
    EXPECT_EQ(tally.counts().remote_stalls, 0);
    // The cleared run of 6 is dropped uncounted; the run of 6 after the advance ends counted.
    EXPECT_EQ(tally.counts().longest_remote_stall_ticks, 6);
}

TEST(SoakTally, RemoteMissingFromNewViewLosesItsRunUncounted) {
    SoakTally tally;
    Clock::time_point const t0{};
    std::int64_t t = 0;
    for (; t <= 12; ++t) {
        tally.add(bodiless(t, {stuckRemote(9, 1000, 2001)}), t0 + milliseconds(10 * t));
    }
    tally.add(bodiless(t), t0 + milliseconds(10 * t));
    EXPECT_EQ(tally.counts().remote_stalls, 0);
    EXPECT_EQ(tally.counts().longest_remote_stall_ticks, 0);
}

TEST(SoakTally, RestartDropsAStallRunUncounted) {
    SoakTally tally;
    Clock::time_point const t0{};
    std::int64_t t = 0;
    for (; t <= 12; ++t) {
        tally.add(bodiless(100 + t, {stuckRemote(9, 1000, 2001)}), t0 + milliseconds(10 * t));
    }
    tally.add(bodiless(1, {stuckRemote(9, 1500, 2001)}), t0 + milliseconds(10 * t));
    tally.add(bodiless(2, {stuckRemote(9, 2000, 2001)}), t0 + milliseconds(10 * (t + 1)));
    EXPECT_EQ(tally.counts().restarts, 1);
    EXPECT_EQ(tally.counts().remote_stalls, 0);
    EXPECT_EQ(tally.counts().longest_remote_stall_ticks, 0);
}

TEST(SoakTally, FirstCallStartsTheGapClock) {
    SoakTally tally;
    Clock::time_point const t0{};
    tally.add(bodiless(0), t0);
    tally.add(bodiless(1), t0 + milliseconds(251));
    EXPECT_EQ(tally.counts().freezes, 1);
    EXPECT_EQ(tally.counts().longest_gap_ms, 251);
}

TEST(SoakTally, HistogramValueAtEdgeIsNotOverIt) {
    SoakTally tally;
    Clock::time_point const t0{};
    std::int64_t const edge = k_step_buckets[0];
    tally.add(makeView(0, true, makeState(0, 0, 0, 0)), t0);
    tally.add(makeView(1, true, makeState(0, 0, 0, 0, edge)), t0 + milliseconds(10));
    EXPECT_EQ(tally.counts().ego_excess.over[0], 0);
    EXPECT_EQ(tally.counts().ego_excess.max_mm, edge);
    tally.add(makeView(2, true, makeState(0, 0, 0, 0, edge + 1)), t0 + milliseconds(20));
    EXPECT_EQ(tally.counts().ego_excess.over[0], 1);
    EXPECT_EQ(tally.counts().ego_excess.max_mm, edge + 1);
    EXPECT_EQ(tally.counts().ego_excess.samples, 2);
}

TEST(SoakTally, ExcessAboveLogBoundAddsOneLineAtBoundNone) {
    SoakBounds bounds;
    bounds.log_mm = 100;
    SoakTally tally(bounds);
    Clock::time_point const t0{};
    tally.add(makeView(0, true, makeState(0, 0, 0, 0)), t0);
    tally.add(makeView(1, true, makeState(0, 0, 0, 0, bounds.log_mm)), t0 + milliseconds(10));
    EXPECT_TRUE(tally.log().empty());
    tally.add(makeView(2, true, makeState(0, 0, 0, 0, bounds.log_mm + 1)), t0 + milliseconds(20));
    ASSERT_EQ(tally.log().size(), 1U);
    EXPECT_TRUE(startsWith(tally.log()[0], "EXCESS"));
}

TEST(SoakTally, LogKeepsAtMostMaxLines) {
    SoakBounds bounds;
    bounds.log_mm = 100;
    bounds.max_log_lines = 2;
    SoakTally tally(bounds);
    Clock::time_point const t0{};
    tally.add(makeView(0, true, makeState(0, 0, 0, 0)), t0);
    for (std::int64_t t = 1; t <= 5; ++t) {
        tally.add(makeView(t, true, makeState(0, 0, 0, 0, 500)), t0 + milliseconds(10 * t));
    }
    EXPECT_EQ(tally.counts().ego_excess.samples, 5);
    EXPECT_EQ(tally.log().size(), 2U);
}

// ---- formatSoakCounts ----

TEST(FormatSoakCounts, StartsWithLabel) {
    EXPECT_TRUE(startsWith(formatSoakCounts("join-lossy", SoakCounts{}), "SOAK join-lossy "));
}

TEST(FormatSoakCounts, HoldsEveryKeyOnce) {
    std::string const line = formatSoakCounts("x", SoakCounts{});
    for (char const* key : {"ticks_per_s=", "ticks=", "pairs=", "missed=", "restarts=",
                            "ego_max_mm=", "ego_over300=", "remote_max_mm=", "remote_over300=",
                            "remote_over100=", "stalls=", "freezes=", "longest_gap_ms="}) {
        std::string const k = std::string(" ") + key;
        auto const first = line.find(k);
        EXPECT_NE(first, std::string::npos) << key;
        EXPECT_EQ(line.find(k, first + 1), std::string::npos) << key;
    }
    EXPECT_NE(line.back(), '\n');
}

TEST(FormatSoakCounts, TicksPerSecondFromTickSpanOverWallTime) {
    SoakCounts c;
    c.first_tick_ns = 5 * k_physics_tick_ns;
    c.last_tick_ns = c.first_tick_ns + 1000 * k_physics_tick_ns;
    c.wall_ns = 10 * k_ns_per_s;
    EXPECT_NE(formatSoakCounts("x", c).find("ticks_per_s=100.00 "), std::string::npos);
}

TEST(FormatSoakCounts, TicksPerSecondIsZeroWithoutWallTime) {
    SoakCounts c;
    c.last_tick_ns = 1000 * k_physics_tick_ns;
    EXPECT_NE(formatSoakCounts("x", c).find("ticks_per_s=0.00 "), std::string::npos);
}

}  // namespace
}  // namespace unbound::loopback
