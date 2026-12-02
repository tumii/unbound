/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"

// Shared fixtures for the netcode test suites (client, server, host, session):
// one flat map, agent/input factories, and a compact world signature for
// bit-equality assertions. Keep additions here so all suites stay
// comparable. Test-only (see BUILD).
namespace unbound {

constexpr std::int64_t k_test_tick_ns = 10'000'000;  // 100 Hz, matches the sim

/// \brief A trivial flat GameMap: a single 2x2-vertex layer, 2000 mm cell
/// size (one 2 m x 2 m cell), every height 0 mm, every normal (0, 0, 1).
[[nodiscard]] inline GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

/// \brief A PlayerState at position `(x_mm, 0, z_mm)` mm (`prev_position` set
/// equal to `position`), with the given `id` and `suit`, its small inventory
/// slot (`InventorySlot::k_weapon_2`) loaded with `weapon::WeaponType::k_chaingun_s`,
/// and the suit's own energy/armor maxima and a full arm pouch (`armCapacity`), like a spawn.
/// \detail Every suite that fires through this fixture gets the
/// chaingun's automatic, cooldown-gated behaviour, selected by `egoInput`
/// below.
[[nodiscard]] inline PlayerState makeAgent(double x_mm, double z_mm, std::uint64_t id = 0,
                                           suit::SuitType suit = suit::SuitType::k_light) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                                  exactLengthFromMm(std::llround(z_mm))};
    p.live.body.prev_position = p.live.body.position;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.arm.items_ready = armCapacity(suit, p.live.arm.item);
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    return p;
}

/// \brief A firing, moving, jetting input pattern, deterministic per tick
/// index `t`: `timestamp = t * k_test_tick_ns`; `move_right` true while
/// `(t / 12) % 2 == 0` (toggles every 12 ticks); `jet_held` true except when
/// `t % 3 == 0`; `fire_held` true while `(t % 50) < 40` (long enough to spin
/// the chaingun up and fire it); `select_slot =
/// InventorySlot::k_weapon_2` every tick; `aim_target = (6000, 0, 1500)` mm.
/// \detail The timestamp is overwritten with the tick-tag by
/// `GameClient::predict`; it only matters for tests that queue inputs
/// directly.
[[nodiscard]] inline PlayerInputState egoInput(int t) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
    in.controls.move_right = (t / 12) % 2 == 0;
    in.controls.jet_held = (t % 3) != 0;
    in.controls.fire_held = (t % 50) < 40;
    in.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    in.controls.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
    return in;
}

/// \brief A moving, non-firing input pattern, deterministic per tick index
/// `t`: `timestamp = t * k_test_tick_ns`; `move_left` true while `(t / 8) %
/// 2 == 0` (toggles every 8 ticks); `jet_held` true while `t % 2 == 0`; every
/// other field default (in particular `fire_held` false).
/// \detail For a server-driven bot the client can't predict -- what snapshot
/// correction has to fix.
[[nodiscard]] inline PlayerInputState botInput(int t) {
    PlayerInputState in;
    in.controls.tick = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
    in.controls.move_left = (t / 8) % 2 == 0;
    in.controls.jet_held = (t % 2) == 0;
    return in;
}

/// \brief True iff some agent in `w.agents` has `agent_id == id`.
[[nodiscard]] inline bool hasAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return true;
    }
    return false;
}

/// \brief A compact, comparison-friendly digest of `w`'s dynamic state:
/// `w.tick` in nanoseconds, the agent count, then per agent (in `w.agents`
/// order) `agent_id`, `position.x`/`position.z` in mm, `velocity.x`/
/// `velocity.z` in mm/s, `armor`, `shield`; then the projectile count, then
/// per projectile (in `w.projectiles` order) `id`, `position.x`/
/// `position.z` in mm; then the deployable count, then per deployable (in
/// `w.deployables` order) `id`, `center.x`/`center.y`/`center.z` in mm,
/// `hitpoints`, `shield`.
/// \detail Equal signatures mean "the same world" at the netcode's fidelity
/// (ids, kinematics, health, projectiles, deployables) -- built for
/// bit-equality assertions between a predicted and an authoritative world.
[[nodiscard]] inline std::vector<std::int64_t> worldSignature(WorldState const& w) {
    std::vector<std::int64_t> sig;
    sig.push_back(toNanos(w.tick));
    sig.push_back(static_cast<std::int64_t>(w.agents.size()));
    for (PlayerState const& a : w.agents) {
        sig.push_back(static_cast<std::int64_t>(a.spawn.agent_id));
        sig.push_back(toMillimeters(a.live.body.position.x));
        sig.push_back(toMillimeters(a.live.body.position.z));
        sig.push_back(a.live.body.velocity.x.numerical_value_in(mm / s));
        sig.push_back(a.live.body.velocity.z.numerical_value_in(mm / s));
        sig.push_back(a.live.vitals.armor);
        sig.push_back(a.live.vitals.shield);
    }
    sig.push_back(static_cast<std::int64_t>(w.projectiles.size()));
    for (ProjectileState const& p : w.projectiles) {
        sig.push_back(static_cast<std::int64_t>(p.spawn.id));
        sig.push_back(toMillimeters(p.live.position.x));
        sig.push_back(toMillimeters(p.live.position.z));
    }
    sig.push_back(static_cast<std::int64_t>(w.deployables.size()));
    for (DeployableState const& d : w.deployables) {
        sig.push_back(static_cast<std::int64_t>(d.spawn.id));
        sig.push_back(toMillimeters(d.live.center.x));
        sig.push_back(toMillimeters(d.live.center.y));
        sig.push_back(toMillimeters(d.live.center.z));
        sig.push_back(d.live.hitpoints);
        sig.push_back(d.live.shield);
    }
    return sig;
}

}  // namespace unbound
