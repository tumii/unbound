/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using S = SnapshotSections;

constexpr S k_net = S::k_full | S::k_per_viewer | S::k_expiry_ticks;

/// Two agents (ids 1 and 2) stepped a few ticks on the flat map, so every field is sim-made.
WorldState steppedWorld(int ticks = 4) {
    GameMap const map = makeFlatMap();
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 3000.0, 1));
    w.agents.push_back(makeAgent(4000.0, 3500.0, 2));
    for (int t = 1; t <= ticks; ++t) {
        WorldInput in;
        in.agent_inputs.push_back(egoInput(t));
        in.agent_inputs.push_back(botInput(t));
        w = stepWorld(w, in, map);
    }
    return w;
}

Bytes const& agentBytes(SnapshotRecords const& r, std::size_t i) {
    return r.sections[static_cast<std::size_t>(RecordSection::k_agents)].at(i).bytes;
}

std::int64_t readI64(Bytes const& b, std::size_t at) {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(b.at(at + i))) << (8 * i);
    }
    return static_cast<std::int64_t>(v);
}

void writeI64(Bytes& b, std::size_t at, std::int64_t value) {
    auto v = static_cast<std::uint64_t>(value);
    for (std::size_t i = 0; i < 8; ++i)
        b.at(at + i) = static_cast<std::byte>((v >> (8 * i)) & 0xFF);
}

/// The layout of `bytes` must exist, tile the record, and read back `agent`'s position and
/// velocity at `position` and `velocity`.
AgentRecordLayout expectWellFormed(S sections, Bytes const& bytes, PlayerState const& agent) {
    std::optional<AgentRecordLayout> const layout = agentRecordLayout(sections, bytes);
    EXPECT_TRUE(layout.has_value());
    if (!layout.has_value()) return {};
    std::uint32_t at = 0;
    for (WireField const& f : layout->fields) {
        EXPECT_EQ(f.offset, at);
        EXPECT_TRUE(f.width == 1 || f.width == 2 || f.width == 4 || f.width == 8) << int{f.width};
        at += f.width;
    }
    EXPECT_EQ(at, bytes.size());
    EXPECT_LT(layout->velocity + 2, layout->fields.size());
    if (layout->velocity + 2 >= layout->fields.size()) return *layout;
    auto field = [&](std::size_t i) { return layout->fields[i]; };
    for (std::size_t a = 0; a < 3; ++a) {
        EXPECT_EQ(field(layout->position + a).width, 8);
        EXPECT_EQ(field(layout->velocity + a).width, 8);
    }
    auto const& pos = agent.live.body.position;
    auto const& vel = agent.live.body.velocity;
    EXPECT_EQ(readI64(bytes, field(layout->position).offset), toMillimeters(pos.x));
    EXPECT_EQ(readI64(bytes, field(layout->position + 1).offset), toMillimeters(pos.y));
    EXPECT_EQ(readI64(bytes, field(layout->position + 2).offset), toMillimeters(pos.z));
    EXPECT_EQ(readI64(bytes, field(layout->velocity).offset), vel.x.numerical_value_in(mm / s));
    EXPECT_EQ(readI64(bytes, field(layout->velocity + 1).offset), vel.y.numerical_value_in(mm / s));
    EXPECT_EQ(readI64(bytes, field(layout->velocity + 2).offset), vel.z.numerical_value_in(mm / s));
    return *layout;
}

// ---- readSnapshotHead ----

TEST(ReadSnapshotHeadTest, ReadsTheSectionsAndTickOfEveryHead) {
    WorldState w = steppedWorld();
    for (std::int64_t tick_ns : {std::int64_t{0}, 7 * k_physics_tick_ns, 300 * k_physics_tick_ns}) {
        w.tick = tickFromNanos(tick_ns);
        for (S sections : {S::k_agents_only, k_net, S::k_full | S::k_loadouts}) {
            SnapshotRecords const r = snapshotRecords(w, sections, nullptr, 1);
            EXPECT_EQ(readSnapshotHead(r.head), (SnapshotHead{sections, tick_ns}))
                << int{static_cast<std::uint8_t>(sections)} << " " << tick_ns;
        }
    }
}

TEST(ReadSnapshotHeadTest, FourteenBytesSufficeAndThirteenOrNoneDoNot) {
    WorldState w = steppedWorld();
    w.tick = tickFromNanos(9 * k_physics_tick_ns);
    Bytes const head = snapshotRecords(w, k_net, nullptr, 1).head;
    ASSERT_GE(head.size(), 14u);
    std::span<std::byte const> const all(head);
    EXPECT_EQ(readSnapshotHead(all.first(14)), (SnapshotHead{k_net, 9 * k_physics_tick_ns}));
    EXPECT_EQ(readSnapshotHead(all.first(13)), std::nullopt);
    EXPECT_EQ(readSnapshotHead(all.first(0)), std::nullopt);
}

TEST(ReadSnapshotHeadTest, AWrongMagicOrVersionDoesNotRead) {
    Bytes const head = snapshotRecords(steppedWorld(), k_net, nullptr, 1).head;
    ASSERT_TRUE(readSnapshotHead(head).has_value());
    Bytes magic = head;
    magic[0] ^= std::byte{0xFF};
    EXPECT_EQ(readSnapshotHead(magic), std::nullopt);
    Bytes version = head;
    version[4] = static_cast<std::byte>(k_snapshot_format_version + 1);
    EXPECT_EQ(readSnapshotHead(version), std::nullopt);
}

// ---- agentRecordLayout: classes ----

TEST(AgentRecordLayoutTest, PublicAndOwnerFormsTileAndReadBackTheBody) {
    WorldState w = steppedWorld();
    for (bool aim : {false, true}) {
        if (aim) {
            w.agents[0].live.look.aim_target =
                Vec3Point<ExactLength>{1234 * mm, -55 * mm, 4321 * mm};
        } else {
            w.agents[0].live.look.aim_target.reset();
        }
        SnapshotRecords const r = snapshotRecords(w, k_net, nullptr, 1);
        AgentRecordLayout const owner = expectWellFormed(k_net, agentBytes(r, 0), w.agents[0]);
        AgentRecordLayout const pub = expectWellFormed(k_net, agentBytes(r, 1), w.agents[1]);
        EXPECT_EQ(owner.velocity - owner.position, 6u) << aim;
        EXPECT_EQ(pub.velocity - pub.position, 3u) << aim;
    }
}

TEST(AgentRecordLayoutTest, WithoutPerViewerTheRecordIsTheOwnerForm) {
    WorldState const w = steppedWorld();
    SnapshotRecords const r = snapshotRecords(w, S::k_full);
    for (std::size_t i = 0; i < 2; ++i) {
        AgentRecordLayout const l = expectWellFormed(S::k_full, agentBytes(r, i), w.agents[i]);
        EXPECT_EQ(l.velocity - l.position, 6u);
    }
}

TEST(AgentRecordLayoutTest, LoadoutsTileAndReadBackTheBody) {
    WorldState const w = steppedWorld();
    for (S sections : {S::k_full | S::k_loadouts, k_net | S::k_loadouts}) {
        SnapshotRecords const r = snapshotRecords(w, sections, nullptr, 1);
        for (std::size_t i = 0; i < 2; ++i)
            expectWellFormed(sections, agentBytes(r, i), w.agents[i]);
    }
}

TEST(AgentRecordLayoutTest, EveryPivotCountTilesTheRecord) {
    WorldState w = steppedWorld();
    for (std::uint8_t n = 0; n <= k_rope_max_pivots; ++n) {
        w.agents[0].live.grapple.pivot_count = n;
        w.agents[1].live.grapple.pivot_count = n;
        SnapshotRecords const r = snapshotRecords(w, k_net, nullptr, 1);
        for (std::size_t i = 0; i < 2; ++i) expectWellFormed(k_net, agentBytes(r, i), w.agents[i]);
    }
}

TEST(AgentRecordLayoutTest, OptionalDamageAndLaserMarkTileTheRecord) {
    for (bool damage : {false, true}) {
        for (bool mark : {false, true}) {
            WorldState w = steppedWorld();
            for (PlayerState& a : w.agents) {
                if (damage) a.live.vitals.last_damage = tickFromNanos(2 * k_physics_tick_ns);
                if (!damage) a.live.vitals.last_damage.reset();
                if (mark) a.live.look.laser_mark = 2;
                if (!mark) a.live.look.laser_mark.reset();
            }
            SnapshotRecords const r = snapshotRecords(w, k_net, nullptr, 1);
            for (std::size_t i = 0; i < 2; ++i) {
                expectWellFormed(k_net, agentBytes(r, i), w.agents[i]);
            }
        }
    }
}

// ---- agentRecordLayout: relations ----

TEST(AgentRecordLayoutTest, ExpiryTicksChangeNoField) {
    WorldState const w = steppedWorld();
    S const plain = S::k_full | S::k_per_viewer;
    SnapshotRecords const a = snapshotRecords(w, plain, nullptr, 1);
    SnapshotRecords const b = snapshotRecords(w, plain | S::k_expiry_ticks, nullptr, 1);
    for (std::size_t i = 0; i < 2; ++i) {
        auto const la = agentRecordLayout(plain, agentBytes(a, i));
        auto const lb = agentRecordLayout(plain | S::k_expiry_ticks, agentBytes(b, i));
        ASSERT_TRUE(la.has_value());
        ASSERT_TRUE(lb.has_value());
        EXPECT_EQ(la->fields, lb->fields);
    }
}

TEST(AgentRecordLayoutTest, PublicAndOwnerRecordsOfOneAgentHaveDifferentFields) {
    WorldState const w = steppedWorld();
    auto const owner =
        agentRecordLayout(k_net, agentBytes(snapshotRecords(w, k_net, nullptr, 1), 0));
    auto const pub = agentRecordLayout(k_net, agentBytes(snapshotRecords(w, k_net, nullptr, 2), 0));
    ASSERT_TRUE(owner.has_value());
    ASSERT_TRUE(pub.has_value());
    EXPECT_NE(owner->fields, pub->fields);
}

TEST(AgentRecordLayoutTest, APivotChangesTheLayout) {
    WorldState w = steppedWorld();
    w.agents[0].live.grapple.pivot_count = 0;
    auto const none =
        agentRecordLayout(k_net, agentBytes(snapshotRecords(w, k_net, nullptr, 1), 0));
    w.agents[0].live.grapple.pivot_count = 1;
    auto const one = agentRecordLayout(k_net, agentBytes(snapshotRecords(w, k_net, nullptr, 1), 0));
    ASSERT_TRUE(none.has_value());
    ASSERT_TRUE(one.has_value());
    EXPECT_NE(*none, *one);
}

// ---- agentRecordLayout: rejects ----

TEST(AgentRecordLayoutTest, AnEmptyCutOrOverlongRecordHasNoLayout) {
    Bytes const rec = agentBytes(snapshotRecords(steppedWorld(), k_net, nullptr, 1), 0);
    ASSERT_TRUE(agentRecordLayout(k_net, rec).has_value());
    EXPECT_EQ(agentRecordLayout(k_net, Bytes{}), std::nullopt);
    EXPECT_EQ(agentRecordLayout(k_net, std::span<std::byte const>(rec).first(rec.size() - 1)),
              std::nullopt);
    Bytes longer = rec;
    longer.push_back(std::byte{0});
    EXPECT_EQ(agentRecordLayout(k_net, longer), std::nullopt);
}

TEST(AgentRecordLayoutTest, AFormByteOfTwoHasNoLayout) {
    Bytes rec = agentBytes(snapshotRecords(steppedWorld(), k_net, nullptr, 1), 0);
    rec[0] = std::byte{2};
    EXPECT_EQ(agentRecordLayout(k_net, rec), std::nullopt);
}

TEST(AgentRecordLayoutTest, ASuitByteAtTheSuitCountHasNoLayout) {
    // The suit byte is the one byte two records differing only in suit_type differ in.
    WorldState w = steppedWorld();
    Bytes const light = agentBytes(snapshotRecords(w, k_net, nullptr, 1), 0);
    w.agents[0].spawn.suit_type = suit::SuitType::k_medium;
    Bytes const medium = agentBytes(snapshotRecords(w, k_net, nullptr, 1), 0);
    ASSERT_EQ(light.size(), medium.size());
    std::vector<std::size_t> differing;
    for (std::size_t i = 0; i < light.size(); ++i) {
        if (light[i] != medium[i]) differing.push_back(i);
    }
    ASSERT_EQ(differing.size(), 1u);
    Bytes bad = medium;
    bad[differing[0]] = static_cast<std::byte>(suit::SuitType::k_count);
    EXPECT_EQ(agentRecordLayout(k_net, bad), std::nullopt);
}

TEST(AgentRecordLayoutTest, APositionBeyondTheWireBoundHasNoLayout) {
    Bytes rec = agentBytes(snapshotRecords(steppedWorld(), k_net, nullptr, 1), 0);
    auto const layout = agentRecordLayout(k_net, rec);
    ASSERT_TRUE(layout.has_value());
    for (std::size_t a = 0; a < 3; ++a) {
        Bytes at_bound = rec;
        writeI64(at_bound, layout->fields[layout->position + a].offset, k_max_wire_coordinate_mm);
        EXPECT_TRUE(agentRecordLayout(k_net, at_bound).has_value()) << a;
        Bytes beyond = rec;
        writeI64(beyond, layout->fields[layout->position + a].offset, k_max_wire_coordinate_mm + 1);
        EXPECT_EQ(agentRecordLayout(k_net, beyond), std::nullopt) << a;
    }
}

}  // namespace
}  // namespace unbound
