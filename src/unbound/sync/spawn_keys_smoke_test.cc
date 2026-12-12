/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: an explosive ground mine goes off under the agent standing on it and, a few ticks later, a
// rubber ground mine laid under a second agent, through stepWorld. A network snapshot's records are
// taken every tick from the first blast until the first explosion has expired and the patches have
// lived 100 ticks: every explosion and rubber patch keeps the key and bytes of its first tick, also
// after the first explosion leaves the world.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <tuple>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

PlayerState agentAt(std::uint64_t id, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_medium;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.position = pointAt(x_mm, 0, 0);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    return p;
}

/// An armed ground mine on the floor at `x_mm`; it detonates when an agent touches it.
DeployableState mineAt(std::uint64_t id, std::int64_t x_mm, weapon::PayloadType payload) {
    DeployableState mine;
    mine.spawn.id = id;
    mine.spawn.kind = DeployableKind::k_mine;
    mine.spawn.payload = payload;
    mine.spawn.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.live.center = pointAt(x_mm, 0, toMillimeters(mine.spawn.half_extents.z));
    mine.live.hitpoints = k_mine_hitpoints;
    mine.spawn.hitpoints_max = k_mine_hitpoints;
    mine.live.mine_armed = true;
    mine.live.mine_arm_remaining_ns = 0 * ns;
    return mine;
}

WorldInput idleInput(WorldState const& w) {
    WorldInput in;
    in.agent_inputs.assign(w.agents.size(), PlayerInputState{});
    return in;
}

/// What identifies an element in the world: its section, spawn time and position.
using Identity = std::tuple<int, std::int64_t, std::int64_t, std::int64_t, std::int64_t>;

Identity identityOf(Explosion const& e) {
    return {0, toNanos(e.spawn_timestamp), toMillimeters(e.position.x), toMillimeters(e.position.y),
            toMillimeters(e.position.z)};
}
Identity identityOf(RubberPatch const& p) {
    return {1, toNanos(p.spawn_tick), toMillimeters(p.center.x), toMillimeters(p.center.y),
            toMillimeters(p.center.z)};
}

TEST(SpawnKeysSmokeTest, ExplosionsAndPatchesKeepTheirKeysAndBytesWhileTheyLive) {
    constexpr int k_second_mine_delay_ticks = 5;
    constexpr int k_patch_ticks = 100;
    constexpr int k_max_ticks = 3000;
    SnapshotSections const mask = SnapshotSections::k_full | SnapshotSections::k_per_viewer |
                                  SnapshotSections::k_expiry_ticks;

    GameMap const map = flatFloor();
    WorldState world;
    // Agent 1 stands on the explosive mine. A few ticks after it goes off, a rubber mine is laid
    // under agent 2's feet (laid at the start, the first blast would set it off at once).
    world.agents = {agentAt(1, 0), agentAt(2, 6'000)};
    world.deployables = {mineAt(7, 0, weapon::PayloadType::k_explosive)};

    std::map<Identity, SnapshotRecord> first_seen;
    int ticks_since_blast = -1;
    bool first_expired = false;
    bool checked_after_expiry = false;
    Identity first_blast{};
    for (int t = 0; t < k_max_ticks; ++t) {
        world = stepWorld(world, idleInput(world), map);
        if (ticks_since_blast < 0) {
            if (world.explosions.empty()) continue;
            ticks_since_blast = 0;
            first_blast = identityOf(world.explosions.front());
        } else {
            ++ticks_since_blast;
        }
        if (ticks_since_blast == k_second_mine_delay_ticks) {
            PlayerState const& second = world.agents.at(1);
            DeployableState mine = mineAt(8, 0, weapon::PayloadType::k_rubber);
            mine.live.center.x = second.live.body.position.x;
            mine.live.center.y = second.live.body.position.y;
            world.deployables.push_back(mine);
        }

        SnapshotRecords const records = snapshotRecords(world, mask);
        auto check = [&](auto const& elements, RecordSection s) {
            auto const& recs = records.sections[static_cast<std::size_t>(s)];
            ASSERT_EQ(recs.size(), elements.size()) << "tick " << t;
            for (std::size_t i = 0; i < elements.size(); ++i) {
                auto const [it, fresh] = first_seen.try_emplace(identityOf(elements[i]), recs[i]);
                if (!fresh) {
                    EXPECT_EQ(recs[i], it->second)
                        << "tick " << t << " section " << static_cast<int>(s) << " index " << i;
                }
            }
        };
        check(world.explosions, RecordSection::k_explosions);
        check(world.rubber_patches, RecordSection::k_rubber_patches);

        bool first_live = false;
        for (Explosion const& e : world.explosions) first_live |= identityOf(e) == first_blast;
        if (!first_live && !first_expired) {
            first_expired = true;
            checked_after_expiry = !world.explosions.empty() || !world.rubber_patches.empty();
        }
        if (first_expired && !world.rubber_patches.empty() &&
            toNanos(world.tick) - toNanos(world.rubber_patches.front().spawn_tick) >=
                k_patch_ticks * k_physics_tick_ns)
            break;
    }
    ASSERT_GE(ticks_since_blast, 0) << "the explosive mine never went off";
    EXPECT_TRUE(first_expired) << "the first explosion never expired";
    EXPECT_TRUE(checked_after_expiry)
        << "nothing else was live on the tick the first explosion left";
    std::size_t explosions = 0;
    std::size_t patches = 0;
    for (auto const& [id, rec] : first_seen) (std::get<0>(id) == 0 ? explosions : patches) += 1;
    EXPECT_GE(explosions, 2U) << "both mines should have exploded";
    EXPECT_GE(patches, 1U) << "the rubber mine should have left a patch";
}

}  // namespace
}  // namespace unbound
