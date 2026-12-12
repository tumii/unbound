/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/snapshot_intake.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using S = SnapshotSections;
using Datagrams = std::vector<std::vector<std::byte>>;

constexpr S k_lean = S::k_agents_only | S::k_deployables;
constexpr S k_bits = k_lean | S::k_per_viewer | S::k_expiry_ticks;
constexpr std::uint64_t k_owner = 2;

std::int64_t tickNs(WorldState const& w) { return toNanos(w.tick); }

SnapshotRecords recordsOf(WorldState const& w) {
    return snapshotRecords(w, k_bits, nullptr, k_owner);
}

/// \brief Four agents stepped from tick 0, the worlds at ticks 10, 15 and 20.
std::map<int, WorldState> steppedFour() {
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::uint64_t id = 1; id <= 4; ++id) {
        w.agents.push_back(makeAgent(1500.0 * static_cast<double>(id), 3000.0, id));
    }
    std::map<int, WorldState> out;
    for (int t = 1; t <= 20; ++t) {
        WorldInput in;
        for (std::size_t i = 0; i < w.agents.size(); ++i) {
            in.agent_inputs.push_back(i % 2 == 0 ? egoInput(t) : botInput(t));
        }
        w = stepWorld(w, in, map);
        if (t % 5 == 0) out[t] = w;
    }
    return out;
}

/// \brief `target` as k_snapshot_part datagrams against `base` (none: SnapshotRecords{}).
Datagrams partsOf(WorldState const* base, WorldState const& target, std::size_t limit) {
    RecordDeltaMemo memo;
    std::vector<std::vector<std::byte>> const deltas =
        encodeRecordDeltaParts(base ? recordsOf(*base) : SnapshotRecords{}, recordsOf(target),
                               AgentEntryCoding::k_fields, memo, limit);
    Datagrams out;
    for (std::size_t i = 0; i < deltas.size(); ++i) {
        SnapshotPartHeader h;
        h.tick_ns = tickNs(target);
        if (base) h.base_tick_ns = tickNs(*base);
        h.actions_received = 5;
        h.index = static_cast<std::uint8_t>(i);
        h.count = static_cast<std::uint8_t>(deltas.size());
        out.push_back(encodeSnapshotPart(h, deltas[i]));
    }
    return out;
}

/// \brief A one-agent world at test tick `tick`.
WorldState tinyAt(int tick) {
    WorldState w;
    w.tick = tickFromNanos(static_cast<std::int64_t>(tick) * k_test_tick_ns);
    w.agents.push_back(makeAgent(100.0 + tick, 5000.0, 1));
    return w;
}

void expectViewed(std::optional<ReceivedSnapshot> const& got, WorldState const& want,
                  bool complete) {
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(got->world.tick, want.tick);
    EXPECT_EQ(got->complete, complete);
    if (complete) {
        EXPECT_EQ(serializeWorldState(got->world, k_lean),
                  serializeWorldState(viewedBy(want, k_owner), k_lean));
    }
}

using Ticks = std::vector<std::int64_t>;

// A limit of one byte gives a frame part 0 and one part per agent, so a tick has several parts.
constexpr std::size_t k_one_per_agent = 1;

TEST(SnapshotIntakeTest, PartsInAnyOrderGivePartialThenCompleteAndAreRememberedOnce) {
    std::map<int, WorldState> const w = steppedFour();
    WorldState const& t = w.at(10);
    Datagrams const parts = partsOf(nullptr, t, k_one_per_agent);
    ASSERT_GE(parts.size(), 3U);
    std::vector<std::size_t> const orders[] = {{0, 1, 2, 3, 4}, {3, 0, 4, 2, 1}};
    for (std::vector<std::size_t> const& order : orders) {
        ASSERT_EQ(order.size(), parts.size());
        SnapshotIntake intake;
        bool seen_zero = false;
        for (std::size_t n = 0; n < order.size(); ++n) {
            SCOPED_TRACE(n);
            intake.add(parts[order[n]]);
            seen_zero = seen_zero || order[n] == 0;
            bool const last = n + 1 == order.size();
            std::optional<ReceivedSnapshot> const got = intake.takeNewest(tickNs(t) - 1);
            if (seen_zero) {
                expectViewed(got, t, last);
            } else {
                EXPECT_FALSE(got.has_value()) << "no part 0 yet";
            }
            EXPECT_FALSE(intake.takeNewest(tickNs(t)).has_value());
            EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(t)}) << "takeNewest keeps the parts";
            if (!last) EXPECT_EQ(intake.rememberComplete(), Ticks{});
        }
        std::size_t const before = intake.baselines().size();
        EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(t)});
        EXPECT_EQ(intake.heldTicks(), Ticks{});
        EXPECT_EQ(intake.baselines().size(), before + 1);
    }
}

TEST(SnapshotIntakeTest, WithoutPartZeroTakeNewestIsNulloptAndKeepsTheTick) {
    std::map<int, WorldState> const w = steppedFour();
    Datagrams const parts = partsOf(nullptr, w.at(10), k_one_per_agent);
    SnapshotIntake intake;
    for (std::size_t i = 1; i < parts.size(); ++i) intake.add(parts[i]);
    EXPECT_FALSE(intake.takeNewest(0).has_value());
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(w.at(10))});
    intake.add(parts[0]);
    expectViewed(intake.takeNewest(0), w.at(10), true);
}

TEST(SnapshotIntakeTest, ATickWithAnUnheldBaseIsSkippedAndForgottenOnceComplete) {
    std::map<int, WorldState> const w = steppedFour();
    SnapshotIntake intake;
    for (std::vector<std::byte> const& dg : partsOf(nullptr, w.at(10), 1164)) intake.add(dg);
    // Tick 15 against tick 5's records, which the intake never received.
    for (std::vector<std::byte> const& dg : partsOf(&w.at(5), w.at(15), 1164)) intake.add(dg);
    ASSERT_EQ(intake.heldTicks(), (Ticks{tickNs(w.at(10)), tickNs(w.at(15))}));
    expectViewed(intake.takeNewest(0), w.at(10), true);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(10))});
    EXPECT_EQ(intake.heldTicks(), Ticks{});
    EXPECT_EQ(intake.baselines().size(), 1U);
}

TEST(SnapshotIntakeTest, ADuplicatePartChangesNothing) {
    std::map<int, WorldState> const w = steppedFour();
    Datagrams const parts = partsOf(nullptr, w.at(10), k_one_per_agent);
    SnapshotIntake intake;
    intake.add(parts[0]);
    intake.add(parts[0]);
    intake.add(parts[1]);
    intake.add(parts[1]);
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(w.at(10))});
    expectViewed(intake.takeNewest(0), w.at(10), false);
    EXPECT_EQ(intake.rememberComplete(), Ticks{});
    for (std::size_t i = 2; i < parts.size(); ++i) intake.add(parts[i]);
    expectViewed(intake.takeNewest(0), w.at(10), true);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(10))});
}

TEST(SnapshotIntakeTest, AHeldTickAndIndexThatDisagreesThrowsAndAnAgreeingOneIsIgnored) {
    std::map<int, WorldState> const w = steppedFour();
    Datagrams const parts = partsOf(nullptr, w.at(10), k_one_per_agent);
    ASSERT_GE(parts.size(), 3U);
    SnapshotIntake intake;
    intake.add(parts[0]);
    intake.add(parts[1]);
    auto changed = [&](auto edit) {
        SnapshotPartHeader h = decodeSnapshotPartHeader(parts[1]);
        edit(h);
        return encodeSnapshotPart(h, decodeSnapshotPartDelta(parts[1]));
    };
    EXPECT_THROW(intake.add(changed([](SnapshotPartHeader& h) { ++h.count; })), std::runtime_error);
    EXPECT_THROW(intake.add(changed([](SnapshotPartHeader& h) { h.base_tick_ns = 1; })),
                 std::runtime_error);
    EXPECT_THROW(intake.add(changed([](SnapshotPartHeader& h) { h.actions_received += 1; })),
                 std::runtime_error);
    intake.add(parts[1]);  // agreeing duplicate
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(w.at(10))});
    expectViewed(intake.takeNewest(0), w.at(10), false);
    EXPECT_EQ(intake.rememberComplete(), Ticks{});
    for (std::size_t i = 2; i < parts.size(); ++i) intake.add(parts[i]);
    expectViewed(intake.takeNewest(0), w.at(10), true);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(10))});
}

TEST(SnapshotIntakeTest, APartDisagreeingOnCountThrowsAndIsNotHeld) {
    std::map<int, WorldState> const w = steppedFour();
    Datagrams const parts = partsOf(nullptr, w.at(10), k_one_per_agent);
    ASSERT_GE(parts.size(), 3U);
    SnapshotIntake intake;
    intake.add(parts[0]);
    SnapshotPartHeader h = decodeSnapshotPartHeader(parts[1]);
    ++h.count;
    EXPECT_THROW(intake.add(encodeSnapshotPart(h, decodeSnapshotPartDelta(parts[1]))),
                 std::runtime_error);
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(w.at(10))});
    for (std::size_t i = 2; i < parts.size(); ++i) intake.add(parts[i]);
    expectViewed(intake.takeNewest(0), w.at(10), false);
    EXPECT_EQ(intake.rememberComplete(), Ticks{}) << "the rejected part 1 was not held";
    intake.add(parts[1]);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(10))});
}

// --- Rounds base (rounds_base_tick_ns) ---

/// \brief `target` as k_snapshot_part datagrams against withRoundSections(records of `base`,
///   records of `rounds`), the header naming both.
Datagrams roundsPartsOf(WorldState const& base, WorldState const& rounds, WorldState const& target,
                        std::size_t limit) {
    RecordDeltaMemo memo;
    std::vector<std::vector<std::byte>> const deltas =
        encodeRecordDeltaParts(withRoundSections(recordsOf(base), recordsOf(rounds)),
                               recordsOf(target), AgentEntryCoding::k_fields, memo, limit);
    Datagrams out;
    for (std::size_t i = 0; i < deltas.size(); ++i) {
        SnapshotPartHeader h;
        h.tick_ns = tickNs(target);
        h.base_tick_ns = tickNs(base);
        h.rounds_base_tick_ns = tickNs(rounds);
        h.actions_received = 5;
        h.index = static_cast<std::uint8_t>(i);
        h.count = static_cast<std::uint8_t>(deltas.size());
        out.push_back(encodeSnapshotPart(h, deltas[i]));
    }
    return out;
}

/// \brief An intake that remembered the complete ticks of `ws`, each sent against no base.
SnapshotIntake intakeRemembering(std::vector<WorldState const*> const& ws) {
    SnapshotIntake intake;
    for (WorldState const* w : ws) {
        for (std::vector<std::byte> const& dg : partsOf(nullptr, *w, 1164)) intake.add(dg);
        EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(*w)});
    }
    return intake;
}

TEST(SnapshotIntakeRoundsTest, APartDisagreeingOnTheRoundsBaseThrowsAndIsNotHeld) {
    std::map<int, WorldState> const w = steppedFour();
    SnapshotIntake intake = intakeRemembering({&w.at(5), &w.at(10)});
    Datagrams const parts = roundsPartsOf(w.at(10), w.at(5), w.at(15), k_one_per_agent);
    ASSERT_GE(parts.size(), 3U);
    intake.add(parts[0]);
    auto changed = [&](auto edit) {
        SnapshotPartHeader h = decodeSnapshotPartHeader(parts[1]);
        edit(h);
        return encodeSnapshotPart(h, decodeSnapshotPartDelta(parts[1]));
    };
    EXPECT_THROW(intake.add(changed(
                     [&](SnapshotPartHeader& h) { h.rounds_base_tick_ns = tickNs(w.at(10)); })),
                 std::runtime_error);
    EXPECT_THROW(intake.add(changed([](SnapshotPartHeader& h) { h.rounds_base_tick_ns.reset(); })),
                 std::runtime_error);
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(w.at(15))});
    for (std::size_t i = 2; i < parts.size(); ++i) intake.add(parts[i]);
    EXPECT_EQ(intake.rememberComplete(), Ticks{}) << "the rejected part 1 was not held";
    intake.add(parts[1]);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(15))});
}

TEST(SnapshotIntakeRoundsTest, WithBaseAndRoundsBaseHeldTheTickDecodesAndIsRemembered) {
    std::map<int, WorldState> const w = steppedFour();
    SnapshotIntake intake = intakeRemembering({&w.at(5), &w.at(10)});
    for (std::vector<std::byte> const& dg :
         roundsPartsOf(w.at(10), w.at(5), w.at(15), k_one_per_agent)) {
        intake.add(dg);
    }
    expectViewed(intake.takeNewest(0), w.at(15), true);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(15))});
}

TEST(SnapshotIntakeRoundsTest, TakeNewestSkipsAndKeepsATickWhoseRoundsBaseIsNotHeldUntilItIs) {
    std::map<int, WorldState> const w = steppedFour();
    SnapshotIntake intake = intakeRemembering({&w.at(5)});
    Datagrams const parts = roundsPartsOf(w.at(5), w.at(10), w.at(15), k_one_per_agent);
    ASSERT_GE(parts.size(), 3U);
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) intake.add(parts[i]);  // last part missing
    EXPECT_FALSE(intake.takeNewest(0).has_value());
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(w.at(15))});

    for (std::vector<std::byte> const& dg : partsOf(nullptr, w.at(10), 1164)) intake.add(dg);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(10))});
    expectViewed(intake.takeNewest(tickNs(w.at(10))), w.at(15), false);
    intake.add(parts.back());
    expectViewed(intake.takeNewest(tickNs(w.at(10))), w.at(15), true);
}

TEST(SnapshotIntakeRoundsTest, RememberCompleteForgetsATickWhoseRoundsBaseIsNotHeld) {
    std::map<int, WorldState> const w = steppedFour();
    SnapshotIntake intake = intakeRemembering({&w.at(5)});
    for (std::vector<std::byte> const& dg :
         roundsPartsOf(w.at(5), w.at(10), w.at(15), k_one_per_agent)) {
        intake.add(dg);
    }
    EXPECT_EQ(intake.rememberComplete(), Ticks{});
    EXPECT_EQ(intake.heldTicks(), Ticks{});
    EXPECT_EQ(intake.baselines().size(), 1U);
}

TEST(SnapshotIntakeRoundsTest, RememberCompleteDecodesAgainstARoundsBaseRememberedInTheSameCall) {
    std::map<int, WorldState> const w = steppedFour();
    SnapshotIntake intake = intakeRemembering({&w.at(5)});
    for (std::vector<std::byte> const& dg :
         roundsPartsOf(w.at(5), w.at(10), w.at(15), k_one_per_agent)) {
        intake.add(dg);
    }
    for (std::vector<std::byte> const& dg : partsOf(nullptr, w.at(10), 1164)) intake.add(dg);
    EXPECT_EQ(intake.rememberComplete(), (Ticks{tickNs(w.at(10)), tickNs(w.at(15))}));
    EXPECT_EQ(intake.heldTicks(), Ticks{});
}

TEST(SnapshotIntakeTest, BeyondTheTickLimitTheLowestIsEvictedAndAnOlderPartDropped) {
    SnapshotIntake intake;
    Ticks held;
    int const first = 10;
    int const ticks = static_cast<int>(SnapshotIntake::k_max_ticks);
    for (int t = first; t < first + ticks; ++t) {
        for (std::vector<std::byte> const& dg : partsOf(nullptr, tinyAt(t), 1164)) intake.add(dg);
        held.push_back(tickNs(tinyAt(t)));
    }
    ASSERT_EQ(intake.heldTicks(), held);

    for (std::vector<std::byte> const& dg : partsOf(nullptr, tinyAt(first + ticks), 1164)) {
        intake.add(dg);
    }
    held.erase(held.begin());
    held.push_back(tickNs(tinyAt(first + ticks)));
    EXPECT_EQ(intake.heldTicks(), held);

    for (std::vector<std::byte> const& dg : partsOf(nullptr, tinyAt(first - 5), 1164)) {
        intake.add(dg);
    }
    EXPECT_EQ(intake.heldTicks(), held) << "a part older than every held tick is dropped";
}

TEST(SnapshotIntakeTest, ClearForgetsHeldPartsAndBaselines) {
    std::map<int, WorldState> const w = steppedFour();
    SnapshotIntake intake;
    for (std::vector<std::byte> const& dg : partsOf(nullptr, w.at(10), 1164)) intake.add(dg);
    ASSERT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(10))});
    for (std::vector<std::byte> const& dg : partsOf(&w.at(10), w.at(15), 1164)) intake.add(dg);
    ASSERT_EQ(intake.baselines().size(), 1U);
    intake.clear();
    EXPECT_EQ(intake.heldTicks(), Ticks{});
    EXPECT_EQ(intake.baselines().size(), 0U);
}

/// \brief `parts` re-encoded with header map_generation `generation`.
Datagrams withGeneration(Datagrams const& parts, std::uint32_t generation) {
    Datagrams out;
    for (std::vector<std::byte> const& dg : parts) {
        SnapshotPartHeader h = decodeSnapshotPartHeader(dg);
        h.map_generation = generation;
        out.push_back(encodeSnapshotPart(h, decodeSnapshotPartDelta(dg)));
    }
    return out;
}

/// \brief The whole parts of tinyAt(`tick`) without a base, at map generation `generation`.
Datagrams tinyParts(int tick, std::uint32_t generation = 0) {
    return withGeneration(partsOf(nullptr, tinyAt(tick), 1164), generation);
}

void addAll(SnapshotIntake& intake, Datagrams const& parts) {
    for (std::vector<std::byte> const& dg : parts) intake.add(dg);
}

/// \brief A part datagram of `total` bytes (header included) of tick `tick_ns`, part `index` of
///   255, at generation 0; its delta bytes are filler the intake only holds.
std::vector<std::byte> partOfSize(std::int64_t tick_ns, std::uint8_t index, std::size_t total) {
    SnapshotPartHeader const h{.tick_ns = tick_ns, .index = index, .count = 255};
    std::vector<std::byte> dg =
        encodeSnapshotPart(h, std::vector<std::byte>(total - snapshotPartHeaderBytes(h)));
    EXPECT_EQ(dg.size(), total);
    return dg;
}

TEST(SnapshotIntakeGenerationTest, IsZeroUntilSetAndKeptByClear) {
    SnapshotIntake intake;
    EXPECT_EQ(intake.mapGeneration(), 0U);
    intake.setMapGeneration(3);
    EXPECT_EQ(intake.mapGeneration(), 3U);
    intake.clear();
    EXPECT_EQ(intake.mapGeneration(), 3U);
}

TEST(SnapshotIntakeGenerationTest, APartOfAnotherGenerationIsIgnoredWithoutThrowing) {
    SnapshotIntake intake;
    intake.setMapGeneration(3);
    EXPECT_NO_THROW(addAll(intake, tinyParts(10, 2)));
    EXPECT_NO_THROW(addAll(intake, tinyParts(11, 4)));
    EXPECT_EQ(intake.heldTicks(), Ticks{});
    addAll(intake, tinyParts(12, 3));
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(tinyAt(12))});
}

TEST(SnapshotIntakeGenerationTest, ANewGenerationForgetsHeldPartsAndBaselines) {
    SnapshotIntake intake;
    intake.setMapGeneration(3);
    addAll(intake, tinyParts(10, 3));
    ASSERT_EQ(intake.rememberComplete(), Ticks{tickNs(tinyAt(10))});
    addAll(intake, tinyParts(12, 3));
    ASSERT_EQ(intake.heldTicks(), Ticks{tickNs(tinyAt(12))});
    ASSERT_EQ(intake.baselines().size(), 1U);
    intake.setMapGeneration(4);
    EXPECT_EQ(intake.mapGeneration(), 4U);
    EXPECT_EQ(intake.heldTicks(), Ticks{});
    EXPECT_EQ(intake.baselines().size(), 0U);
}

TEST(SnapshotIntakeGenerationTest, TheSameGenerationAgainChangesNothing) {
    SnapshotIntake intake;
    intake.setMapGeneration(4);
    addAll(intake, tinyParts(10, 4));
    ASSERT_EQ(intake.rememberComplete(), Ticks{tickNs(tinyAt(10))});
    addAll(intake, tinyParts(12, 4));
    intake.setMapGeneration(4);
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(tinyAt(12))});
    EXPECT_EQ(intake.baselines().size(), 1U);
    addAll(intake, tinyParts(10, 4));
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(tinyAt(12))})
        << "the remembered tick is still remembered";
}

TEST(SnapshotIntakeGenerationTest, ANewGenerationForgetsTheNewestRememberedTick) {
    SnapshotIntake intake;
    intake.setMapGeneration(3);
    addAll(intake, tinyParts(20, 3));
    ASSERT_EQ(intake.rememberComplete(), Ticks{tickNs(tinyAt(20))});
    intake.setMapGeneration(4);
    addAll(intake, tinyParts(15, 4));
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(tinyAt(15))});
}

TEST(SnapshotIntakeStaleTest, PartsAtOrBelowTheNewestRememberedTickAreIgnored) {
    SnapshotIntake intake;
    addAll(intake, tinyParts(20));
    ASSERT_EQ(intake.rememberComplete(), Ticks{tickNs(tinyAt(20))});
    EXPECT_NO_THROW(addAll(intake, tinyParts(20)));
    EXPECT_NO_THROW(addAll(intake, tinyParts(15)));
    EXPECT_EQ(intake.heldTicks(), Ticks{});
    EXPECT_EQ(intake.rememberComplete(), Ticks{}) << "a duplicate of the remembered tick re-acked";
    addAll(intake, tinyParts(25));
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(tinyAt(25))});
}

TEST(SnapshotIntakeStaleTest, AfterClearARememberedTickIsHeldAgain) {
    SnapshotIntake intake;
    addAll(intake, tinyParts(20));
    ASSERT_EQ(intake.rememberComplete(), Ticks{tickNs(tinyAt(20))});
    intake.clear();
    addAll(intake, tinyParts(20));
    EXPECT_EQ(intake.heldTicks(), Ticks{tickNs(tinyAt(20))});
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(tinyAt(20))});
}

TEST(SnapshotIntakeSizeTest, ADatagramLongerThanThePartBoundThrowsAndIsNotHeld) {
    SnapshotIntake intake;
    std::int64_t const tick = tickNs(tinyAt(10));
    EXPECT_THROW(intake.add(partOfSize(tick, 0, SnapshotIntake::k_max_snapshot_part_bytes + 1)),
                 std::runtime_error);
    EXPECT_EQ(intake.heldTicks(), Ticks{});
    intake.add(partOfSize(tick, 0, SnapshotIntake::k_max_snapshot_part_bytes));
    EXPECT_EQ(intake.heldTicks(), Ticks{tick}) << "a part of exactly the bound is held";
}

TEST(SnapshotIntakeSizeTest, ATickOf255PartsWhoseDeltasFillTheRebuiltCapIsHeld) {
    constexpr std::size_t k_parts = 255;
    constexpr std::size_t k_delta_each = k_max_rebuilt_snapshot_bytes / k_parts;
    constexpr std::size_t k_delta_extra = k_max_rebuilt_snapshot_bytes % k_parts;
    static_assert(k_delta_each + 1 + k_snapshot_part_header_max_bytes <=
                  SnapshotIntake::k_max_snapshot_part_bytes);
    SnapshotIntake intake;
    std::int64_t const tick = tickNs(tinyAt(10));
    std::size_t const header = snapshotPartHeaderBytes({.tick_ns = tick, .count = 255});
    for (std::size_t n = 0; n < k_parts; ++n) {
        std::size_t const delta = k_delta_each + (n < k_delta_extra ? 1 : 0);
        ASSERT_NO_THROW(intake.add(partOfSize(tick, static_cast<std::uint8_t>(n), delta + header)))
            << n;
    }
    EXPECT_EQ(intake.heldTicks(), Ticks{tick});
}

TEST(SnapshotIntakeSizeTest, ThePartCrossingTheTickBoundThrowsAndPartsUpToItAreHeld) {
    constexpr std::size_t k_part = SnapshotIntake::k_max_snapshot_part_bytes;
    constexpr std::size_t k_tick = SnapshotIntake::k_max_snapshot_tick_bytes;
    constexpr std::size_t k_whole = k_tick / k_part;
    constexpr std::size_t k_rest = k_tick - k_whole * k_part;
    static_assert(k_whole + 2 < 255 && k_rest > k_snapshot_part_header_max_bytes,
                  "the test fills one 255-part tick with maximal parts and a remainder");
    SnapshotIntake intake;
    std::int64_t const tick = tickNs(tinyAt(10));
    std::uint8_t index = 0;
    for (std::size_t n = 0; n < k_whole; ++n) {
        ASSERT_NO_THROW(intake.add(partOfSize(tick, index++, k_part))) << n;
    }
    EXPECT_THROW(intake.add(partOfSize(tick, index, k_rest + 1)), std::runtime_error);
    EXPECT_EQ(intake.heldTicks(), Ticks{tick});
    // The thrown part counted no bytes: a part filling the tick exactly is still held.
    EXPECT_NO_THROW(intake.add(partOfSize(tick, index, k_rest)));
    ++index;
    EXPECT_THROW(intake.add(partOfSize(tick, index,
                                       snapshotPartHeaderBytes({.tick_ns = tick, .count = 255}))),
                 std::runtime_error);
    EXPECT_EQ(intake.heldTicks(), Ticks{tick});
    // The bound is per tick: another tick still takes parts.
    std::int64_t const other = tickNs(tinyAt(11));
    EXPECT_NO_THROW(intake.add(partOfSize(other, 0, k_part)));
    EXPECT_EQ(intake.heldTicks(), (Ticks{tick, other}));
}

// Smoke: three stepped ticks travel as parts, the second with a part held back for a while,
// through the encoder, the part datagram and the intake.
TEST(SnapshotIntakeSmokeTest, SteppedTicksTravelAsPartsWithALatePart) {
    std::map<int, WorldState> const w = steppedFour();
    SnapshotIntake intake;

    for (std::vector<std::byte> const& dg : partsOf(nullptr, w.at(10), 300)) intake.add(dg);
    expectViewed(intake.takeNewest(0), w.at(10), true);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(10))});

    Datagrams const t15 = partsOf(&w.at(10), w.at(15), k_one_per_agent);
    ASSERT_GE(t15.size(), 2U);
    for (std::size_t i = 0; i + 1 < t15.size(); ++i) intake.add(t15[i]);
    expectViewed(intake.takeNewest(tickNs(w.at(10))), w.at(15), false);
    EXPECT_EQ(intake.rememberComplete(), Ticks{});

    intake.add(t15.back());
    expectViewed(intake.takeNewest(tickNs(w.at(10))), w.at(15), true);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(15))});

    for (std::vector<std::byte> const& dg : partsOf(&w.at(15), w.at(20), 300)) intake.add(dg);
    expectViewed(intake.takeNewest(tickNs(w.at(15))), w.at(20), true);
    EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(20))});
}

// --- Uplink slack (uplink_slack_ticks) ---

/// \brief `dg` with its header's uplink_slack_ticks set to `slack`.
std::vector<std::byte> withSlack(std::vector<std::byte> const& dg,
                                 std::optional<std::int8_t> slack) {
    SnapshotPartHeader h = decodeSnapshotPartHeader(dg);
    h.uplink_slack_ticks = slack;
    return encodeSnapshotPart(h, decodeSnapshotPartDelta(dg));
}

TEST(SnapshotIntakeUplinkSlackTest, AgreeingPartsGiveTheSlackInTheTakenSnapshot) {
    std::map<int, WorldState> const w = steppedFour();
    Datagrams const parts = partsOf(nullptr, w.at(10), k_one_per_agent);
    for (std::optional<std::int8_t> const slack :
         {std::optional<std::int8_t>{}, std::optional<std::int8_t>{-7},
          std::optional<std::int8_t>{42}}) {
        SCOPED_TRACE(slack ? int{*slack} : 999);
        SnapshotIntake intake;
        for (std::vector<std::byte> const& dg : parts) intake.add(withSlack(dg, slack));
        std::optional<ReceivedSnapshot> const got = intake.takeNewest(0);
        expectViewed(got, w.at(10), true);
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(got->uplink_slack_ticks, slack);
    }
}

TEST(SnapshotIntakeUplinkSlackTest, APartDisagreeingOnTheSlackThrowsAndIsNotHeld) {
    std::map<int, WorldState> const w = steppedFour();
    Datagrams const parts = partsOf(nullptr, w.at(10), k_one_per_agent);
    ASSERT_GE(parts.size(), 3U);
    struct Pair {
        std::optional<std::int8_t> held;
        std::optional<std::int8_t> other;
    };
    for (Pair const p : {Pair{std::nullopt, 2}, Pair{2, std::nullopt}, Pair{2, -2}}) {
        SnapshotIntake intake;
        intake.add(withSlack(parts[0], p.held));
        EXPECT_THROW(intake.add(withSlack(parts[1], p.other)), std::runtime_error);
        // Also when the disagreeing part's (tick, index) is already held.
        EXPECT_THROW(intake.add(withSlack(parts[0], p.other)), std::runtime_error);
        for (std::size_t i = 2; i < parts.size(); ++i) intake.add(withSlack(parts[i], p.held));
        EXPECT_EQ(intake.rememberComplete(), Ticks{}) << "the rejected part 1 was not held";
        intake.add(withSlack(parts[1], p.held));
        EXPECT_EQ(intake.rememberComplete(), Ticks{tickNs(w.at(10))});
    }
}

}  // namespace
}  // namespace unbound
