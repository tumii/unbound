/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The cave regressions, driven against the frozen maps/ubdev_cave_fixture.map.ubd rather
// than a stand-in: the geometric fundamentals behind them are pinned on the
// fixtures (testing/map_fixtures.hpp, volume_contact_test.cc), and these are
// the shipped map's own confirmation that the two meet.
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

// The tick a direct step() call below produces; these calls do not depend on the world clock.
constexpr TickPoint k_step_now = tickFromNanos(k_physics_tick_ns);

GameMap const& cave() {
    static GameMap const k_map = loadMap("maps/ubdev_cave_fixture.map.ubd");
    return k_map;
}

// gen_cave_fixture.py's own geometry, in world mm: five exit shafts through the
// mountain slab, and the half-height divider standing on the cavern floor.
struct Shaft {
    double x_mm, y_mm, radius_mm;
};
constexpr Shaft k_shafts[] = {
    {0.0, 0.0, 48'000.0},        {-112'000.0, 0.0, 28'000.0}, {112'000.0, 0.0, 28'000.0},
    {0.0, -112'000.0, 28'000.0}, {0.0, 112'000.0, 28'000.0},
};
constexpr double k_divider_x_mm = 70'000.0;
constexpr double k_divider_half_width_mm = 600.0;
constexpr double k_divider_rise_mm = 2200.0;

constexpr std::size_t k_floor_layer = 0;
constexpr std::size_t k_cavern_ceiling_layer = 1;
constexpr std::size_t k_mountain_top_layer = 2;

double layerHeightMm(GameMap const& map, std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(map, layer, x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
}

PlayerState makeAgent(double x_mm, double y_mm, double z_mm) {
    PlayerState state;
    state.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                      exactLengthFromMm(std::llround(y_mm)),
                                                      exactLengthFromMm(std::llround(z_mm))};
    state.live.body.prev_position = state.live.body.position;
    state.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
    return state;
}

void setVelocity(PlayerState& agent, double vx, double vy, double vz) {
    agent.live.body.velocity =
        Vec3<ExactSpeed>{static_cast<std::int64_t>(std::llround(vx)) * (mm / s),
                         static_cast<std::int64_t>(std::llround(vy)) * (mm / s),
                         static_cast<std::int64_t>(std::llround(vz)) * (mm / s)};
}

double xMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.x));
}
double yMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.y));
}
double zMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.z));
}

PlayerState stepAgent(PlayerState const& s, PlayerInputState const& input, GameMap const& map) {
    return step(s, input, k_step_now, map, freeHeading()).state;
}

// The furthest a tick may legitimately move a body vertically: the motion it
// carries, plus one body height of depenetration.
double maxVerticalStepMm(PlayerState const& before) {
    Vec3<Speed> const v{before.live.body.velocity};
    return magnitude(v).numerical_value_in(mm / s) * k_physics_tick.numerical_value_in(s) +
           suitCapsule(suit::SuitType::k_light).heightMm().numerical_value_in(mm) + 100.0;
}

bool feetInsideSolid(GameMap const& map, double x_mm, double y_mm, double z_mm) {
    return insideSolid(map, x_mm * mm, y_mm * mm, z_mm * mm, k_ground_epsilon_mm * mm);
}

// Jetting up an exit shaft and away over the mountain, the
// moment the body's plan-view position left the opening it was dropped the whole
// thickness of the slab, into the cavern below. Every shaft, every height the
// shaft reaches, every heading, every speed -- the body ends each tick in open
// air and is never carried further vertically than its own motion.
TEST(CavePlaytest, LeavingAShaftOverTheMountainNeverDropsTheBody) {
    GameMap const& map = cave();
    for (Shaft const& shaft : k_shafts) {
        double const ceiling_mm =
            layerHeightMm(map, k_cavern_ceiling_layer, shaft.x_mm, shaft.y_mm);
        double const top_mm = layerHeightMm(map, k_mountain_top_layer, shaft.x_mm, shaft.y_mm);
        double const highest_mm = top_mm + 12'000.0;
        for (int step_index = 0; step_index <= 8; ++step_index) {
            double const z_mm =
                ceiling_mm + 2000.0 + (highest_mm - ceiling_mm - 2000.0) * step_index / 8.0;
            for (int spoke = 0; spoke < 8; ++spoke) {
                double const angle = spoke * M_PI / 4.0 + 0.3;
                for (double const speed : {5000.0, 30'000.0, 120'000.0, 400'000.0}) {
                    PlayerState state = makeAgent(shaft.x_mm, shaft.y_mm, z_mm);
                    setVelocity(state, std::cos(angle) * speed, std::sin(angle) * speed, 0.0);
                    PlayerInputState hover;
                    hover.controls.jet_held = true;
                    for (int t = 0; t < 120; ++t) {
                        state.live.vitals.energy = suit::describe(suit::SuitType::k_light).energy;
                        PlayerState const before = state;
                        state = stepAgent(state, hover, map);
                        ASSERT_LE(std::abs(zMm(state) - zMm(before)), maxVerticalStepMm(before))
                            << "shaft (" << shaft.x_mm << ", " << shaft.y_mm << ") z " << z_mm
                            << " spoke " << spoke << " speed " << speed << ": dropped from "
                            << zMm(before) << " to " << zMm(state) << " at (" << xMm(state) << ", "
                            << yMm(state) << ")";
                        ASSERT_FALSE(feetInsideSolid(map, xMm(state), yMm(state), zMm(state)))
                            << "shaft (" << shaft.x_mm << ", " << shaft.y_mm << ") z " << z_mm
                            << " spoke " << spoke << " speed " << speed << ": buried at ("
                            << xMm(state) << ", " << yMm(state) << ", " << zMm(state) << ")";
                    }
                }
            }
        }
    }
}

// The other half of "the top floor cannot be reached": the mountain's outer
// surface must actually bear a body, not merely fail to swallow one.
TEST(CavePlaytest, TheMountainTopBearsABodyLandedOnIt) {
    GameMap const& map = cave();
    for (double const x_mm : {-150'000.0, -60'000.0, 70'000.0, 150'000.0}) {
        for (double const y_mm : {-150'000.0, 60'000.0, 150'000.0}) {
            double const top_mm = layerHeightMm(map, k_mountain_top_layer, x_mm, y_mm);
            PlayerState state = makeAgent(x_mm, y_mm, top_mm + 3000.0);
            for (int t = 0; t < 300; ++t) state = stepAgent(state, PlayerInputState{}, map);
            EXPECT_TRUE(state.live.body.grounded)
                << "not standing at (" << x_mm << ", " << y_mm << ")";
            EXPECT_NEAR(zMm(state),
                        layerHeightMm(map, k_mountain_top_layer, xMm(state), yMm(state)), 2.0)
                << "sank away from the mountain top at (" << x_mm << ", " << y_mm << ")";
        }
    }
}

// The showcase divider: its top is a floor, over its whole 1.2 m width and its
// whole length. Landing off its centreline must not eject the body sideways off
// the edge and drop it to the cavern floor.
TEST(CavePlaytest, TheHalfHeightDividerTopIsWalkableAcrossItsWidth) {
    GameMap const& map = cave();
    for (double const y_mm : {-28'000.0, -12'000.0, 0.0, 12'000.0, 28'000.0}) {
        for (double const dx_mm :
             {-k_divider_half_width_mm, -300.0, 0.0, 300.0, k_divider_half_width_mm}) {
            double const x_mm = k_divider_x_mm + dx_mm;
            double const top_mm = layerHeightMm(map, k_floor_layer, x_mm, y_mm) + k_divider_rise_mm;
            PlayerState state = makeAgent(x_mm, y_mm, top_mm + 200.0);
            for (int t = 0; t < 120; ++t) state = stepAgent(state, PlayerInputState{}, map);
            EXPECT_TRUE(state.live.body.grounded)
                << "not standing at (" << x_mm << ", " << y_mm << ")";
            EXPECT_NEAR(zMm(state), top_mm, 2.0)
                << "fell off the divider at (" << x_mm << ", " << y_mm << ")";
            EXPECT_NEAR(xMm(state), x_mm, 1.0)
                << "shoved sideways off the divider at (" << x_mm << ", " << y_mm << ")";
        }
    }
}

// An exit shaft's plan-view footprint -- the one place a round is SUPPOSED to
// be able to leave the cavern through.
bool overAnyShaft(double x_mm, double y_mm) {
    for (Shaft const& shaft : k_shafts) {
        if (std::hypot(x_mm - shaft.x_mm, y_mm - shaft.y_mm) <= shaft.radius_mm) return true;
    }
    return false;
}

// Rounds must not tunnel out of the cavern where its floor and
// ceiling converge (the rim blocks the ego fine). Every kind, every speed,
// every heading: a round fired at the rim stays inside the mountain -- it is
// stopped or detonates against the closing rock, is never buried in it, and
// never ends a tick out on the mountain's outer surface.
TEST(CavePlaytest, ARoundFiredAtTheConvergingRimNeverLeavesTheCavern) {
    GameMap const& map = cave();
    constexpr weapon::ProjectileType k_kinds[] = {
        weapon::ProjectileType::k_ball, weapon::ProjectileType::k_bullet_light,
        weapon::ProjectileType::k_disc, weapon::ProjectileType::k_grenade,
        weapon::ProjectileType::k_mortar_shell};
    for (weapon::ProjectileType const kind : k_kinds) {
        double const radius_mm = weapon::describe(kind).radius.numerical_value_in(mm);
        for (int spoke = 0; spoke < 8; ++spoke) {
            // Exactly between the side shafts, so an outward shot meets the
            // closing rim rather than an opening.
            double const angle = (spoke + 0.5) * M_PI / 4.0;
            for (double const speed : {20'000.0, 120'000.0, 400'000.0, 833'000.0}) {
                for (double const climb : {-0.3, 0.0, 0.3}) {
                    ProjectileState p;
                    p.spawn.weapon = referenceWeapon(kind);
                    // Just off the cavern floor, well inside the open dome.
                    // Outside the central exit shaft, well inside the rim.
                    double const start_x_mm = std::cos(angle) * 70'000.0;
                    double const start_y_mm = std::sin(angle) * 70'000.0;
                    double const start_z_mm =
                        layerHeightMm(map, k_floor_layer, start_x_mm, start_y_mm) + radius_mm +
                        1500.0;
                    p.live.position =
                        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(start_x_mm)),
                                               exactLengthFromMm(std::llround(start_y_mm)),
                                               exactLengthFromMm(std::llround(start_z_mm))};
                    p.live.prev_position = p.live.position;
                    p.live.velocity = Vec3<ExactSpeed>{
                        static_cast<std::int64_t>(std::llround(std::cos(angle) * speed)) * (mm / s),
                        static_cast<std::int64_t>(std::llround(std::sin(angle) * speed)) * (mm / s),
                        static_cast<std::int64_t>(std::llround(climb * speed)) * (mm / s)};
                    for (int t = 0; t < 300 && !p.live.should_despawn; ++t) {
                        p = stepProjectile(p, map, tickFromNanos(0), freeHeading());
                        double const x_mm = static_cast<double>(toMillimeters(p.live.position.x));
                        double const y_mm = static_cast<double>(toMillimeters(p.live.position.y));
                        double const z_mm = static_cast<double>(toMillimeters(p.live.position.z));
                        // Reaching an exit shaft is a legitimate way out of the
                        // cavern; this flight is about the rim, so it ends there.
                        if (overAnyShaft(x_mm, y_mm)) break;
                        ASSERT_FALSE(insideSolid(map, x_mm * mm, y_mm * mm, z_mm * mm,
                                                 k_ground_epsilon_mm * mm))
                            << "kind " << static_cast<int>(kind) << " spoke " << spoke << " speed "
                            << speed << " climb " << climb << ": buried at (" << x_mm << ", "
                            << y_mm << ", " << z_mm << ")";
                        ASSERT_LT(z_mm, layerHeightMm(map, k_mountain_top_layer, x_mm, y_mm))
                            << "kind " << static_cast<int>(kind) << " spoke " << spoke << " speed "
                            << speed << " climb " << climb << ": out on the mountain at (" << x_mm
                            << ", " << y_mm << ", " << z_mm << ")";
                    }
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
