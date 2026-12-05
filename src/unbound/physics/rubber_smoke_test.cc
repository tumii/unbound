/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Rubber bursts end to end through stepWorld, the app's own entry: a thrown impact rubber grenade,
// a rubber ground mine detonated by an agent touching it and a rubber hover mine set off in
// mid-air. Each burst gives exactly one explosion and one patch at the burst point stamped with the
// burst tick and hurts no one; a patch on the floor bounces an agent dropped onto it, a patch far
// from every surface changes no contact.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rubber_patch.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_actor = 1;
constexpr std::uint64_t k_dropped = 2;

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

PlayerState agentAt(std::uint64_t id, Vec3Point<ExactLength> feet, std::int64_t vz_mm_s = 0) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit::SuitType::k_medium;
    p.live.vitals.energy = suit::describe(p.spawn.suit_type).energy;
    p.live.vitals.armor = suit::describe(p.spawn.suit_type).armor;
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, vz_mm_s * mm / s};
    p.live.body.grounded = feet.z == 0 * mm;
    p.live.arm.items_ready = armCapacity(p.spawn.suit_type, p.live.arm.item);
    return p;
}

PlayerState const* agentById(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

std::int32_t armorOf(WorldState const& w, std::uint64_t id) {
    PlayerState const* a = agentById(w, id);
    return a == nullptr ? -1 : a->live.vitals.armor;
}

WorldInput idleInput(WorldState const& w) {
    WorldInput in;
    in.agent_inputs.assign(w.agents.size(), PlayerInputState{});
    return in;
}

struct Burst {
    WorldState world;  // the world of the burst tick
    WorldStepEvents events;
    std::vector<std::int32_t> armor_before;  // per agent of the world before the burst tick
};

// Steps `w` with `input_for(w, t)` until a tick emits an explosion, at most `ticks` ticks.
template <typename InputFor>
std::optional<Burst> stepUntilBurst(WorldState w, GameMap const& map, int ticks,
                                    InputFor input_for) {
    for (int t = 0; t < ticks; ++t) {
        Burst b;
        for (PlayerState const& a : w.agents) b.armor_before.push_back(a.live.vitals.armor);
        b.world = stepWorld(w, input_for(w, t), map, nullptr, &b.events);
        if (!b.events.explosions.empty()) return b;
        w = b.world;
    }
    return std::nullopt;
}

// The acceptance relations of one rubber burst: one explosion, one ExplosionEvent, one patch at
// the burst point stamped with the burst tick from a rubber weapon, no damage on anyone.
void expectOneRubberBurst(Burst const& b) {
    EXPECT_EQ(b.events.explosions.size(), 1U);
    EXPECT_TRUE(b.events.damage.empty());
    ASSERT_EQ(b.world.explosions.size(), 1U);
    ASSERT_EQ(b.world.rubber_patches.size(), 1U);
    RubberPatch const& patch = b.world.rubber_patches.front();
    Explosion const& blast = b.world.explosions.front();
    EXPECT_EQ(patch.center.x, blast.position.x);
    EXPECT_EQ(patch.center.y, blast.position.y);
    EXPECT_EQ(patch.center.z, blast.position.z);
    EXPECT_EQ(patch.source_weapon, blast.source_weapon);
    EXPECT_EQ(weapon::payload(patch.source_weapon), weapon::PayloadType::k_rubber);
    EXPECT_EQ(patch.spawn_tick, b.world.tick);
    ASSERT_EQ(b.armor_before.size(), b.world.agents.size());
    for (std::size_t i = 0; i < b.world.agents.size(); ++i) {
        EXPECT_EQ(b.world.agents[i].live.vitals.armor, b.armor_before[i]) << i;
    }
}

// A hard landing, well below `surfaceLethalClosingSpeed`.
Speed fallSpeed() { return 37.1 * m / s; }

// Drops agent k_dropped 100 mm above `floor_point` at fallSpeed() into `w` and steps until its
// first upward velocity; returns whether it rebounded at no less than its drop speed minus two
// ticks of gravity, with no armor lost.
struct Drop {
    bool rebounded = false;
    bool full_speed = false;
    bool armor_kept = false;
};

Drop dropOnto(WorldState w, GameMap const& map, Vec3Point<ExactLength> floor_point) {
    auto const vz = static_cast<std::int64_t>(-fallSpeed().numerical_value_in(mm / s));
    w.agents.push_back(agentAt(
        k_dropped, pointAt(toMillimeters(floor_point.x), toMillimeters(floor_point.y), 100), vz));
    std::int32_t const armor = w.agents.back().live.vitals.armor;
    Drop d;
    for (int i = 0; i < 10; ++i) {
        w = stepWorld(w, idleInput(w), map);
        PlayerState const* a = agentById(w, k_dropped);
        if (a == nullptr) break;
        if (a->live.body.velocity.z > 0 * mm / s) {
            d.rebounded = true;
            d.full_speed =
                Speed{a->live.body.velocity.z} >= fallSpeed() - 2.0 * (k_gravity * k_physics_tick);
            break;
        }
    }
    d.armor_kept = armorOf(w, k_dropped) == armor;
    return d;
}

TEST(RubberSmokeTest, AThrownImpactRubberGrenadeLeavesAPatchThatBouncesAnAgent) {
    GameMap const map = flatFloor();
    WorldState w;
    PlayerState thrower = agentAt(k_actor, pointAt(0, 0, 0));
    WeaponType const grenade = WeaponType::k_grenade_impact_rubber;
    thrower.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = grenade;
    thrower.spawn.arm_weapon = grenade;
    thrower.live.arm.item = armItemForWeapon(grenade);
    thrower.live.arm.items_ready = armCapacity(thrower.spawn.suit_type, thrower.live.arm.item);
    w.agents = {thrower};

    std::optional<Burst> const b = stepUntilBurst(w, map, 600, [](WorldState const& at, int t) {
        PlayerInputState in;
        in.controls.tick = at.tick + k_physics_tick_ns * ns;
        in.controls.aim_target = pointAt(4000, 0, 0);
        in.intents.throw_held = t < 30;
        WorldInput wi;
        wi.agent_inputs.push_back(in);
        return wi;
    });
    ASSERT_TRUE(b.has_value()) << "the thrown grenade never burst";
    expectOneRubberBurst(*b);
    ASSERT_EQ(b->world.rubber_patches.size(), 1U);
    EXPECT_EQ(b->world.rubber_patches.front().source_weapon, grenade);

    Drop const d = dropOnto(b->world, map, b->world.rubber_patches.front().center);
    EXPECT_TRUE(d.rebounded);
    EXPECT_TRUE(d.full_speed);
    EXPECT_TRUE(d.armor_kept);
}

DeployableState armedMine(Vec3Point<ExactLength> center, bool hovers) {
    DeployableState mine;
    mine.spawn.id = 7;
    mine.spawn.kind = DeployableKind::k_mine;
    mine.spawn.payload = weapon::PayloadType::k_rubber;
    mine.spawn.mine_hovers = hovers;
    mine.live.center = center;
    mine.spawn.half_extents = deployableHalfExtents(DeployableKind::k_mine);
    mine.live.hitpoints = k_mine_hitpoints;
    mine.spawn.hitpoints_max = k_mine_hitpoints;
    mine.live.mine_armed = true;
    mine.live.mine_arm_remaining_ns = 0 * ns;
    return mine;
}

TEST(RubberSmokeTest, ARubberGroundMineSetOffByAnAgentLeavesAPatchThatBouncesAnAgent) {
    GameMap const map = flatFloor();
    WorldState w;
    DeployableState const mine = armedMine(
        pointAt(0, 0, toMillimeters(deployableHalfExtents(DeployableKind::k_mine).z)), false);
    w.deployables = {mine};
    // Standing right on the mine: an armed mine detonates on contact (stepMine rule 3).
    w.agents = {agentAt(k_actor, pointAt(0, 0, 0))};

    std::optional<Burst> const b =
        stepUntilBurst(w, map, 20, [](WorldState const& at, int) { return idleInput(at); });
    ASSERT_TRUE(b.has_value()) << "the mine never detonated";
    expectOneRubberBurst(*b);
    ASSERT_EQ(b->world.rubber_patches.size(), 1U);
    EXPECT_EQ(
        b->world.rubber_patches.front().source_weapon,
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_rubber));
    EXPECT_TRUE(b->world.deployables.empty());

    Drop const d = dropOnto(b->world, map, pointAt(1000, 0, 0));
    EXPECT_TRUE(d.rebounded);
    EXPECT_TRUE(d.full_speed);
    EXPECT_TRUE(d.armor_kept);
}

TEST(RubberSmokeTest, ARubberHoverMineBurstFarFromEverySurfaceChangesNoContact) {
    GameMap const map = flatFloor();
    std::int64_t const high_mm = 40'000;
    WorldState w;
    w.deployables = {armedMine(pointAt(0, 0, high_mm), true)};
    // An agent in mid-air at the mine sets it off.
    w.agents = {agentAt(k_actor, pointAt(0, 0, high_mm - 900))};

    std::optional<Burst> const b =
        stepUntilBurst(w, map, 20, [](WorldState const& at, int) { return idleInput(at); });
    ASSERT_TRUE(b.has_value()) << "the hover mine never detonated";
    expectOneRubberBurst(*b);
    ASSERT_EQ(b->world.rubber_patches.size(), 1U);
    EXPECT_EQ(
        b->world.rubber_patches.front().source_weapon,
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_rubber));

    // The floor straight below the burst lands exactly as without the patch.
    WorldState without = b->world;
    without.rubber_patches.clear();
    Drop const on = dropOnto(b->world, map, pointAt(0, 0, 0));
    Drop const off = dropOnto(without, map, pointAt(0, 0, 0));
    EXPECT_FALSE(on.full_speed);
    EXPECT_FALSE(on.armor_kept);
    EXPECT_EQ(on.rebounded, off.rebounded);
    EXPECT_EQ(on.full_speed, off.full_speed);
    EXPECT_EQ(on.armor_kept, off.armor_kept);
}

}  // namespace
}  // namespace unbound
