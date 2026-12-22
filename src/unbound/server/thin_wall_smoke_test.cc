/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/structure/structure_primitive.hpp"

// Smoke test: an agent of the authoritative server fires at a 100 mm wall; no round of the shot is
// ever past it, and the wall is what the rounds meet.
namespace unbound {
namespace {

using weapon::WeaponType;

constexpr double k_wall_thickness_mm = 100.0;

struct Shot {
    int fired = 0;
    int at_wall = 0;  // despawns on the face, and parts seen flying back from it
};

// Holds fire at a wall `distance_mm` ahead for `ticks` ticks.
Shot shootAtWall(WeaponType w, InventorySlot slot, double distance_mm, int ticks) {
    GameMap map = vastFlatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = distance_mm + k_wall_thickness_mm / 2.0;
    wall.half_x_mm = k_wall_thickness_mm / 2.0;
    wall.half_y_mm = 10'000.0;
    wall.half_z_mm = 10'000.0;
    map.structures.push_back(wall);
    GameServer server(map, Slice{}, k_server_history_capacity);
    server.setConstraint(freeHeading());

    PlayerState shooter = makeAgent(0.0, 0.0);
    shooter.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = w;
    shooter.live.slots.current = static_cast<std::uint8_t>(slot);
    if (slot == InventorySlot::k_arm) shooter.live.arm.item = ArmItem::k_weapon;
    std::uint64_t const id = server.addAgent(shooter);

    Shot shot;
    for (int t = 0; t < ticks; ++t) {
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(slot);
        in.intents.fire_pressed = t == 0;
        in.controls.fire_held = true;
        in.controls.aim_target =
            Vec3Point<ExactLength>{exactLengthFromMm(std::llround(distance_mm)), 0 * mm, 1500 * mm};
        server.setInput(id, in);
        server.tick();
        shot.fired += static_cast<int>(server.events().fires.size());
        for (ProjectileState const& p : server.state().projectiles) {
            EXPECT_LE(static_cast<double>(toMillimeters(p.live.position.x)), distance_mm + 1.0);
            if (p.live.velocity.x < 0 * mm / s) ++shot.at_wall;
        }
        for (DespawnEvent const& d : server.events().despawns) {
            double const x = static_cast<double>(toMillimeters(d.position.x));
            EXPECT_LE(x, distance_mm + 1.0);
            if (x > distance_mm - 100.0) ++shot.at_wall;
        }
    }
    return shot;
}

// Distances a prime step apart, so a round's ticks end at varying points around the wall.
void expectWallHolds(WeaponType w, InventorySlot slot, int ticks) {
    for (double distance = 4000.0; distance < 8000.0; distance += 379.0) {
        SCOPED_TRACE(::testing::Message() << "wall at " << distance << " mm");
        Shot const shot = shootAtWall(w, slot, distance, ticks);
        EXPECT_GT(shot.fired, 0) << "setup: never fired";
        EXPECT_GT(shot.at_wall, 0) << "setup: nothing reached the wall";
    }
}

TEST(ThinWallSmoke, ChaingunBulletsStopAtIt) {
    expectWallHolds(WeaponType::k_chaingun_s, InventorySlot::k_weapon_2, 150);
}

TEST(ThinWallSmoke, ARailSlugStopsAtIt) {
    expectWallHolds(WeaponType::k_railgun, InventorySlot::k_arm, 5);
}

TEST(ThinWallSmoke, ShockwavePartsBounceOffIt) {
    expectWallHolds(WeaponType::k_boom_blaster, InventorySlot::k_weapon_2, 30);
}

}  // namespace
}  // namespace unbound
