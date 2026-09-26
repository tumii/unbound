// Kernel identity: a fixed 1,000-tick, three-agent scenario whose every tick's full serialized
// state (SnapshotSections::k_full | k_loadouts) is folded into one FNV-1a 64 hash and compared
// with k_kernel_identity_hash. It turns "the kernel did not change" into a checked fact.
//
// Only a plan that intends to change simulation behaviour may edit k_kernel_identity_hash, and
// it names the change in its commit message. Extraction plans never edit it.
//
// The hash covers double arithmetic and is pinned for the Linux clang toolchain only (BUILD
// restricts the target to Linux).

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

constexpr std::uint64_t k_kernel_identity_hash = 0x69ec04cdde2d6889ULL;

constexpr std::uint64_t k_fnv_offset_basis = 0xcbf29ce484222325ULL;
constexpr std::uint64_t k_fnv_prime = 0x100000001b3ULL;
constexpr int k_ticks = 1000;

using WeaponPredicate = bool (*)(weapon::WeaponType);

bool isDisc(weapon::WeaponType t) {
    return weapon::projectile(t) == weapon::ProjectileType::k_disc;
}

bool isChaingun(weapon::WeaponType t) {
    weapon::WeaponDescription const& d = weapon::describe(t);
    return d.firing.automatic && d.projectile == weapon::ProjectileType::k_bullet_light &&
           d.firing.pellets == 1;
}

bool isGrenadeLauncher(weapon::WeaponType t) {
    return weapon::projectile(t) == weapon::ProjectileType::k_grenade &&
           weapon::category(t) != weapon::WeaponCategoryType::k_arm;
}

bool isShotgun(weapon::WeaponType t) { return weapon::describe(t).firing.pellets > 1; }

constexpr std::array<WeaponPredicate, 4> k_fired_kinds = {&isDisc, &isChaingun, &isGrenadeLauncher,
                                                          &isShotgun};

// The first catalogue row satisfying `pred` that fits some free numbered slot of `loadout`;
// placed there. Returns whether one was placed.
bool placeFirstFitting(Loadout& loadout, WeaponPredicate pred) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!pred(d.type)) continue;
        for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
            if (loadout.weapons[i] != weapon::WeaponType::k_none) continue;
            if (!weaponFitsLoadout(loadout, static_cast<InventorySlot>(i), d.type)) continue;
            loadout.weapons[i] = d.type;
            return true;
        }
    }
    return false;
}

// The first catalogue row the arm of `loadout` accepts whose arm use is `item` (for a throw: a
// flying grenade, not a placed mine); placed into the arm slot.
bool placeArm(Loadout& loadout, ArmItem item) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (armItemForWeapon(d.type) != item) continue;
        if (item == ArmItem::k_grenade && d.projectile != weapon::ProjectileType::k_grenade) {
            continue;
        }
        if (!weaponFitsLoadout(loadout, InventorySlot::k_arm, d.type)) continue;
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = d.type;
        return true;
    }
    return false;
}

struct AgentSetup {
    suit::SuitType suit;
    ArmItem arm;
    double x_mm;
};

constexpr std::array<AgentSetup, 3> k_setups = {
    AgentSetup{suit::SuitType::k_light, ArmItem::k_grapple, -6000.0},
    AgentSetup{suit::SuitType::k_medium, ArmItem::k_grenade, 0.0},
    AgentSetup{suit::SuitType::k_heavy, ArmItem::k_protector_turret, 6000.0},
};

WorldState makeInitialWorld() {
    WorldState w;
    w.slice = Slice{};
    w.tick = tickFromNanos(0);
    for (std::size_t i = 0; i < k_setups.size(); ++i) {
        AgentSetup const& setup = k_setups[i];
        Loadout loadout{setup.suit, k_all_melee_weapons};
        for (std::size_t s = static_cast<std::size_t>(InventorySlot::k_weapon_1);
             s < k_inventory_slot_count; ++s) {
            loadout.weapons[s] = weapon::WeaponType::k_none;
        }
        for (WeaponPredicate pred : k_fired_kinds) placeFirstFitting(loadout, pred);
        EXPECT_TRUE(placeArm(loadout, setup.arm)) << "agent " << i;
        EXPECT_TRUE(validateLoadout(loadout)) << "agent " << i;

        PlayerState p = makeAgent(setup.x_mm, 1000.0, static_cast<std::uint64_t>(i), setup.suit);
        p.loadout.weapons = loadout.weapons;
        p.arm.weapon = armWeapon(loadout);
        p.arm.item = armItemForWeapon(p.arm.weapon);
        p.arm.items_ready = armCapacity(setup.suit, p.arm.item);
        p.slots.current = defaultSpawnSlot(loadout.weapons);
        p.slots.previous = p.slots.current;
        w.agents.push_back(p);
    }
    return w;
}

// Pure function of (tick, agent index). Every agent aims high and down-slice (+x) so nobody
// dies before the grapple cast at tick 400 (a dead agent leaves WorldState::agents).
PlayerInputState scriptedInput(int t, std::size_t agent) {
    int const a = static_cast<int>(agent);
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
    bool const rightward = ((t + 13 * a) / (40 + 9 * a)) % 2 == 0;
    in.controls.move_right = rightward;
    in.controls.move_left = !rightward;
    in.controls.jet_held = ((t + 7 * a) / 25) % 4 == 1;
    in.controls.thrust_z = in.controls.jet_held ? std::int8_t{1} : std::int8_t{0};
    in.controls.ski_held = ((t + 11 * a) / 60) % 3 == 2;
    in.controls.attach_held = in.controls.ski_held;
    in.intents.jump_pressed = (t + 5 * a) % 89 == 0;
    in.intents.dash_pressed = (t + 3 * a) % 173 == 0;
    in.intents.fire_pressed = (t + a) % 37 == 0;
    in.intents.fire_held = (t + a) % 37 < 6;
    in.intents.throw_held = (t + 17 * a) % 211 < 60;
    if (k_setups[agent].arm == ArmItem::k_grapple) {
        in.intents.throw_held = t >= 400 && t < 408;
    }
    if ((t + 19 * a) % 97 == 0) {
        in.intents.select_slot = static_cast<std::uint8_t>(
            static_cast<int>(InventorySlot::k_weapon_1) + ((t + 19 * a) / 97) % 4);
    }
    in.intents.aim_target = Vec3Point<ExactLength>{
        exactLengthFromMm(static_cast<std::int64_t>(k_setups[agent].x_mm) + 20000), 0 * mm,
        exactLengthFromMm(12000 + 4000 * ((t / 50) % 3))};
    return in;
}

std::uint64_t foldFnv1a(std::uint64_t hash, std::vector<std::byte> const& bytes) {
    for (std::byte const b : bytes) {
        hash ^= static_cast<std::uint64_t>(b);
        hash *= k_fnv_prime;
    }
    return hash;
}

struct RunResult {
    std::uint64_t hash = k_fnv_offset_basis;
    std::array<bool, 4> fired{};
    bool thrown_grenade = false;
    bool grapple_cast = false;
    bool protector_placed = false;
    bool dashed = false;
};

RunResult run() {
    GameMap const map = makeFlatMap();
    WorldState world = makeInitialWorld();
    RunResult result;
    for (int t = 0; t < k_ticks; ++t) {
        WorldInput input;
        for (std::size_t a = 0; a < world.agents.size(); ++a) {
            input.agent_inputs.emplace_back(scriptedInput(t, a));
        }
        world = stepWorld(world, input, map);
        result.hash = foldFnv1a(
            result.hash,
            serializeWorldState(world, SnapshotSections::k_full | SnapshotSections::k_loadouts));
        for (ProjectileState const& p : world.projectiles) {
            for (std::size_t k = 0; k < k_fired_kinds.size(); ++k) {
                if (k_fired_kinds[k](p.weapon)) result.fired[k] = true;
            }
            if (weapon::isArmThrowable(p.weapon)) result.thrown_grenade = true;
        }
        for (std::size_t a = 0; a < world.agents.size(); ++a) {
            if (toNanos(world.agents[a].grapple.remaining_ns) > 0 ||
                world.agents[a].grapple.target != GrappleTargetKind::k_none) {
                result.grapple_cast = true;
            }
            if (world.agents[a].body.last_dash_at.has_value()) result.dashed = true;
        }
        for (DeployableState const& d : world.deployables) {
            if (d.kind == DeployableKind::k_protector_turret) result.protector_placed = true;
        }
    }
    return result;
}

TEST(KernelIdentityTest, ScenarioHashMatchesCommittedHash) {
    RunResult const first = run();
    EXPECT_TRUE(first.fired[0]) << "no disc fired";
    EXPECT_TRUE(first.fired[1]) << "no chaingun fired";
    EXPECT_TRUE(first.fired[2]) << "no grenade launcher fired";
    EXPECT_TRUE(first.fired[3]) << "no shotgun fired";
    EXPECT_TRUE(first.thrown_grenade) << "no arm grenade thrown";
    EXPECT_TRUE(first.grapple_cast) << "no grapple cast";
    EXPECT_TRUE(first.protector_placed) << "no protector placed";
    EXPECT_TRUE(first.dashed) << "no dash";
    EXPECT_EQ(first.hash, k_kernel_identity_hash)
        << "computed kernel identity hash: 0x" << std::hex << first.hash;
}

TEST(KernelIdentityTest, ScenarioHashIsReproducible) { EXPECT_EQ(run().hash, run().hash); }

}  // namespace
}  // namespace unbound
