#pragma once

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/weapon.hpp"
#include "src/fpsz/physics/world_state.hpp"
#include "src/fpsz/world/map_data.hpp"

// Shared fixtures for the netcode test suites (client, server, host, session):
// one flat map, agent/input factories, and a compact world signature for
// bit-equality assertions. These were copy-pasted per test file before; keep
// additions here so all suites stay comparable. Test-only (see BUILD).
namespace fpsz {

constexpr std::int64_t k_test_tick_ns = 10'000'000;  // 100 Hz, matches the sim

inline GameMap makeFlatMap() {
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

inline PlayerState makeAgent(double x_mm, double z_mm, std::uint64_t id = 0) {
    PlayerState p;
    p.agent_id = id;
    p.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                        exactLengthFromMm(std::llround(z_mm))};
    p.prev_position = p.position;
    p.suit_type = SuitType::k_light;
    return p;
}

// A firing, moving, jetting input pattern -- deterministic per tick index.
// (The timestamp is overwritten with the tick-tag by GameClient::predict; it
// only matters for tests that queue inputs directly.)
inline PlayerInputState egoInput(int t) {
    PlayerInputState in;
    in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
    in.move_right = (t / 12) % 2 == 0;
    in.jet_modifier_held = (t % 3) != 0;
    in.fire_held = (t % 6) < 2;
    in.desired_weapon = WeaponType::k_chaingun;
    in.aim_target = Vec3Point<ExactLength>{6000 * mm, 0 * mm, 1500 * mm};
    in.dash_double_tap_window = 250'000'000 * ns;
    return in;
}

// A moving (non-firing) pattern for a server-driven bot the client can't
// predict -- what snapshot correction has to fix.
inline PlayerInputState botInput(int t) {
    PlayerInputState in;
    in.timestamp = tickFromNanos(static_cast<std::int64_t>(t) * k_test_tick_ns);
    in.move_left = (t / 8) % 2 == 0;
    in.jet_modifier_held = (t % 2) == 0;
    in.dash_double_tap_window = 250'000'000 * ns;
    return in;
}

inline bool hasAgent(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.agent_id == id) return true;
    }
    return false;
}

// Compact, comparison-friendly digest of the dynamic world state -- equal
// signatures mean "the same world" at the netcode's fidelity (ids, kinematics,
// health, projectiles).
inline std::vector<std::int64_t> worldSignature(WorldState const& w) {
    std::vector<std::int64_t> sig;
    sig.push_back(toNanos(w.tick));
    sig.push_back(static_cast<std::int64_t>(w.agents.size()));
    for (PlayerState const& a : w.agents) {
        sig.push_back(static_cast<std::int64_t>(a.agent_id));
        sig.push_back(toMillimeters(a.position.x));
        sig.push_back(toMillimeters(a.position.z));
        sig.push_back(a.velocity.x.numerical_value_in(mm / s));
        sig.push_back(a.velocity.z.numerical_value_in(mm / s));
        sig.push_back(a.armor);
        sig.push_back(a.shield);
    }
    sig.push_back(static_cast<std::int64_t>(w.projectiles.size()));
    for (ProjectileState const& p : w.projectiles) {
        sig.push_back(static_cast<std::int64_t>(p.id));
        sig.push_back(toMillimeters(p.position.x));
        sig.push_back(toMillimeters(p.position.z));
    }
    return sig;
}

}  // namespace fpsz
