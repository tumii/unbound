/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke scenario, through stepWorld as the server and client run it, on the box-wall floor of
// blast_cover_smoke_test.cc: a disc driven into the floor on the firer's side bursts. A planted
// flag and a resting free round on the far side, both within the blast radius, are untouched.
// The same tick on the same floor without the wall launches the flag and moves the round.
// Relations only: no speed or radius literal is pinned.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr std::uint64_t k_firer = 1;
constexpr WeaponType k_round = WeaponType::k_disc_launcher_s;
constexpr std::uint64_t k_resting_id = 51;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                  exactLengthFromMm(std::llround(y_mm)),
                                  exactLengthFromMm(std::llround(z_mm))};
}

double blastRadiusMm() {
    Explosion e;
    e.source_weapon = k_round;
    return toMillimetersF64(explosionRadius(e));
}

// Burst point and far-side targets sit this far either side of the wall at x = 0.
double sideOffsetMm() { return 0.2 * blastRadiusMm(); }

PlayerState bot(std::uint64_t id, suit::SuitType suit, double x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.shield = k_shield_max_hitpoints;
    p.live.body.position = pointAt(x_mm, 0.0, 0.0);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    return p;
}

GameMap floorMap(bool with_wall) {
    GameMap map = flatFloor();
    if (with_wall) {
        StructurePrimitive wall;
        wall.kind = StructureKind::k_box;
        wall.half_x_mm = 150.0;
        wall.half_y_mm = 4000.0;
        wall.half_z_mm = 2000.0;
        wall.center_z_mm = 2000.0;
        map.structures.push_back(wall);
    }
    return map;
}

WorldState stepOnce(WorldState const& w, GameMap const& map, WorldStepEvents* events) {
    WorldInput input;
    for (std::size_t i = 0; i < w.agents.size(); ++i) {
        PlayerInputState in;
        in.controls.tick = w.tick + k_physics_tick_ns * ns;
        input.agent_inputs.push_back(AgentInput(in));
    }
    return stepWorld(w, input, map, nullptr, events);
}

WorldState settled(WorldState w, GameMap const& map) {
    for (int t = 0; t < 50; ++t) w = stepOnce(w, map, nullptr);
    return w;
}

ProjectileState discDown(double x_mm, double z_mm, TickPoint now, std::uint64_t id) {
    auto const speed = static_cast<std::int64_t>(std::llround(
                           weapon::describe(k_round).launch_speed.numerical_value_in(mm / s))) *
                       mm / s;
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.owner = k_firer;
    p.spawn.weapon = k_round;
    p.spawn.spawn_timestamp = now - 20 * k_physics_tick_ns * ns;
    p.live.position = pointAt(x_mm, 0.0, z_mm);
    p.live.prev_position = p.live.position;
    p.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -speed};
    return p;
}

// A plain free round (no countdown, not a shockwave) laid on the floor to settle there.
ProjectileState restingRound(double x_mm, double y_mm, TickPoint now) {
    double const r = weapon::describe(weapon::ProjectileType::k_ball).radius.numerical_value_in(mm);
    ProjectileState p;
    p.spawn.id = k_resting_id;
    p.spawn.owner = 2;
    p.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_ball);
    p.spawn.spawn_timestamp = now;
    p.live.motion = ProjectileMotion::k_free;
    p.live.position = pointAt(x_mm, y_mm, r + 1.0);
    p.live.prev_position = p.live.position;
    return p;
}

ProjectileState const* resting(WorldState const& w) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == k_resting_id) return &p;
    }
    return nullptr;
}

bool sameMotion(ProjectileState const& a, ProjectileState const& b) {
    return a.live.position.x == b.live.position.x && a.live.position.y == b.live.position.y &&
           a.live.position.z == b.live.position.z && a.live.velocity.x == b.live.velocity.x &&
           a.live.velocity.y == b.live.velocity.y && a.live.velocity.z == b.live.velocity.z;
}

struct FarSide {
    bool exploded = false;
    FlagPhase flag_phase_before = FlagPhase::k_home;
    FlagPhase flag_phase_after = FlagPhase::k_home;
    bool round_present = false;
    bool round_moved = false;
};

// The firer far back on the near side; a planted flag and a resting round on the far side of
// x = 0; a disc driven into the floor on the near side. The round is compared with a twin world
// stepped the same ticks without the disc, so its own settling does not count as a push.
FarSide burstBesideTheWall(bool with_wall) {
    GameMap const map = floorMap(with_wall);
    double const off = sideOffsetMm();
    WorldState w;
    w.rules.constraint = freeHeading();
    w.rules.flag_return_ns = 600'000'000'000 * ns;
    w.agents = {bot(k_firer, suit::SuitType::k_medium, -7000.0)};
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.spawn.stand = pointAt(off, 5000.0, 0.0);
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = pointAt(off, 0.0, 0.0);
    flag.live.return_remaining_ns = 600'000'000'000 * ns;
    w.flags = {flag};
    w.projectiles = {restingRound(off, 600.0, w.tick)};
    w = settled(w, map);

    FarSide r;
    r.flag_phase_before = w.flags.at(0).live.phase;
    WorldState quiet = w;
    w.projectiles.push_back(discDown(-off, 300.0, w.tick, 31));
    for (int t = 0; t < 5 && !r.exploded; ++t) {
        WorldStepEvents events;
        w = stepOnce(w, map, &events);
        quiet = stepOnce(quiet, map, nullptr);
        r.exploded = !events.explosions.empty();
    }
    r.flag_phase_after = w.flags.at(0).live.phase;
    ProjectileState const* got = resting(w);
    ProjectileState const* want = resting(quiet);
    r.round_present = want != nullptr;
    r.round_moved = want != nullptr && (got == nullptr || !sameMotion(*got, *want));
    return r;
}

TEST(BlastCoverRestSmokeTest, WallShieldsAPlantedFlagAndARestingRoundOnTheFarSide) {
    ASSERT_GT(sideOffsetMm(), 600.0) << "setup: room beside the wall";
    FarSide const open = burstBesideTheWall(/*with_wall=*/false);
    ASSERT_TRUE(open.exploded);
    ASSERT_EQ(open.flag_phase_before, FlagPhase::k_dropped) << "setup: the flag stays planted";
    ASSERT_TRUE(open.round_present) << "setup: the round lies on the floor";
    EXPECT_EQ(open.flag_phase_after, FlagPhase::k_flying) << "without the wall the flag launches";
    EXPECT_TRUE(open.round_moved) << "without the wall the round is pushed";

    FarSide const walled = burstBesideTheWall(/*with_wall=*/true);
    ASSERT_TRUE(walled.exploded);
    ASSERT_EQ(walled.flag_phase_before, FlagPhase::k_dropped);
    ASSERT_TRUE(walled.round_present);
    EXPECT_EQ(walled.flag_phase_after, FlagPhase::k_dropped) << "the wall keeps the flag planted";
    EXPECT_FALSE(walled.round_moved) << "the wall keeps the round where it lies";
}

}  // namespace
}  // namespace unbound
