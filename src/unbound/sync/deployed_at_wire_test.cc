/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// AgentMelee::deployed_at on the snapshot wire (serialization.hpp): exact round trips in every
// form, agentRecordLayout over the records that carry it, and a stepped lance deploy end to end.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using S = SnapshotSections;
using Bytes = std::vector<std::byte>;

constexpr std::uint64_t k_owner = 2;

struct MeleeCase {
    std::uint64_t id;
    bool deployed;
    std::optional<TickPoint> deployed_at;
};

// nullopt and set, each with deployed true and false.
std::vector<MeleeCase> cases() {
    TickPoint const t = tickFromNanos(37 * k_physics_tick_ns);
    return {{1, false, std::nullopt}, {k_owner, true, t}, {3, false, t}, {4, true, std::nullopt}};
}

WorldState worldWithCases() {
    WorldState w;
    w.tick = tickFromNanos(40 * k_physics_tick_ns);
    double x = 0.0;
    for (MeleeCase const& c : cases()) {
        PlayerState a = makeAgent(x, 1000.0, c.id);
        a.live.melee.deployed = c.deployed;
        a.live.melee.deployed_at = c.deployed_at;
        w.agents.push_back(a);
        x += 3000.0;
    }
    return w;
}

int maskInt(S mask) { return int{static_cast<std::uint8_t>(mask)}; }

// Full and agents only, each as a plain and as a per-viewer snapshot.
std::vector<S> masks() {
    return {S::k_full, S::k_agents_only, S::k_full | S::k_per_viewer,
            S::k_agents_only | S::k_per_viewer};
}

void expectMeleeMatches(WorldState const& restored, S mask) {
    std::vector<MeleeCase> const want = cases();
    ASSERT_EQ(restored.agents.size(), want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        AgentMelee const& m = restored.agents[i].live.melee;
        EXPECT_EQ(restored.agents[i].spawn.agent_id, want[i].id);
        EXPECT_EQ(m.deployed, want[i].deployed) << i << " mask " << maskInt(mask);
        EXPECT_EQ(m.deployed_at, want[i].deployed_at) << i << " mask " << maskInt(mask);
    }
}

TEST(DeployedAtWireTest, RoundTripsThroughSerializeWorldStateInEveryForm) {
    WorldState const w = worldWithCases();
    for (S mask : masks()) {
        expectMeleeMatches(deserializeWorldState(serializeWorldState(w, mask, nullptr, k_owner)),
                           mask);
    }
}

TEST(DeployedAtWireTest, PlainSnapshotReEncodesToTheSameBytes) {
    WorldState const w = worldWithCases();
    for (S mask : {S::k_full, S::k_agents_only}) {
        Bytes const bytes = serializeWorldState(w, mask);
        EXPECT_EQ(serializeWorldState(deserializeWorldState(bytes), mask), bytes) << maskInt(mask);
    }
}

TEST(DeployedAtWireTest, RoundTripsThroughSnapshotRecordsInEveryForm) {
    WorldState const w = worldWithCases();
    for (S mask : masks()) {
        SnapshotRecords const r = snapshotRecords(w, mask, nullptr, k_owner);
        expectMeleeMatches(deserializeWorldState(joinSnapshotRecords(r)), mask);
    }
}

TEST(DeployedAtWireTest, PerViewerFixtureHasOneOwnerRecordAndPublicOthers) {
    WorldState const w = worldWithCases();
    SnapshotRecords const r = snapshotRecords(w, S::k_full | S::k_per_viewer, nullptr, k_owner);
    auto const& agents = r.sections[static_cast<std::size_t>(RecordSection::k_agents)];
    ASSERT_EQ(agents.size(), cases().size());
    for (std::size_t i = 0; i < agents.size(); ++i) {
        ASSERT_FALSE(agents[i].bytes.empty());
        EXPECT_EQ(agents[i].bytes[0], static_cast<std::byte>(cases()[i].id == k_owner ? 1 : 0))
            << i;
    }
}

std::int64_t readI64(Bytes const& b, std::size_t at) {
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(b.at(at + i))) << (8 * i);
    }
    return static_cast<std::int64_t>(v);
}

TEST(DeployedAtWireTest, AgentRecordLayoutReadsEveryRecordAndFindsTheBody) {
    WorldState const w = worldWithCases();
    for (S mask : masks()) {
        SnapshotRecords const r = snapshotRecords(w, mask, nullptr, k_owner);
        auto const& agents = r.sections[static_cast<std::size_t>(RecordSection::k_agents)];
        ASSERT_EQ(agents.size(), w.agents.size());
        for (std::size_t i = 0; i < agents.size(); ++i) {
            std::optional<AgentRecordLayout> const l = agentRecordLayout(mask, agents[i].bytes);
            ASSERT_TRUE(l.has_value()) << i << " mask " << maskInt(mask);
            ASSERT_LT(l->velocity + 2, l->fields.size());
            auto const& pos = w.agents[i].live.body.position;
            auto const& vel = w.agents[i].live.body.velocity;
            auto at = [&](std::size_t f) { return readI64(agents[i].bytes, l->fields[f].offset); };
            EXPECT_EQ(at(l->position), toMillimeters(pos.x)) << i;
            EXPECT_EQ(at(l->position + 1), toMillimeters(pos.y)) << i;
            EXPECT_EQ(at(l->position + 2), toMillimeters(pos.z)) << i;
            EXPECT_EQ(at(l->velocity), vel.x.numerical_value_in(mm / s)) << i;
            EXPECT_EQ(at(l->velocity + 1), vel.y.numerical_value_in(mm / s)) << i;
            EXPECT_EQ(at(l->velocity + 2), vel.z.numerical_value_in(mm / s)) << i;
        }
    }
}

// Smoke: a lance deploy pressed on tick T and held on T+1, through stepWorld and the codec.
TEST(DeployedAtWireTest, SteppedLanceDeployCarriesItsCommitTickThroughASnapshot) {
    GameMap const map = flatFloor();
    WorldState w;
    PlayerState a = makeAgent(0.0, 0.0, 7);
    a.live.body.grounded = true;
    a.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_speed_lance;
    w.agents.push_back(a);
    WorldInput idle;
    idle.agent_inputs.push_back(PlayerInputState{});
    for (int t = 0; t < 3; ++t) w = stepWorld(w, idle, map);

    PlayerInputState pressed;
    pressed.intents.melee_pressed = true;
    pressed.controls.melee_held = true;
    WorldInput press;
    press.agent_inputs.emplace_back(pressed);
    w = stepWorld(w, press, map);
    TickPoint const t_press = w.tick;
    ASSERT_EQ(w.agents.size(), 1u);
    ASSERT_TRUE(w.agents[0].live.melee.deployed);

    PlayerInputState held;
    held.controls.melee_held = true;
    WorldInput hold;
    hold.agent_inputs.emplace_back(held);
    w = stepWorld(w, hold, map);
    ASSERT_EQ(w.agents.size(), 1u);
    EXPECT_TRUE(w.agents[0].live.melee.deployed);
    EXPECT_EQ(w.agents[0].live.melee.deployed_at, std::optional{t_press});

    Bytes const bytes = serializeWorldState(w);
    WorldState const decoded = deserializeWorldState(bytes);
    ASSERT_EQ(decoded.agents.size(), 1u);
    EXPECT_EQ(decoded.agents[0].live.melee.deployed, w.agents[0].live.melee.deployed);
    EXPECT_EQ(decoded.agents[0].live.melee.deployed_at, w.agents[0].live.melee.deployed_at);
    EXPECT_EQ(serializeWorldState(decoded), bytes);
}

}  // namespace
}  // namespace unbound
