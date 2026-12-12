/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/snapshot_baselines.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr SnapshotSections k_lean =
    SnapshotSections::k_agents_only | SnapshotSections::k_deployables;

/// \brief A world at tick `tick` (in test ticks) holding agents `ids`, each placed by its id and
///   the tick so two ticks of the same agent differ.
WorldState worldAt(int tick, std::vector<std::uint64_t> const& ids) {
    WorldState w;
    w.tick = tickFromNanos(static_cast<std::int64_t>(tick) * k_test_tick_ns);
    for (std::uint64_t const id : ids) {
        w.agents.push_back(
            makeAgent(100.0 * static_cast<double>(id) + 7.0 * tick, 5000.0 + tick, id));
    }
    return w;
}

std::int64_t tickNs(WorldState const& w) { return toNanos(w.tick); }

using Owner = std::optional<std::uint64_t>;
using Datagrams = std::vector<std::vector<std::byte>>;

/// \brief `target` as the k_snapshot_part datagrams of one snapshot against `base` (none: empty
///   records, no base tick), each side's records taken with its sections and owner.
Datagrams deltaParts(WorldState const* base, SnapshotSections base_sections, Owner base_owner,
                     WorldState const& target, SnapshotSections target_sections, Owner target_owner,
                     std::uint64_t actions_received) {
    SnapshotRecords const base_records =
        base ? snapshotRecords(*base, base_sections, nullptr, base_owner) : SnapshotRecords{};
    RecordDeltaMemo memo;
    std::vector<std::vector<std::byte>> const deltas = encodeRecordDeltaParts(
        base_records, snapshotRecords(target, target_sections, nullptr, target_owner),
        AgentEntryCoding::k_fields, memo, std::size_t{1} << 20);
    Datagrams out;
    for (std::size_t i = 0; i < deltas.size(); ++i) {
        SnapshotPartHeader h;
        h.tick_ns = tickNs(target);
        if (base) h.base_tick_ns = tickNs(*base);
        h.actions_received = actions_received;
        h.index = static_cast<std::uint8_t>(i);
        h.count = static_cast<std::uint8_t>(deltas.size());
        out.push_back(encodeSnapshotPart(h, deltas[i]));
    }
    return out;
}

Datagrams deltaDatagram(WorldState const& base, SnapshotSections base_sections,
                        WorldState const& target, SnapshotSections target_sections,
                        std::uint64_t actions_received) {
    return deltaParts(&base, base_sections, std::nullopt, target, target_sections, std::nullopt,
                      actions_received);
}

/// \brief Expects `got` to be `want` with `sections` and `actions_received`: same signature and
///   the same bytes when re-serialized with those sections.
void expectDecodedAs(std::optional<ReceivedSnapshot> const& got, WorldState const& want,
                     SnapshotSections sections, std::uint64_t actions_received) {
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(worldSignature(got->world), worldSignature(want));
    EXPECT_EQ(serializeWorldState(got->world, sections), serializeWorldState(want, sections));
    EXPECT_EQ(got->sections, sections);
    EXPECT_EQ(got->actions_received, actions_received);
}

struct DeltaCase {
    SnapshotSections base_sections;
    SnapshotSections target_sections;
    std::vector<std::uint64_t> base_ids;
    std::vector<std::uint64_t> target_ids;
};

class DeltaRoundTripTest : public ::testing::TestWithParam<DeltaCase> {};

TEST_P(DeltaRoundTripTest, RememberedBaseRebuildsTheTarget) {
    DeltaCase const& c = GetParam();
    WorldState const w0 = worldAt(10, c.base_ids);
    WorldState const w1 = worldAt(15, c.target_ids);
    SnapshotBaselines baselines;
    baselines.remember({w0, c.base_sections, 3});
    std::size_t const before = baselines.size();
    std::optional<ReceivedSnapshot> const got =
        baselines.decodeParts(deltaDatagram(w0, c.base_sections, w1, c.target_sections, 77));
    expectDecodedAs(got, w1, c.target_sections, 77);
    EXPECT_EQ(baselines.size(), before) << "decodeParts must remember nothing";
}

INSTANTIATE_TEST_SUITE_P(
    Classes, DeltaRoundTripTest,
    ::testing::Values(
        DeltaCase{SnapshotSections::k_full, SnapshotSections::k_full, {1, 2}, {1, 2}},
        DeltaCase{k_lean, SnapshotSections::k_full, {1, 2}, {1, 2}},
        DeltaCase{SnapshotSections::k_full, k_lean, {1, 2}, {1, 2}},
        DeltaCase{SnapshotSections::k_full, SnapshotSections::k_full, {1, 2}, {1, 2, 3}},
        DeltaCase{SnapshotSections::k_full, SnapshotSections::k_full, {1, 2, 3}, {1, 3}}));

TEST(SnapshotBaselinesTest, RememberingADecodedSnapshotMakesItABase) {
    WorldState const w0 = worldAt(10, {1, 2});
    WorldState const w1 = worldAt(15, {1, 2});
    SnapshotBaselines baselines;
    std::optional<ReceivedSnapshot> const first = baselines.decodeParts(
        deltaParts(nullptr, k_lean, std::nullopt, w0, k_lean, std::nullopt, 5));
    ASSERT_TRUE(first.has_value());
    baselines.remember(*first);
    EXPECT_EQ(baselines.size(), 1U);
    expectDecodedAs(
        baselines.decodeParts(deltaDatagram(w0, k_lean, w1, SnapshotSections::k_full, 6)), w1,
        SnapshotSections::k_full, 6);
}

TEST(SnapshotBaselinesTest, DeltaAgainstAnUnknownTickIsNullopt) {
    WorldState const w0 = worldAt(10, {1});
    WorldState const other = worldAt(11, {1});
    WorldState const w1 = worldAt(15, {1});
    SnapshotBaselines baselines;
    EXPECT_FALSE(baselines.decodeParts(deltaDatagram(w0, k_lean, w1, k_lean, 1)).has_value());
    baselines.remember({other, k_lean, 1});
    EXPECT_FALSE(baselines.decodeParts(deltaDatagram(w0, k_lean, w1, k_lean, 1)).has_value());
}

TEST(SnapshotBaselinesTest, BeyondCapacityTheLowestTickIsDropped) {
    SnapshotBaselines baselines;
    int const count = static_cast<int>(SnapshotBaselines::k_capacity) + 1;
    for (int t = 1; t <= count; ++t) baselines.remember({worldAt(t, {1}), k_lean, 0});
    EXPECT_EQ(baselines.size(), SnapshotBaselines::k_capacity);
    WorldState const target = worldAt(count + 5, {1});
    EXPECT_FALSE(baselines.decodeParts(deltaDatagram(worldAt(1, {1}), k_lean, target, k_lean, 0))
                     .has_value());
    expectDecodedAs(
        baselines.decodeParts(deltaDatagram(worldAt(2, {1}), k_lean, target, k_lean, 0)), target,
        k_lean, 0);
}

TEST(SnapshotBaselinesTest, RememberingATickAgainReplacesItsBaseline) {
    WorldState const first = worldAt(10, {1, 2});
    WorldState second = worldAt(10, {1, 2, 3});  // same tick, other content
    WorldState const target = worldAt(15, {1, 2, 3});
    SnapshotBaselines baselines;
    baselines.remember({first, SnapshotSections::k_full, 0});
    baselines.remember({second, k_lean, 0});
    EXPECT_EQ(baselines.size(), 1U);
    expectDecodedAs(baselines.decodeParts(deltaDatagram(second, k_lean, target, k_lean, 0)), target,
                    k_lean, 0);
}

TEST(SnapshotBaselinesTest, ClearForgetsEveryBaseline) {
    SnapshotBaselines baselines;
    for (int t = 1; t <= 3; ++t) baselines.remember({worldAt(t, {1}), k_lean, 0});
    baselines.clear();
    EXPECT_EQ(baselines.size(), 0U);
    WorldState const target = worldAt(9, {1});
    for (int t = 1; t <= 3; ++t) {
        EXPECT_FALSE(
            baselines.decodeParts(deltaDatagram(worldAt(t, {1}), k_lean, target, k_lean, 0))
                .has_value());
    }
}

// --- per-viewer snapshots ---

/// \brief worldAt with every agent's owner-only fields set (prev_position behind position,
///   drains, an aim target that moves with the agent), so public and owner forms differ.
WorldState ownedWorldAt(int tick, std::vector<std::uint64_t> const& ids) {
    WorldState w = worldAt(tick, ids);
    for (PlayerState& a : w.agents) {
        a.live.body.prev_position = Vec3Point<ExactLength>{
            a.live.body.position.x - 20 * mm, a.live.body.position.y, a.live.body.position.z};
        a.live.body.ski_lock_drain_millis = 100 + tick;
        a.live.body.jet_drain_millis = 400 + tick;
        a.live.look.aim_target = Vec3Point<ExactLength>{
            a.live.body.position.x + 5000 * mm, a.live.body.position.y, a.live.body.position.z};
    }
    return w;
}

WorldState onlyAgent(PlayerState const& a) {
    WorldState w;
    w.agents.push_back(a);
    return w;
}

Datagrams perViewerDelta(WorldState const& w0, Owner owner0, WorldState const& w1, Owner owner1,
                         SnapshotSections m, std::uint64_t actions_received) {
    SnapshotSections const pv = m | SnapshotSections::k_per_viewer;
    return deltaParts(&w0, pv, owner0, w1, pv, owner1, actions_received);
}

/// \brief The snapshot a client would have remembered for `w` as sent to `owner`.
ReceivedSnapshot perViewerSnapshot(WorldState const& w, SnapshotSections m, Owner owner,
                                   std::uint64_t actions_received) {
    return {w, m | SnapshotSections::k_per_viewer, actions_received, owner, true};
}

/// \brief Expects `got` to be `viewedBy(want, owner)` with per-viewer `m` and `owner`.
void expectViewedAs(std::optional<ReceivedSnapshot> const& got, WorldState const& want,
                    SnapshotSections m, Owner owner, std::uint64_t actions_received) {
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(serializeWorldState(got->world, m), serializeWorldState(viewedBy(want, owner), m));
    EXPECT_EQ(got->sections, m | SnapshotSections::k_per_viewer);
    EXPECT_EQ(got->owner, owner);
    EXPECT_EQ(got->actions_received, actions_received);
}

TEST(SnapshotBaselinesPerViewerTest, DecodeAgainstEmptyRecordsReportsTheOwnerAndTheViewedWorld) {
    WorldState const w = ownedWorldAt(10, {1, 2, 3});
    SnapshotBaselines const baselines;
    for (SnapshotSections const m : {k_lean, SnapshotSections::k_full}) {
        SnapshotSections const pv = m | SnapshotSections::k_per_viewer;
        expectViewedAs(baselines.decodeParts(deltaParts(nullptr, pv, 2, w, pv, 2, 4)), w, m, 2, 4);
        expectViewedAs(
            baselines.decodeParts(deltaParts(nullptr, pv, std::nullopt, w, pv, std::nullopt, 4)), w,
            m, std::nullopt, 4);
    }
}

TEST(SnapshotBaselinesPerViewerTest, NonPerViewerSnapshotsReportNoOwner) {
    WorldState const w0 = worldAt(10, {1, 2});
    WorldState const w1 = worldAt(15, {1, 2});
    SnapshotBaselines baselines;
    std::optional<ReceivedSnapshot> const first = baselines.decodeParts(
        deltaParts(nullptr, k_lean, std::nullopt, w0, k_lean, std::nullopt, 5));
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->owner, std::nullopt);
    baselines.remember(*first);
    std::optional<ReceivedSnapshot> const delta =
        baselines.decodeParts(deltaDatagram(w0, k_lean, w1, k_lean, 6));
    ASSERT_TRUE(delta.has_value());
    EXPECT_EQ(delta->owner, std::nullopt);
}

struct PerViewerDeltaCase {
    char const* name;
    Owner owner0;
    Owner owner1;
    std::vector<std::uint64_t> ids0;
    std::vector<std::uint64_t> ids1;
};

class PerViewerDeltaTest : public ::testing::TestWithParam<PerViewerDeltaCase> {};

TEST_P(PerViewerDeltaTest, RememberedBaseRebuildsTheViewedTarget) {
    PerViewerDeltaCase const& c = GetParam();
    WorldState const w0 = ownedWorldAt(10, c.ids0);
    WorldState const w1 = ownedWorldAt(15, c.ids1);
    SnapshotBaselines baselines;
    baselines.remember(perViewerSnapshot(w0, k_lean, c.owner0, 1));
    // The owner reported for the target: the requested owner when its agent exists there.
    Owner const want_owner = c.owner1 && hasAgent(w1, *c.owner1) ? c.owner1 : std::nullopt;
    expectViewedAs(baselines.decodeParts(perViewerDelta(w0, c.owner0, w1, c.owner1, k_lean, 8)), w1,
                   k_lean, want_owner, 8);
}

INSTANTIATE_TEST_SUITE_P(
    Classes, PerViewerDeltaTest,
    ::testing::Values(PerViewerDeltaCase{"SameOwner", 2, 2, {1, 2, 3}, {1, 2, 3}},
                      PerViewerDeltaCase{"FirstSpawn", std::nullopt, 2, {1, 3}, {1, 2, 3}},
                      PerViewerDeltaCase{"Death", 2, 2, {1, 2, 3}, {1, 3}}),
    [](::testing::TestParamInfo<PerViewerDeltaCase> const& info) { return info.param.name; });

WorldInput movingJettingAiming(WorldState const& w, int t) {
    WorldInput in;
    for (PlayerState const& a : w.agents) {
        PlayerInputState pi = botInput(t);
        pi.controls.jet_held = true;
        pi.controls.aim_target =
            Vec3Point<ExactLength>{a.live.body.position.x + 5000 * mm, a.live.body.position.y,
                                   a.live.body.position.z + 800 * mm};
        in.agent_inputs.push_back(pi);
    }
    return in;
}

PlayerState const* agentById(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

// Smoke: a client remembers a per-viewer snapshot for agent 3 and rebuilds a
// stepped world five ticks later from a per-viewer delta, keeping its own owner-only fields.
TEST(SnapshotBaselinesPerViewerTest, ClientFollowsASteppedSixAgentWorldAsAgentThree) {
    constexpr std::uint64_t k_me = 3;
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::uint64_t id = 1; id <= 6; ++id) {
        w.agents.push_back(makeAgent(1500.0 * static_cast<double>(id), 3000.0, id));
    }
    for (int t = 1; t <= 3; ++t) w = stepWorld(w, movingJettingAiming(w, t), map);
    WorldState const first = w;
    for (int t = 4; t <= 8; ++t) w = stepWorld(w, movingJettingAiming(w, t), map);
    WorldState const second = w;
    ASSERT_EQ(second.agents.size(), 6U);

    SnapshotBaselines baselines;
    baselines.remember(perViewerSnapshot(first, k_lean, k_me, 1));
    std::optional<ReceivedSnapshot> const got =
        baselines.decodeParts(perViewerDelta(first, k_me, second, k_me, k_lean, 2));
    ASSERT_TRUE(got.has_value());
    EXPECT_EQ(got->owner, Owner{k_me});
    EXPECT_EQ(serializeWorldState(got->world, k_lean),
              serializeWorldState(viewedBy(second, k_me), k_lean));

    PlayerState const* mine = agentById(got->world, k_me);
    PlayerState const* truth = agentById(second, k_me);
    ASSERT_NE(mine, nullptr);
    ASSERT_NE(truth, nullptr);
    ASSERT_TRUE(truth->live.look.aim_target.has_value());
    EXPECT_TRUE(mine->live.look.aim_target.has_value());
    EXPECT_EQ(serializeWorldState(onlyAgent(*mine), k_lean),
              serializeWorldState(onlyAgent(*truth), k_lean))
        << "agent 3 keeps prev_position, drains and aim target";
}

// --- Field-residual deltas (AgentEntryCoding::k_fields) ---

/// \brief Two stepped four-agent worlds five ticks apart, every agent moving and jetting.
struct SteppedPair {
    WorldState base;
    WorldState target;
};

SteppedPair steppedPair() {
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::uint64_t id = 1; id <= 4; ++id) {
        w.agents.push_back(makeAgent(1500.0 * static_cast<double>(id), 3000.0, id));
    }
    for (int t = 1; t <= 3; ++t) w = stepWorld(w, movingJettingAiming(w, t), map);
    WorldState const base = w;
    for (int t = 4; t <= 8; ++t) w = stepWorld(w, movingJettingAiming(w, t), map);
    return {base, w};
}

struct FieldDeltaCase {
    char const* name;
    SnapshotSections m;
    Owner owner;
};

class FieldDeltaTest : public ::testing::TestWithParam<FieldDeltaCase> {};

TEST_P(FieldDeltaTest, RememberedBaseRebuildsTheMovedTargetWithItsOwner) {
    FieldDeltaCase const& c = GetParam();
    SteppedPair const p = steppedPair();
    ASSERT_NE(serializeWorldState(p.base, c.m), serializeWorldState(p.target, c.m))
        << "agents must have moved";
    SnapshotBaselines baselines;
    baselines.remember(perViewerSnapshot(p.base, c.m, c.owner, 1));
    expectViewedAs(
        baselines.decodeParts(perViewerDelta(p.base, c.owner, p.target, c.owner, c.m, 9)), p.target,
        c.m, c.owner, 9);
}

INSTANTIATE_TEST_SUITE_P(
    Classes, FieldDeltaTest,
    ::testing::Values(FieldDeltaCase{"LeanPublic", k_lean, std::nullopt},
                      FieldDeltaCase{"LeanOwner", k_lean, 3},
                      FieldDeltaCase{"FullPublic", SnapshotSections::k_full, std::nullopt},
                      FieldDeltaCase{"FullOwner", SnapshotSections::k_full, 3}),
    [](::testing::TestParamInfo<FieldDeltaCase> const& info) { return info.param.name; });

// --- Expiry ticks (k_expiry_ticks) ---

/// \brief ownedWorldAt with running countdowns that expire on the same ticks whatever `tick`:
///   a jump cooldown and the current slot's cooldown at full rate, slot 1's at half rate.
WorldState expiringWorldAt(int tick, std::vector<std::uint64_t> const& ids) {
    WorldState w = ownedWorldAt(tick, ids);
    std::int64_t const left = (40 - tick) * k_test_tick_ns;
    for (PlayerState& a : w.agents) {
        a.live.slots.current = 0;
        a.live.body.jump_cooldown_remaining = left * ns;
        a.live.slots.cooldown_remaining[0] = left * ns;
        a.live.slots.cooldown_remaining[1] = (left / 2) * ns;
    }
    return w;
}

TEST(SnapshotBaselinesExpiryTicksTest, RememberedExpiryTickSnapshotIsTheBaseOfADelta) {
    SnapshotSections const xt = SnapshotSections::k_expiry_ticks;
    for (SnapshotSections const m : {k_lean, SnapshotSections::k_full}) {
        SnapshotSections const bits = m | SnapshotSections::k_per_viewer | xt;
        WorldState const w0 = expiringWorldAt(10, {1, 2, 3});
        WorldState const w1 = expiringWorldAt(15, {1, 2, 3});
        SnapshotBaselines baselines;
        baselines.remember({w0, bits, 4, Owner{2}, true});
        std::optional<ReceivedSnapshot> const got =
            baselines.decodeParts(deltaParts(&w0, bits, 2, w1, bits, 2, 5));
        ASSERT_TRUE(got.has_value());
        EXPECT_EQ(got->sections, bits);
        EXPECT_EQ(got->owner, Owner{2});
        EXPECT_EQ(serializeWorldState(got->world, m), serializeWorldState(viewedBy(w1, 2), m));
    }
}

// --- Snapshot parts (decodeParts) ---

constexpr SnapshotSections k_part_bits =
    k_lean | SnapshotSections::k_per_viewer | SnapshotSections::k_expiry_ticks;
constexpr std::uint64_t k_part_owner = 2;

/// \brief Sixteen moving, jetting agents stepped to tick 8 (`base`) and tick 13 (`target`).
SteppedPair steppedSixteen() {
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::uint64_t id = 1; id <= 16; ++id) {
        w.agents.push_back(makeAgent(1500.0 * static_cast<double>(id), 3000.0, id));
    }
    for (int t = 1; t <= 8; ++t) w = stepWorld(w, movingJettingAiming(w, t), map);
    WorldState const base = w;
    for (int t = 9; t <= 13; ++t) w = stepWorld(w, movingJettingAiming(w, t), map);
    return {base, w};
}

SnapshotRecords partRecords(WorldState const& w) {
    return snapshotRecords(w, k_part_bits, nullptr, k_part_owner);
}

/// \brief `target` as k_snapshot_part datagrams against `base` (none: SnapshotRecords{}).
Datagrams partsOf(WorldState const* base, WorldState const& target, std::uint64_t actions,
                  std::size_t limit) {
    RecordDeltaMemo memo;
    std::vector<std::vector<std::byte>> const deltas =
        encodeRecordDeltaParts(base ? partRecords(*base) : SnapshotRecords{}, partRecords(target),
                               AgentEntryCoding::k_fields, memo, limit);
    Datagrams out;
    for (std::size_t i = 0; i < deltas.size(); ++i) {
        SnapshotPartHeader h;
        h.tick_ns = tickNs(target);
        if (base) h.base_tick_ns = tickNs(*base);
        h.actions_received = actions;
        h.index = static_cast<std::uint8_t>(i);
        h.count = static_cast<std::uint8_t>(deltas.size());
        out.push_back(encodeSnapshotPart(h, deltas[i]));
    }
    return out;
}

/// \brief `dg` with its header changed by `edit`.
template <typename Edit>
std::vector<std::byte> rewrapped(std::vector<std::byte> const& dg, Edit edit) {
    SnapshotPartHeader h = decodeSnapshotPartHeader(dg);
    edit(h);
    return encodeSnapshotPart(h, decodeSnapshotPartDelta(dg));
}

void expectWholePart(std::optional<ReceivedSnapshot> const& got, WorldState const& want,
                     std::uint64_t actions) {
    ASSERT_TRUE(got.has_value());
    EXPECT_TRUE(got->complete);
    EXPECT_EQ(got->sections, k_part_bits);
    EXPECT_EQ(got->owner, Owner{k_part_owner});
    EXPECT_EQ(got->actions_received, actions);
    EXPECT_EQ(serializeWorldState(got->world, k_lean),
              serializeWorldState(viewedBy(want, k_part_owner), k_lean));
}

/// \brief Baselines holding the complete decode of `w`'s parts against empty records.
SnapshotBaselines baselinesHolding(WorldState const& w) {
    SnapshotBaselines baselines;
    std::optional<ReceivedSnapshot> const got = baselines.decodeParts(partsOf(nullptr, w, 1, 300));
    EXPECT_TRUE(got.has_value() && got->complete);
    if (got) baselines.remember(*got);
    return baselines;
}

constexpr std::size_t k_tight = 120;  // several parts for sixteen agents against a near base

TEST(SnapshotBaselinesPartsTest, AllPartsAgainstEmptyRecordsDecodeWhole) {
    SteppedPair const p = steppedSixteen();
    SnapshotBaselines const baselines;
    Datagrams const parts = partsOf(nullptr, p.target, 4, 300);
    ASSERT_GE(parts.size(), 2U);
    expectWholePart(baselines.decodeParts(parts), p.target, 4);
    EXPECT_EQ(baselines.size(), 0U) << "decodeParts remembers nothing";
}

TEST(SnapshotBaselinesPartsTest, AllPartsAgainstARememberedBaseDecodeWhole) {
    SteppedPair const p = steppedSixteen();
    SnapshotBaselines const baselines = baselinesHolding(p.base);
    Datagrams const parts = partsOf(&p.base, p.target, 6, k_tight);
    ASSERT_GE(parts.size(), 3U);
    expectWholePart(baselines.decodeParts(parts), p.target, 6);
    EXPECT_EQ(baselines.size(), 1U) << "decodeParts remembers nothing";
}

TEST(SnapshotBaselinesPartsTest, ShuffledPartsDecodeTheSame) {
    SteppedPair const p = steppedSixteen();
    SnapshotBaselines const baselines = baselinesHolding(p.base);
    Datagrams parts = partsOf(&p.base, p.target, 6, k_tight);
    ASSERT_GE(parts.size(), 3U);
    std::reverse(parts.begin(), parts.end());
    expectWholePart(baselines.decodeParts(parts), p.target, 6);
    std::rotate(parts.begin(), parts.begin() + 1, parts.end());
    expectWholePart(baselines.decodeParts(parts), p.target, 6);
}

std::vector<std::uint64_t> agentIds(WorldState const& w) {
    std::vector<std::uint64_t> ids;
    for (PlayerState const& a : w.agents) ids.push_back(a.spawn.agent_id);
    return ids;
}

TEST(SnapshotBaselinesPartsTest, LeavingOutAPartGivesAPartialWorldOfTheRemainingAgents) {
    SteppedPair const p = steppedSixteen();
    SnapshotBaselines const baselines = baselinesHolding(p.base);
    Datagrams const parts = partsOf(&p.base, p.target, 6, k_tight);
    ASSERT_GE(parts.size(), 3U);
    std::optional<ReceivedSnapshot> const whole = baselines.decodeParts(parts);
    ASSERT_TRUE(whole.has_value());
    // The agents of each part, a run of the whole world's agents in index order.
    std::vector<std::size_t> agents_in;
    for (std::vector<std::byte> const& dg : parts) {
        agents_in.push_back(decodeRecordDelta(partRecords(p.base), decodeSnapshotPartDelta(dg),
                                              AgentEntryCoding::k_fields)
                                .sections[static_cast<std::size_t>(RecordSection::k_agents)]
                                .size());
    }
    std::size_t start = agents_in[0];
    for (std::size_t left_out = 1; left_out < parts.size(); ++left_out) {
        SCOPED_TRACE(left_out);
        Datagrams some;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (i != left_out) some.push_back(parts[i]);
        }
        std::optional<ReceivedSnapshot> const got = baselines.decodeParts(some);
        ASSERT_TRUE(got.has_value());
        EXPECT_FALSE(got->complete);
        EXPECT_EQ(got->world.tick, whole->world.tick);
        EXPECT_EQ(got->world.deployables.size(), whole->world.deployables.size());
        WorldState want = whole->world;
        auto const first = want.agents.begin() + static_cast<std::ptrdiff_t>(start);
        want.agents.erase(first, first + static_cast<std::ptrdiff_t>(agents_in[left_out]));
        ASSERT_EQ(agentIds(got->world), agentIds(want));
        for (std::size_t a = 0; a < want.agents.size(); ++a) {
            EXPECT_EQ(serializeWorldState(onlyAgent(got->world.agents[a]), k_lean),
                      serializeWorldState(onlyAgent(want.agents[a]), k_lean));
        }
        start += agents_in[left_out];
    }
}

TEST(SnapshotBaselinesPartsTest, AnUnheldBaseTickIsNullopt) {
    SteppedPair const p = steppedSixteen();
    SnapshotBaselines const baselines;
    EXPECT_FALSE(baselines.decodeParts(partsOf(&p.base, p.target, 6, k_tight)).has_value());
}

TEST(SnapshotBaselinesPartsTest, ThrowsOnNoParts) {
    SnapshotBaselines const baselines;
    EXPECT_THROW((void)baselines.decodeParts(std::span<std::vector<std::byte> const>{}),
                 std::runtime_error);
}

/// \brief Valid parts of the sixteen-agent target against empty records, at least three.
Datagrams threeOrMoreParts() {
    SteppedPair const p = steppedSixteen();
    Datagrams parts = partsOf(nullptr, p.target, 6, 300);
    EXPECT_GE(parts.size(), 3U);
    return parts;
}

TEST(SnapshotBaselinesPartsTest, ThrowsWithoutPartZero) {
    Datagrams parts = threeOrMoreParts();
    parts.erase(parts.begin());
    SnapshotBaselines const baselines;
    EXPECT_THROW((void)baselines.decodeParts(parts), std::runtime_error);
}

TEST(SnapshotBaselinesPartsTest, ThrowsWhenPartsDisagree) {
    Datagrams const parts = threeOrMoreParts();
    SnapshotBaselines const baselines;
    auto expect_throws_with = [&](auto edit) {
        Datagrams changed = parts;
        changed[1] = rewrapped(parts[1], edit);
        EXPECT_THROW((void)baselines.decodeParts(changed), std::runtime_error);
    };
    expect_throws_with([](SnapshotPartHeader& h) { ++h.count; });
    expect_throws_with([](SnapshotPartHeader& h) { h.tick_ns += k_test_tick_ns; });
    expect_throws_with([](SnapshotPartHeader& h) { h.actions_received += 1; });
}

TEST(SnapshotBaselinesPartsTest, ThrowsOnARepeatedIndex) {
    Datagrams parts = threeOrMoreParts();
    SnapshotBaselines const baselines;
    Datagrams twice_zero = parts;
    twice_zero.push_back(parts[0]);
    EXPECT_THROW((void)baselines.decodeParts(twice_zero), std::runtime_error);
    parts[2] = parts[1];
    EXPECT_THROW((void)baselines.decodeParts(parts), std::runtime_error);
}

TEST(SnapshotBaselinesPartsTest, ThrowsWhenTheHeaderTickIsNotTheDecodedHeadsTick) {
    Datagrams parts = threeOrMoreParts();
    for (std::vector<std::byte>& dg : parts) {
        dg = rewrapped(dg, [](SnapshotPartHeader& h) { h.tick_ns += k_test_tick_ns; });
    }
    SnapshotBaselines const baselines;
    EXPECT_THROW((void)baselines.decodeParts(parts), std::runtime_error);
}

TEST(SnapshotBaselinesPartsTest, ThrowsWhenAPartHeaderDoesNotDecode) {
    Datagrams const parts = threeOrMoreParts();
    SnapshotBaselines const baselines;
    std::vector<std::byte> cut_header = parts[1];
    cut_header.resize(4);
    for (std::vector<std::byte> const& bad :
         {encodeSnapshotAck(10), std::vector<std::byte>{}, cut_header}) {
        Datagrams changed = parts;
        changed[1] = bad;
        EXPECT_THROW((void)baselines.decodeParts(changed), std::runtime_error);
    }
}

TEST(SnapshotBaselinesPartsTest, ThrowsOnACutShortDelta) {
    WorldState const w0 = worldAt(10, {1, 2});
    WorldState const w1 = worldAt(15, {1, 2});
    SnapshotBaselines baselines;
    baselines.remember({w0, k_lean, 0});
    Datagrams parts = deltaDatagram(w0, k_lean, w1, k_lean, 0);
    ASSERT_EQ(parts.size(), 1U);
    std::vector<std::byte> delta = decodeSnapshotPartDelta(parts[0]);
    ASSERT_FALSE(delta.empty());
    delta.pop_back();
    parts[0] = encodeSnapshotPart(decodeSnapshotPartHeader(parts[0]), delta);
    EXPECT_THROW((void)baselines.decodeParts(parts), std::runtime_error);
}

// decodeParts reads every part's delta as k_fields, so parts coded as k_bytes with a changed
// agent either throw or decode to something other than the target.
TEST(SnapshotBaselinesPartsTest, ByteCodedPartsWithAChangedAgentDoNotRebuildTheTarget) {
    SteppedPair const p = steppedPair();
    SnapshotSections const pv = k_lean | SnapshotSections::k_per_viewer;
    SnapshotRecords const base = snapshotRecords(p.base, pv);
    SnapshotRecords const target = snapshotRecords(p.target, pv);
    ASSERT_NE(base.sections[static_cast<std::size_t>(RecordSection::k_agents)],
              target.sections[static_cast<std::size_t>(RecordSection::k_agents)]);
    SnapshotBaselines baselines;
    baselines.remember({p.base, pv, 0});
    RecordDeltaMemo memo;
    std::vector<std::vector<std::byte>> const deltas =
        encodeRecordDeltaParts(base, target, AgentEntryCoding::k_bytes, memo, std::size_t{1} << 20);
    Datagrams parts;
    for (std::size_t i = 0; i < deltas.size(); ++i) {
        SnapshotPartHeader h;
        h.tick_ns = tickNs(p.target);
        h.base_tick_ns = tickNs(p.base);
        h.index = static_cast<std::uint8_t>(i);
        h.count = static_cast<std::uint8_t>(deltas.size());
        parts.push_back(encodeSnapshotPart(h, deltas[i]));
    }
    try {
        std::optional<ReceivedSnapshot> const got = baselines.decodeParts(parts);
        if (got.has_value()) {
            EXPECT_NE(serializeWorldState(got->world, pv), serializeWorldState(p.target, pv));
        }
    } catch (std::runtime_error const&) {
        SUCCEED() << "throwing is one of the two allowed outcomes";
    }
}

TEST(SnapshotBaselinesPartsTest, RememberingACompleteResultMakesALaterDeltaDecode) {
    SteppedPair const p = steppedSixteen();
    SnapshotBaselines baselines;
    std::optional<ReceivedSnapshot> const first =
        baselines.decodeParts(partsOf(nullptr, p.base, 1, 300));
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(first->complete);
    baselines.remember(*first);
    EXPECT_EQ(baselines.size(), 1U);
    expectWholePart(baselines.decodeParts(partsOf(&p.base, p.target, 2, k_tight)), p.target, 2);
}

// decode's joined records of a complete snapshot equal the records remember(ReceivedSnapshot)
// rebuilds from its world, so remembering either gives the same baseline: a following delta
// decodes the same through both.
TEST(SnapshotBaselinesTest, DecodedRecordsEqualTheRebuiltOnesAndServeAsTheSameBase) {
    for (SnapshotSections const m : {k_lean, SnapshotSections::k_full}) {
        for (Owner const owner : {Owner{}, Owner{2}}) {
            SnapshotSections const sections = owner ? m | SnapshotSections::k_per_viewer : m;
            WorldState const w0 = ownedWorldAt(10, {1, 2, 3});
            WorldState const w1 = ownedWorldAt(15, {1, 3, 4});
            SnapshotBaselines const empty;
            Datagrams const first = deltaParts(nullptr, sections, owner, w0, sections, owner, 3);
            std::vector<std::vector<std::byte> const*> pointers;
            for (std::vector<std::byte> const& part : first) pointers.push_back(&part);
            std::optional<DecodedSnapshot> decoded = empty.decode(pointers);
            ASSERT_TRUE(decoded.has_value());
            ASSERT_TRUE(decoded->snapshot.complete);
            EXPECT_EQ(decoded->records,
                      snapshotRecords(decoded->snapshot.world, decoded->snapshot.sections, nullptr,
                                      decoded->snapshot.owner));

            SnapshotBaselines rebuilt;
            rebuilt.remember(decoded->snapshot);
            SnapshotBaselines kept;
            kept.remember(tickNs(w0), std::move(decoded->records));
            EXPECT_TRUE(kept.holds(tickNs(w0)));
            EXPECT_FALSE(kept.holds(tickNs(w1)));
            Datagrams const next = deltaParts(&w0, sections, owner, w1, sections, owner, 4);
            std::optional<ReceivedSnapshot> const via_rebuilt = rebuilt.decodeParts(next);
            std::optional<ReceivedSnapshot> const via_kept = kept.decodeParts(next);
            ASSERT_TRUE(via_rebuilt.has_value());
            ASSERT_TRUE(via_kept.has_value());
            EXPECT_EQ(serializeWorldState(via_kept->world, sections),
                      serializeWorldState(via_rebuilt->world, sections));
            EXPECT_EQ(via_kept->owner, via_rebuilt->owner);
        }
    }
}

// --- Rounds base (withRoundSections and decodeParts with rounds_base_tick_ns) ---

/// \brief Records with distinct bytes in every part: head, tail and one record per section, each
///   tagged by `tag` and its section.
SnapshotRecords taggedRecords(int tag) {
    SnapshotRecords r;
    r.head = {static_cast<std::byte>(tag), std::byte{0xA0}};
    r.tail = {static_cast<std::byte>(tag), std::byte{0xB0}};
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        r.sections[s].push_back(
            SnapshotRecord{.key = static_cast<std::uint64_t>(tag * 10 + static_cast<int>(s)),
                           .bytes = {static_cast<std::byte>(tag), static_cast<std::byte>(s)}});
    }
    return r;
}

constexpr std::size_t k_projectiles = static_cast<std::size_t>(RecordSection::k_projectiles);
constexpr std::size_t k_explosions = static_cast<std::size_t>(RecordSection::k_explosions);

bool isRoundSection(std::size_t s) { return s == k_projectiles || s == k_explosions; }

TEST(WithRoundSectionsTest, TakesTheRoundSectionsFromRoundsAndEverythingElseFromBase) {
    SnapshotRecords const base = taggedRecords(1);
    SnapshotRecords const rounds = taggedRecords(2);
    SnapshotRecords const got = withRoundSections(base, rounds);
    EXPECT_EQ(got.head, base.head);
    EXPECT_EQ(got.tail, base.tail);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        SCOPED_TRACE(s);
        EXPECT_EQ(got.sections[s], isRoundSection(s) ? rounds.sections[s] : base.sections[s]);
    }
}

TEST(WithRoundSectionsTest, EmptyRoundSectionsEmptyTheResults) {
    SnapshotRecords rounds = taggedRecords(2);
    rounds.sections[k_projectiles].clear();
    rounds.sections[k_explosions].clear();
    SnapshotRecords const got = withRoundSections(taggedRecords(1), rounds);
    EXPECT_TRUE(got.sections[k_projectiles].empty());
    EXPECT_TRUE(got.sections[k_explosions].empty());
}

TEST(WithRoundSectionsTest, TheBasesRoundSectionsAreReplacedNotMerged) {
    SnapshotRecords base = taggedRecords(1);
    base.sections[k_projectiles].push_back(SnapshotRecord{.key = 99, .bytes = {std::byte{9}}});
    SnapshotRecords const rounds = taggedRecords(2);
    SnapshotRecords const got = withRoundSections(base, rounds);
    EXPECT_EQ(got.sections[k_projectiles], rounds.sections[k_projectiles]);
    EXPECT_EQ(got.sections[k_explosions], rounds.sections[k_explosions]);
}

TEST(WithRoundSectionsTest, TheRoundsHeadAgentsAndTailDoNotReachTheResult) {
    SnapshotRecords const base = taggedRecords(1);
    SnapshotRecords rounds = taggedRecords(2);
    rounds.sections[static_cast<std::size_t>(RecordSection::k_agents)].push_back(
        SnapshotRecord{.key = 77, .bytes = {std::byte{7}}});
    SnapshotRecords const got = withRoundSections(base, rounds);
    EXPECT_EQ(got.head, base.head);
    EXPECT_EQ(got.tail, base.tail);
    EXPECT_EQ(got.sections[static_cast<std::size_t>(RecordSection::k_agents)],
              base.sections[static_cast<std::size_t>(RecordSection::k_agents)]);
}

constexpr SnapshotSections k_full_bits =
    SnapshotSections::k_full | SnapshotSections::k_per_viewer | SnapshotSections::k_expiry_ticks;

/// \brief Four moving agents and, from tick 5, four slow rounds high above them, stepped from
///   tick 0; the worlds at every tick.
std::map<int, WorldState> firingRun(int ticks) {
    GameMap const map = makeFlatMap();
    WorldState w;
    for (std::uint64_t id = 1; id <= 4; ++id) {
        w.agents.push_back(makeAgent(1500.0 * static_cast<double>(id), 3000.0, id));
    }
    std::map<int, WorldState> out;
    for (int t = 1; t <= ticks; ++t) {
        if (t == 5) {
            for (std::uint64_t id = 1; id <= 4; ++id) {
                ProjectileState p;
                p.spawn.id = 100 + id;
                p.spawn.owner = id;
                p.spawn.spawn_timestamp = w.tick;
                p.live.position =
                    Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(2000 * id)),
                                           0 * mm, exactLengthFromMm(40'000)};
                p.spawn.origin = p.live.position;
                p.live.prev_position = p.live.position;
                p.live.velocity = Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 4000 * mm / s};
                w.projectiles.push_back(p);
            }
        }
        WorldInput in;
        for (std::size_t i = 0; i < w.agents.size(); ++i) in.agent_inputs.push_back(botInput(t));
        w = stepWorld(w, in, map);
        out[t] = w;
    }
    return out;
}

/// The run's rounds snapshot F, the lean base A and the full target T, T at least ten ticks
/// after F, F's projectiles still in flight at T.
struct RoundsRun {
    WorldState rounds;
    WorldState lean;
    WorldState target;
};

RoundsRun roundsRun() {
    std::map<int, WorldState> const run = firingRun(40);
    return {run.at(25), run.at(33), run.at(36)};
}

SnapshotRecords fullRecords(WorldState const& w) {
    return snapshotRecords(w, k_full_bits, nullptr, k_part_owner);
}

/// \brief `target`'s full records as parts against withRoundSections(lean records of `lean`,
///   full records of `rounds`), the header naming both.
Datagrams roundsParts(RoundsRun const& r, std::size_t limit) {
    RecordDeltaMemo memo;
    std::vector<std::vector<std::byte>> const deltas =
        encodeRecordDeltaParts(withRoundSections(partRecords(r.lean), fullRecords(r.rounds)),
                               fullRecords(r.target), AgentEntryCoding::k_fields, memo, limit);
    Datagrams out;
    for (std::size_t i = 0; i < deltas.size(); ++i) {
        SnapshotPartHeader h;
        h.tick_ns = tickNs(r.target);
        h.base_tick_ns = tickNs(r.lean);
        h.rounds_base_tick_ns = tickNs(r.rounds);
        h.actions_received = 3;
        h.index = static_cast<std::uint8_t>(i);
        h.count = static_cast<std::uint8_t>(deltas.size());
        out.push_back(encodeSnapshotPart(h, deltas[i]));
    }
    return out;
}

TEST(SnapshotBaselinesRoundsTest, TheRunHasRoundsInFlightFromFToT) {
    RoundsRun const r = roundsRun();
    SnapshotRecords const f = fullRecords(r.rounds);
    SnapshotRecords const t = fullRecords(r.target);
    ASSERT_FALSE(f.sections[k_projectiles].empty());
    bool shared = false;
    for (SnapshotRecord const& a : f.sections[k_projectiles]) {
        for (SnapshotRecord const& b : t.sections[k_projectiles]) shared |= a.key == b.key;
    }
    EXPECT_TRUE(shared) << "the fixture needs a round of F still in flight at T";
    EXPECT_TRUE(partRecords(r.lean).sections[k_projectiles].empty()) << "A is lean";
}

TEST(SnapshotBaselinesRoundsTest, ARoundsBaseMakesTheDeltaSmallerAndBothDecodeToTheTarget) {
    RoundsRun const r = roundsRun();
    SnapshotRecords const lean = partRecords(r.lean);
    SnapshotRecords const composed = withRoundSections(lean, fullRecords(r.rounds));
    SnapshotRecords const target = fullRecords(r.target);
    std::vector<std::byte> const with_rounds =
        encodeRecordDelta(composed, target, AgentEntryCoding::k_fields);
    std::vector<std::byte> const lean_only =
        encodeRecordDelta(lean, target, AgentEntryCoding::k_fields);
    EXPECT_LT(with_rounds.size(), lean_only.size());
    EXPECT_EQ(decodeRecordDelta(composed, with_rounds, AgentEntryCoding::k_fields), target);
    EXPECT_EQ(decodeRecordDelta(lean, lean_only, AgentEntryCoding::k_fields), target);
}

/// \brief Baselines holding `r`'s lean A and full F, as the selected ones of them.
SnapshotBaselines baselinesWith(RoundsRun const& r, bool lean, bool rounds) {
    SnapshotBaselines b;
    if (lean) b.remember(tickNs(r.lean), partRecords(r.lean));
    if (rounds) b.remember(tickNs(r.rounds), fullRecords(r.rounds));
    return b;
}

TEST(SnapshotBaselinesRoundsTest, BaseAndRoundsBaseHeldDecodeExactlyTheTarget) {
    RoundsRun const r = roundsRun();
    SnapshotBaselines const b = baselinesWith(r, true, true);
    for (std::size_t const limit : {std::size_t{1} << 20, k_tight}) {
        SCOPED_TRACE(limit);
        std::optional<ReceivedSnapshot> const got = b.decodeParts(roundsParts(r, limit));
        ASSERT_TRUE(got.has_value());
        EXPECT_TRUE(got->complete);
        EXPECT_EQ(got->sections, k_full_bits);
        EXPECT_EQ(worldSignature(got->world), worldSignature(viewedBy(r.target, k_part_owner)));
        EXPECT_EQ(serializeWorldState(got->world, k_full_bits),
                  serializeWorldState(viewedBy(r.target, k_part_owner), k_full_bits));
    }
}

TEST(SnapshotBaselinesRoundsTest, AnUnheldRoundsBaseIsNullopt) {
    RoundsRun const r = roundsRun();
    EXPECT_FALSE(baselinesWith(r, true, false).decodeParts(roundsParts(r, k_tight)).has_value());
}

TEST(SnapshotBaselinesRoundsTest, AnUnheldBaseWithTheRoundsBaseHeldIsNullopt) {
    RoundsRun const r = roundsRun();
    EXPECT_FALSE(baselinesWith(r, false, true).decodeParts(roundsParts(r, k_tight)).has_value());
}

TEST(SnapshotBaselinesRoundsTest, PartsDisagreeingOnlyOnTheRoundsBaseThrow) {
    RoundsRun const r = roundsRun();
    Datagrams parts = roundsParts(r, k_tight);
    ASSERT_GE(parts.size(), 2U);
    SnapshotBaselines b = baselinesWith(r, true, true);
    b.remember(tickNs(r.rounds) + k_test_tick_ns, fullRecords(r.rounds));  // held either way
    Datagrams other = parts;
    other[1] = rewrapped(parts[1],
                         [](SnapshotPartHeader& h) { *h.rounds_base_tick_ns += k_test_tick_ns; });
    EXPECT_THROW((void)b.decodeParts(other), std::runtime_error);
    Datagrams absent = parts;
    absent[1] = rewrapped(parts[1], [](SnapshotPartHeader& h) { h.rounds_base_tick_ns.reset(); });
    EXPECT_THROW((void)b.decodeParts(absent), std::runtime_error);
}

// --- Uplink slack (uplink_slack_ticks) ---

/// \brief `parts` with every header's uplink_slack_ticks set to `slack`.
Datagrams withSlack(Datagrams parts, std::optional<std::int8_t> slack) {
    for (std::vector<std::byte>& dg : parts) {
        dg = rewrapped(dg, [&](SnapshotPartHeader& h) { h.uplink_slack_ticks = slack; });
    }
    return parts;
}

TEST(SnapshotBaselinesUplinkSlackTest, PartsAgreeingOnTheSlackGiveItInTheSnapshot) {
    SnapshotBaselines const baselines;
    for (std::optional<std::int8_t> const slack :
         {std::optional<std::int8_t>{}, std::optional<std::int8_t>{0},
          std::optional<std::int8_t>{-5}, std::optional<std::int8_t>{127},
          std::optional<std::int8_t>{-127}}) {
        SCOPED_TRACE(slack ? int{*slack} : 999);
        Datagrams const parts = withSlack(threeOrMoreParts(), slack);
        std::optional<ReceivedSnapshot> const whole = baselines.decodeParts(parts);
        ASSERT_TRUE(whole.has_value());
        EXPECT_TRUE(whole->complete);
        EXPECT_EQ(whole->uplink_slack_ticks, slack);
        // A partial decode (part 0 alone) reports the same header value.
        std::optional<ReceivedSnapshot> const partial =
            baselines.decodeParts(Datagrams{parts.front()});
        ASSERT_TRUE(partial.has_value());
        EXPECT_FALSE(partial->complete);
        EXPECT_EQ(partial->uplink_slack_ticks, slack);
    }
}

TEST(SnapshotBaselinesUplinkSlackTest, PartsDisagreeingOnTheSlackThrow) {
    SnapshotBaselines const baselines;
    struct Pair {
        std::optional<std::int8_t> most;
        std::optional<std::int8_t> one;
    };
    for (Pair const p : {Pair{std::nullopt, 3}, Pair{3, std::nullopt}, Pair{3, 4}, Pair{-1, 1}}) {
        Datagrams changed = withSlack(threeOrMoreParts(), p.most);
        changed[1] =
            rewrapped(changed[1], [&](SnapshotPartHeader& h) { h.uplink_slack_ticks = p.one; });
        EXPECT_THROW((void)baselines.decodeParts(changed), std::runtime_error);
    }
}

}  // namespace
}  // namespace unbound
