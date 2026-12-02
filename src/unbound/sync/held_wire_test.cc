/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/world.hpp"

// look.held on the wire: one u16 right after laser_on in every agent record.
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using S = SnapshotSections;

constexpr S k_net = S::k_full | S::k_per_viewer | S::k_expiry_ticks;

HeldControls allHeld(std::int8_t thrust) {
    return HeldControls{.move_left = true,
                        .move_right = true,
                        .move_forward = true,
                        .move_back = true,
                        .jet_held = true,
                        .thrust_z = thrust,
                        .ski_held = true,
                        .attach_held = true,
                        .fire_held = true,
                        .melee_held = true};
}

/// Two agents (ids 1 and 2) stepped a few ticks on the flat map, so every field is sim-made.
WorldState steppedWorld() {
    GameMap const map = makeFlatMap();
    WorldState w;
    w.agents.push_back(makeAgent(0.0, 3000.0, 1));
    w.agents.push_back(makeAgent(4000.0, 3500.0, 2));
    for (int t = 1; t <= 4; ++t) {
        WorldInput in;
        in.agent_inputs.push_back(egoInput(t));
        in.agent_inputs.push_back(botInput(t));
        w = stepWorld(w, in, map);
    }
    return w;
}

void setHeld(WorldState* w, HeldControls const& held) {
    for (PlayerState& a : w->agents) a.live.look.held = held;
}

PlayerState const& byId(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "no agent " << id;
    return w.agents.at(0);
}

Bytes& agentBytes(SnapshotRecords& r, std::size_t i) {
    return r.sections[static_cast<std::size_t>(RecordSection::k_agents)].at(i).bytes;
}

/// The indices of the fields of `layout` holding a byte where `a` and `b` differ.
std::vector<std::size_t> differingFields(AgentRecordLayout const& layout, Bytes const& a,
                                         Bytes const& b) {
    std::vector<std::size_t> out;
    for (std::size_t f = 0; f < layout.fields.size(); ++f) {
        WireField const& wf = layout.fields[f];
        for (std::uint32_t i = wf.offset; i < wf.offset + wf.width; ++i) {
            if (a.at(i) != b.at(i)) {
                out.push_back(f);
                break;
            }
        }
    }
    return out;
}

/// The one field of record `i` (k_net, owner 1) that changes when every agent's held changes.
std::optional<std::size_t> heldField(WorldState w, std::size_t i) {
    setHeld(&w, HeldControls{});
    SnapshotRecords none = snapshotRecords(w, k_net, nullptr, 1);
    setHeld(&w, allHeld(1));
    SnapshotRecords all = snapshotRecords(w, k_net, nullptr, 1);
    auto const layout = agentRecordLayout(k_net, agentBytes(none, i));
    if (!layout.has_value()) return std::nullopt;
    std::vector<std::size_t> const f =
        differingFields(*layout, agentBytes(none, i), agentBytes(all, i));
    if (f.size() != 1) return std::nullopt;
    return f[0];
}

void writeU16(Bytes& b, std::size_t at, std::uint16_t v) {
    b.at(at) = static_cast<std::byte>(v & 0xFF);
    b.at(at + 1) = static_cast<std::byte>(v >> 8);
}

// ---- round trip ----

TEST(HeldWireTest, RoundTripsInOwnerAndPublicForms) {
    for (HeldControls const& h : {HeldControls{}, allHeld(1), allHeld(-1)}) {
        WorldState w = steppedWorld();
        setHeld(&w, h);
        for (S sections : {k_net, S::k_full}) {
            WorldState const back =
                deserializeWorldState(serializeWorldState(w, sections, nullptr, 1));
            ASSERT_EQ(back.agents.size(), 2u);
            EXPECT_EQ(byId(back, 1).live.look.held, h) << int{h.thrust_z};
            EXPECT_EQ(byId(back, 2).live.look.held, h) << int{h.thrust_z};
        }
    }
}

TEST(HeldWireTest, EachLevelAloneRoundTrips) {
    std::vector<HeldControls> cases;
    for (int m = 0; m < 11; ++m) {
        HeldControls h;
        switch (m) {
            case 0:
                h.move_left = true;
                break;
            case 1:
                h.move_right = true;
                break;
            case 2:
                h.move_forward = true;
                break;
            case 3:
                h.move_back = true;
                break;
            case 4:
                h.jet_held = true;
                break;
            case 5:
                h.ski_held = true;
                break;
            case 6:
                h.attach_held = true;
                break;
            case 7:
                h.fire_held = true;
                break;
            case 8:
                h.melee_held = true;
                break;
            case 9:
                h.thrust_z = 1;
                break;
            default:
                h.thrust_z = -1;
                break;
        }
        WorldState w = steppedWorld();
        setHeld(&w, h);
        WorldState const back = deserializeWorldState(serializeWorldState(w, k_net, nullptr, 1));
        EXPECT_EQ(byId(back, 1).live.look.held, h) << m;
        EXPECT_EQ(byId(back, 2).live.look.held, h) << m;
    }
}

TEST(HeldWireTest, AnOutOfRangeThrustIsWrittenAsZero) {
    WorldState w = steppedWorld();
    setHeld(&w, allHeld(5));
    WorldState const back = deserializeWorldState(serializeWorldState(w, k_net, nullptr, 1));
    EXPECT_EQ(byId(back, 1).live.look.held, allHeld(0));
    EXPECT_EQ(byId(back, 2).live.look.held, allHeld(0));
}

// ---- layout ----

TEST(HeldWireTest, TheFieldAfterLaserOnIsTheWidthTwoHeldField) {
    for (std::size_t i = 0; i < 2; ++i) {  // 0: owner form, 1: public form
        WorldState w = steppedWorld();
        setHeld(&w, HeldControls{});
        for (PlayerState& a : w.agents) a.live.look.laser_on = false;
        SnapshotRecords off = snapshotRecords(w, k_net, nullptr, 1);
        for (PlayerState& a : w.agents) a.live.look.laser_on = true;
        SnapshotRecords on = snapshotRecords(w, k_net, nullptr, 1);
        auto const layout = agentRecordLayout(k_net, agentBytes(off, i));
        ASSERT_TRUE(layout.has_value()) << i;
        std::vector<std::size_t> const laser =
            differingFields(*layout, agentBytes(off, i), agentBytes(on, i));
        ASSERT_EQ(laser.size(), 1u) << i;
        EXPECT_EQ(layout->fields[laser[0]].width, 1) << i;
        std::optional<std::size_t> const held = heldField(w, i);
        ASSERT_TRUE(held.has_value()) << i;
        EXPECT_EQ(*held, laser[0] + 1) << i;
        EXPECT_EQ(layout->fields[*held].width, 2) << i;
    }
}

// ---- rejects ----

/// Record `i` of a k_net snapshot with every held default, its held u16 overwritten with `value`.
SnapshotRecords patchedHeld(std::size_t i, std::uint16_t value) {
    WorldState w = steppedWorld();
    setHeld(&w, HeldControls{});
    std::optional<std::size_t> const f = heldField(w, i);
    EXPECT_TRUE(f.has_value());
    SnapshotRecords r = snapshotRecords(w, k_net, nullptr, 1);
    if (!f.has_value()) return r;
    auto const layout = agentRecordLayout(k_net, agentBytes(r, i));
    EXPECT_TRUE(layout.has_value());
    if (!layout.has_value()) return r;
    writeU16(agentBytes(r, i), layout->fields[*f].offset, value);
    return r;
}

TEST(HeldWireTest, ADocumentedValueStillDecodes) {
    for (std::size_t i = 0; i < 2; ++i) {
        SnapshotRecords r = patchedHeld(i, std::uint16_t{1} << 9);  // thrust code 1
        EXPECT_TRUE(agentRecordLayout(k_net, agentBytes(r, i)).has_value()) << i;
        WorldState const back = deserializeWorldState(joinSnapshotRecords(r));
        HeldControls up;
        up.thrust_z = 1;
        EXPECT_EQ(back.agents.at(i).live.look.held, up) << i;
    }
}

TEST(HeldWireTest, ThrustCodeThreeIsRejected) {
    for (std::size_t i = 0; i < 2; ++i) {
        SnapshotRecords r = patchedHeld(i, std::uint16_t{3} << 9);
        EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error) << i;
        EXPECT_EQ(agentRecordLayout(k_net, agentBytes(r, i)), std::nullopt) << i;
    }
}

TEST(HeldWireTest, AnyHighBitIsRejected) {
    for (std::size_t i = 0; i < 2; ++i) {
        for (int bit = 11; bit <= 15; ++bit) {
            SnapshotRecords r = patchedHeld(i, static_cast<std::uint16_t>(1U << bit));
            EXPECT_THROW((void)deserializeWorldState(joinSnapshotRecords(r)), std::runtime_error)
                << i << " " << bit;
            EXPECT_EQ(agentRecordLayout(k_net, agentBytes(r, i)), std::nullopt) << i << " " << bit;
        }
    }
}

}  // namespace
}  // namespace unbound
