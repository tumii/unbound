/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/ski_step.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/movement.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// step()'s "Ski field and movement" contract (physics_world.hpp), public state only, every suit.
// Seeds come from constants.hpp and suit numbers from suit::describe/thrustAccel; no seed value is
// restated.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::uint16_t k_yaw_px = 0;      // view along +x
constexpr std::uint16_t k_yaw_py = 16384;  // view along +y
constexpr std::uint16_t k_yaw_nx = 32768;  // view along -x
constexpr int k_one_second = 100;

// --- maps ---

// A big flat floor (80 m square) so a run at 20 m/s for a second never meets the edge.
GameMap bigFlat() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

// A big plane descending along +x at `deg` degrees.
GameMap bigSlopeDownX(double deg) {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    double const slope = -std::tan(deg * k_deg);
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, slope, 0.0, [slope](double x, double) { return slope * x; }));
    buildRegionIndex(&map);
    return map;
}
double slopeHeightMm(double deg, double x_mm) { return -std::tan(deg * k_deg) * x_mm; }

// bigFlat plus a tall box whose -x face stands at x = k_wall_face_x_mm along the whole y extent.
constexpr double k_wall_face_x_mm = 10'000.0;
constexpr double k_wall_feet_z_mm = 4000.0;  // floor far out of ski range
GameMap flatWithWall() {
    GameMap map = bigFlat();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_wall_face_x_mm + 1000.0;
    wall.center_z_mm = 10'000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 40'000.0;
    wall.half_z_mm = 10'000.0;
    map.structures.push_back(wall);
    return map;
}

// bigFlat plus a 1 m high, 40 m square box to ride on top of.
constexpr double k_top_mm = 1000.0;
GameMap flatWithTop() {
    GameMap map = bigFlat();
    StructurePrimitive top;
    top.kind = StructureKind::k_box;
    top.center_z_mm = k_top_mm / 2.0;
    top.half_x_mm = 20'000.0;
    top.half_y_mm = 20'000.0;
    top.half_z_mm = k_top_mm / 2.0;
    map.structures.push_back(top);
    return map;
}

// --- bodies and stepping ---

double radiusMm(suit::SuitType suit) { return suitCapsule(suit).radiusMm().numerical_value_in(mm); }
double layerMm() { return Length{k_ski_layer}.numerical_value_in(mm); }

PlayerState bodyAt(suit::SuitType suit, double x, double y, double z, double vx = 0.0,
                   double vy = 0.0, double vz = 0.0) {
    PlayerState p;
    p.spawn.agent_id = 3;
    p.spawn.suit_type = suit;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                                  exactLengthFromMm(std::llround(y)),
                                                  exactLengthFromMm(std::llround(z))};
    p.live.body.prev_position = p.live.body.position;
    auto mms = [](double v) { return std::llround(v * 1000.0) * mm / s; };
    p.live.body.velocity = Vec3<ExactSpeed>{mms(vx), mms(vy), mms(vz)};
    return p;
}

// Already skiing along `heading` (as a previous tick would have left it), feet at the layer.
PlayerState skierOnFlat(suit::SuitType suit, double vx, double vy, Vec3<double> heading) {
    PlayerState p = bodyAt(suit, -20'000.0, 0.0, layerMm(), vx, vy, 0.0);
    p.live.body.skiing = true;
    p.live.body.grounded = true;
    p.live.body.ski_normal = Vec3<double>{0.0, 0.0, 1.0};
    p.live.body.ski_heading = heading;
    return p;
}

// Beside the wall, the capsule `gap_mm` off its face, high above the floor.
PlayerState besideWall(suit::SuitType suit, double gap_mm, double vy = 0.0, double vz = 0.0) {
    return bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - gap_mm, 0.0, k_wall_feet_z_mm, 0.0, vy,
                  vz);
}

Vec3<Length> feetOf(PlayerState const& p) {
    return Vec3<Length>{Length{p.live.body.position.x}, Length{p.live.body.position.y},
                        Length{p.live.body.position.z}};
}
Vec3<Speed> velocityOf(PlayerState const& p) {
    return Vec3<Speed>{Speed{p.live.body.velocity.x}, Speed{p.live.body.velocity.y},
                       Speed{p.live.body.velocity.z}};
}
Vec3<double> velocityMms(PlayerState const& p) {
    return Vec3<double>{static_cast<double>(p.live.body.velocity.x.numerical_value_in(mm / s)),
                        static_cast<double>(p.live.body.velocity.y.numerical_value_in(mm / s)),
                        static_cast<double>(p.live.body.velocity.z.numerical_value_in(mm / s))};
}
double horizontalSpeedMms(PlayerState const& p) {
    Vec3<double> const v = velocityMms(p);
    return std::hypot(v.x, v.y);
}
double zMm(PlayerState const& p) {
    return static_cast<double>(p.live.body.position.z.numerical_value_in(mm));
}

SkiSurface surfaceOf(PlayerState const& p, GameMap const& map) {
    return skiSurface(map, map.structures, feetOf(p), suitCapsule(p.spawn.suit_type), skiUp(p));
}

PlayerInputState ski(std::uint16_t yaw = k_yaw_px) {
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.view_yaw = yaw;
    return in;
}
PlayerInputState skiAttach(std::uint16_t yaw) {
    PlayerInputState in = ski(yaw);
    in.controls.attach_held = true;
    return in;
}

struct Stepper {
    GameMap const& map;
    MovementConstraint constraint = freeHeading();
    int tick = 0;
    /// The presentation sample of the latest step (`AgentStep::presentation`).
    PresentationSample sample;
    AgentStep once(PlayerState const& s, PlayerInputState in) {
        ++tick;
        TickPoint const now = tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
        in.controls.tick = now;
        AgentStep stepped = step(s, in, now, map, constraint, map.structures);
        sample = stepped.presentation;
        return stepped;
    }
    PlayerState run(PlayerState s, int ticks, PlayerInputState const& in,
                    std::function<void(int, PlayerState const&)> const& each = {}) {
        for (int t = 0; t < ticks; ++t) {
            s = once(s, in).state;
            if (each) each(t, s);
        }
        return s;
    }
};

double angleBetween(Vec3<double> const& a, Vec3<double> const& b) {
    double const c = dot(a, b) / (magnitude(a) * magnitude(b));
    return std::acos(std::clamp(c, -1.0, 1.0));
}
Vec3<double> horizontal(Vec3<double> const& v) { return Vec3<double>{v.x, v.y, 0.0}; }

// The tolerance on a stored, quantized unit vector (k_attach_normal_scale per axis).
double const k_quantum_angle = 3.0 / k_attach_normal_scale;

// --- the suit numbers the lock depends on ---

TEST(SkiStepTest, EverySuitsThrustExceedsHalfGravity) {
    for (suit::SuitType suit : k_suits) {
        EXPECT_GT(thrustAccel(suit), k_gravity / 2.0) << suit::name(suit);
    }
}

// --- Hover ---

void expectHoversAtTheLayer(PlayerState start, GameMap const& map, PlayerInputState const& in,
                            MovementConstraint constraint, char const* where) {
    Stepper stepper{map, constraint};
    double worst_mm = 0.0;
    stepper.run(start, 2 * k_one_second, in, [&](int t, PlayerState const& s) {
        if (t < k_one_second) return;
        SkiSurface const surface = surfaceOf(s, map);
        ASSERT_TRUE(surface.found) << where << " tick " << t;
        EXPECT_QUANTITY_NEAR(Length{k_ski_layer}, surface.distance, 10.0 * mm)
            << where << " " << suit::name(start.spawn.suit_type) << " tick " << t;
        EXPECT_TRUE(s.live.body.skiing) << where << " tick " << t;
        worst_mm = std::max(
            worst_mm, std::abs((surface.distance - Length{k_ski_layer}).numerical_value_in(mm)));
    });
    ::testing::Test::RecordProperty(
        where + std::string("_") + std::string(suit::name(start.spawn.suit_type)) + "_worst_mm",
        std::to_string(worst_mm));
}

TEST(SkiStepTest, AtRestOnFlatTerrainTheBodySettlesAtTheLayer) {
    GameMap const map = bigFlat();
    for (suit::SuitType suit : k_suits) {
        expectHoversAtTheLayer(bodyAt(suit, 0.0, 0.0, 0.0), map, ski(), freeHeading(), "flat");
    }
}

TEST(SkiStepTest, SlidingDownAThirtyDegreeSlopeTheBodyHoldsTheLayer) {
    constexpr double k_slope_deg = 30.0;
    GameMap const map = bigSlopeDownX(k_slope_deg);
    for (suit::SuitType suit : k_suits) {
        double const x0 = -30'000.0;
        expectHoversAtTheLayer(bodyAt(suit, x0, 0.0, slopeHeightMm(k_slope_deg, x0)), map, ski(),
                               freeHeading(), "slope");
    }
}

TEST(SkiStepTest, AtRestOnAFlatStructureTopTheBodySettlesAtTheLayer) {
    GameMap const map = flatWithTop();
    for (suit::SuitType suit : k_suits) {
        expectHoversAtTheLayer(bodyAt(suit, 0.0, 0.0, k_top_mm), map, ski(), freeHeading(),
                               "structure top");
    }
}

TEST(SkiStepTest, LockedOnAPlumbWallTheBodyHoldsTheLayer) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        expectHoversAtTheLayer(besideWall(suit, layerMm()), map, skiAttach(k_yaw_py), freeHeading(),
                               "wall");
    }
}

TEST(SkiStepTest, AClampedSessionHoversAlongTheSliceAndNeverLocks) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        expectHoversAtTheLayer(bodyAt(suit, 0.0, 0.0, 0.0), map, skiAttach(k_yaw_px),
                               MovementConstraint{}, "clamped flat");
        Stepper stepper{map, MovementConstraint{}};
        stepper.run(besideWall(suit, layerMm()), k_one_second, skiAttach(k_yaw_px),
                    [&](int t, PlayerState const& s) {
                        ASSERT_FALSE(s.live.body.ski_locked) << suit::name(suit) << " tick " << t;
                    });
    }
}

// --- Range ---

TEST(SkiStepTest, JustBeyondRangeSkiHeldChangesNothing) {
    GameMap const map = bigFlat();
    for (suit::SuitType suit : k_suits) {
        double const z = Length{k_ski_range}.numerical_value_in(mm) + 20.0;
        PlayerState const start = bodyAt(suit, 0.0, 0.0, z, 3.0, 1.0, -0.2);
        Stepper a{map};
        Stepper b{map};
        PlayerState const skied = a.once(start, ski()).state;
        PlayerState const released = b.once(start, PlayerInputState{}).state;
        EXPECT_EQ(skied.live.body.position.x, released.live.body.position.x);
        EXPECT_EQ(skied.live.body.position.y, released.live.body.position.y);
        EXPECT_EQ(skied.live.body.position.z, released.live.body.position.z);
        EXPECT_EQ(skied.live.body.velocity.x, released.live.body.velocity.x);
        EXPECT_EQ(skied.live.body.velocity.y, released.live.body.velocity.y);
        EXPECT_EQ(skied.live.body.velocity.z, released.live.body.velocity.z);
        EXPECT_FALSE(skied.live.body.skiing);
    }
}

TEST(SkiStepTest, ACeilingAboveTheHeadNeverBearsTheField) {
    for (suit::SuitType suit : k_suits) {
        GameMap map = bigFlat();
        double const feet_z = 4000.0;
        double const head = feet_z + suitCapsule(suit).heightMm().numerical_value_in(mm);
        StructurePrimitive slab;
        slab.kind = StructureKind::k_box;
        slab.center_z_mm = head + 100.0 + 500.0;
        slab.half_x_mm = 10'000.0;
        slab.half_y_mm = 10'000.0;
        slab.half_z_mm = 500.0;
        map.structures.push_back(slab);
        PlayerState const start = bodyAt(suit, 0.0, 0.0, feet_z);
        Stepper a{map};
        Stepper b{map};
        PlayerState const skied = a.once(start, ski()).state;
        PlayerState const released = b.once(start, PlayerInputState{}).state;
        EXPECT_FALSE(skied.live.body.skiing);
        EXPECT_EQ(skied.live.body.velocity.z, released.live.body.velocity.z);
    }
}

// --- Heading ---

TEST(SkiStepTest, AHundredEightyDegreeViewJumpTurnsTheHeadingAtMostTheRateLimitPerTick) {
    GameMap const map = bigFlat();
    double const max_step =
        (k_ski_heading_max_rate * k_physics_tick).numerical_value_in(mp_units::one);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState s = skierOnFlat(suit, 15.0, 0.0, Vec3<double>{1.0, 0.0, 0.0});
        PlayerInputState forward = ski(k_yaw_px);
        forward.controls.move_forward = true;
        s = stepper.run(s, 10, forward);
        Vec3<double> const before_jump = s.live.body.ski_heading;
        PlayerInputState back = ski(k_yaw_nx);
        back.controls.move_forward = true;
        for (int t = 0; t < 50; ++t) {
            Vec3<double> const prev = s.live.body.ski_heading;
            s = stepper.once(s, back).state;
            ASSERT_TRUE(s.live.body.skiing) << suit::name(suit) << " tick " << t;
            EXPECT_LE(angleBetween(prev, s.live.body.ski_heading), max_step + k_quantum_angle)
                << suit::name(suit) << " tick " << t;
        }
        // It did turn toward the new view, not stay put.
        EXPECT_GT(angleBetween(before_jump, s.live.body.ski_heading), 0.5) << suit::name(suit);
    }
}

TEST(SkiStepTest, WithoutACommandTheHeadingFollowsTheVelocity) {
    GameMap const map = bigFlat();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState const s =
            stepper.once(skierOnFlat(suit, 6.0, 8.0, Vec3<double>{1.0, 0.0, 0.0}), ski()).state;
        Vec3<double> const v = horizontal(velocityMms(s));
        EXPECT_LT(angleBetween(s.live.body.ski_heading, v), k_quantum_angle + 1e-3)
            << suit::name(suit);
    }
}

// --- Omni ---

TEST(SkiStepTest, OmniOnAUniformSlopeTheVelocityTurnsTowardTheFallLine) {
    constexpr double k_slope_deg = 20.0;
    GameMap const map = bigSlopeDownX(k_slope_deg);
    Vec3<double> const fall_line{1.0, 0.0, 0.0};
    for (suit::SuitType suit : k_suits) {
        double const x0 = -20'000.0;
        PlayerState s =
            bodyAt(suit, x0, -10'000.0, slopeHeightMm(k_slope_deg, x0) + layerMm(), 0.0, 8.0, 0.0);
        Stepper stepper{map};
        double previous = angleBetween(horizontal(velocityMms(s)), fall_line);
        for (int sample = 0; sample < 4; ++sample) {
            s = stepper.run(s, 25, ski());
            double const now = angleBetween(horizontal(velocityMms(s)), fall_line);
            EXPECT_LT(now, previous) << suit::name(suit) << " sample " << sample;
            previous = now;
        }
        EXPECT_TRUE(s.live.body.skiing);
    }
}

// --- Rails ---

TEST(SkiStepTest, ForwardAlongTheVelocityLosesOnlyWhatAirDragTakes) {
    GameMap const map = bigFlat();
    for (suit::SuitType suit : k_suits) {
        PlayerInputState forward = ski(k_yaw_px);
        forward.controls.move_forward = true;
        Stepper a{map};
        PlayerState const skied =
            a.once(skierOnFlat(suit, 20.0, 0.0, Vec3<double>{1.0, 0.0, 0.0}), forward).state;
        Stepper b{map};
        PlayerState const flying =
            b.once(bodyAt(suit, -20'000.0, 0.0, 5000.0, 20.0, 0.0, 0.0), PlayerInputState{}).state;
        EXPECT_NEAR(horizontalSpeedMms(skied), horizontalSpeedMms(flying), 2.0) << suit::name(suit);
        EXPECT_LT(horizontalSpeedMms(skied), 20'000.0) << suit::name(suit);
    }
}

TEST(SkiStepTest, ForwardRemovesASidewaysVelocityUpToTheEdgeCapInOneTick) {
    GameMap const map = bigFlat();
    for (suit::SuitType suit : k_suits) {
        PlayerInputState forward = ski(k_yaw_px);
        forward.controls.move_forward = true;
        Speed const cap_step = skiEdgeCap(20.0 * m / s) * k_physics_tick;
        double const lateral = 0.9 * cap_step.numerical_value_in(m / s);
        Stepper stepper{map};
        PlayerState const s =
            stepper.once(skierOnFlat(suit, 20.0, lateral, Vec3<double>{1.0, 0.0, 0.0}), forward)
                .state;
        EXPECT_LE(std::abs(velocityMms(s).y), 1.0) << suit::name(suit);
    }
}

// --- Three modes ---

struct ModeResult {
    double turn = 0.0;
    double speed_lost_mms = 0.0;
};

ModeResult runMode(suit::SuitType suit, bool forward, bool side) {
    GameMap const map = bigFlat();
    PlayerInputState in = ski(k_yaw_px);
    in.controls.move_forward = forward;
    in.controls.move_right = side;
    PlayerState const start = skierOnFlat(suit, 20.0, 0.0, Vec3<double>{1.0, 0.0, 0.0});
    Stepper stepper{map};
    PlayerState const end = stepper.run(start, k_one_second, in);
    return ModeResult{angleBetween(horizontal(velocityMms(start)), horizontal(velocityMms(end))),
                      horizontalSpeedMms(start) - horizontalSpeedMms(end)};
}

// Forward turns least, and both side modes do turn.
TEST(SkiStepTest, ForwardTurnsLeastAndBothSideModesTurn) {
    for (suit::SuitType suit : k_suits) {
        ModeResult const f = runMode(suit, true, false);
        ModeResult const fs = runMode(suit, true, true);
        ModeResult const sd = runMode(suit, false, true);
        EXPECT_LT(f.turn, fs.turn) << suit::name(suit);
        EXPECT_LT(f.turn, sd.turn) << suit::name(suit);
        // "Turns" means more than a stored heading's quantization can account for.
        EXPECT_GT(fs.turn, k_quantum_angle) << suit::name(suit);
        EXPECT_GT(sd.turn, k_quantum_angle) << suit::name(suit);
    }
}

TEST(SkiStepTest, ForwardLosesLessSpeedThanForwardSideWhichLosesLessThanSide) {
    for (suit::SuitType suit : k_suits) {
        ModeResult const f = runMode(suit, true, false);
        ModeResult const fs = runMode(suit, true, true);
        ModeResult const sd = runMode(suit, false, true);
        EXPECT_LT(f.speed_lost_mms, fs.speed_lost_mms) << suit::name(suit);
        EXPECT_LT(fs.speed_lost_mms, sd.speed_lost_mms) << suit::name(suit);
    }
}

// --- Lock gating ---

TEST(SkiStepTest, NoLockWithoutAttachOrWithoutSki) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerInputState attach_only;
        attach_only.controls.attach_held = true;
        attach_only.controls.view_yaw = k_yaw_py;
        for (PlayerInputState const& in : {ski(k_yaw_py), attach_only}) {
            Stepper stepper{map};
            stepper.run(besideWall(suit, layerMm()), 20, in, [&](int t, PlayerState const& s) {
                ASSERT_FALSE(s.live.body.ski_locked) << suit::name(suit) << " tick " << t;
            });
        }
    }
}

TEST(SkiStepTest, AFiftyFiveDegreeFaceNeverLocks) {
    constexpr double k_slope_deg = 55.0;
    GameMap const map = bigSlopeDownX(k_slope_deg);
    for (suit::SuitType suit : k_suits) {
        double const x0 = -10'000.0;
        Stepper stepper{map};
        bool skied = false;
        stepper.run(bodyAt(suit, x0, 0.0, slopeHeightMm(k_slope_deg, x0) + layerMm()), 50,
                    skiAttach(k_yaw_py), [&](int t, PlayerState const& s) {
                        skied = skied || s.live.body.skiing;
                        ASSERT_FALSE(s.live.body.ski_locked) << suit::name(suit) << " tick " << t;
                    });
        EXPECT_TRUE(skied) << suit::name(suit);
    }
}

// --- Lock holds ---

TEST(SkiStepTest, ALockedBodyAtRestOnAPlumbWallDoesNotSinkWhileItHasEnergy) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState start = besideWall(suit, layerMm());
        start.live.vitals.energy = suit::describe(suit).energy / 2;
        double const z0 = zMm(start);
        double lowest_vz = 0.0;
        Stepper stepper{map};
        PlayerState const end = stepper.run(
            start, 2 * k_one_second, skiAttach(k_yaw_py), [&](int t, PlayerState const& s) {
                ASSERT_TRUE(s.live.body.ski_locked) << suit::name(suit) << " tick " << t;
                ASSERT_GT(s.live.vitals.energy, 0);
                lowest_vz = std::min(lowest_vz, velocityMms(s).z);
            });
        EXPECT_GE(lowest_vz, -5.0) << suit::name(suit);
        EXPECT_GE(zMm(end), z0 - Length{k_ski_layer_ramp}.numerical_value_in(mm))
            << suit::name(suit);
    }
}

// Step 9/13: a tick whose assist costs energy regenerates none, so holding at rest drains the
// pool over time rather than merely lagging a regen-only body.
TEST(SkiStepTest, ALockedBodyAtRestLosesEnergyOverTime) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState start = besideWall(suit, layerMm());
        start.live.vitals.energy = suit::describe(suit).energy / 2;
        Stepper a{map};
        PlayerState const half = a.run(start, k_one_second / 2, skiAttach(k_yaw_py));
        ASSERT_TRUE(half.live.body.ski_locked) << suit::name(suit);
        PlayerState const full = a.run(half, k_one_second / 2, skiAttach(k_yaw_py));
        ASSERT_TRUE(full.live.body.ski_locked) << suit::name(suit);
        EXPECT_LT(half.live.vitals.energy, start.live.vitals.energy) << suit::name(suit);
        EXPECT_LT(full.live.vitals.energy, half.live.vitals.energy) << suit::name(suit);
    }
}

// Step 9: with an empty pool the assist is unfunded, nothing regenerates, and the skier slides.
TEST(SkiStepTest, ALockedBodyWithAnEmptyPoolStaysEmptyAndSlidesDown) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState s = stepper.run(besideWall(suit, layerMm()), 20, skiAttach(k_yaw_py));
        ASSERT_TRUE(s.live.body.ski_locked) << suit::name(suit);
        s.live.vitals.energy = 0;
        double const z0 = zMm(s);
        s = stepper.run(
            s, k_one_second / 2, skiAttach(k_yaw_py), [&](int t, PlayerState const& now) {
                ASSERT_EQ(now.live.vitals.energy, 0) << suit::name(suit) << " tick " << t;
            });
        EXPECT_LT(velocityMms(s).z, 0.0) << suit::name(suit);
        EXPECT_LT(zMm(s), z0) << suit::name(suit);
    }
}

TEST(SkiStepTest, AtAnEdgeCapOfAtLeastGravityTheLockCostsNothing) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        constexpr double k_along_ms = 15.0;
        ASSERT_GE(skiEdgeCap(12.0 * m / s), Acceleration{k_gravity});
        PlayerState start = besideWall(suit, layerMm(), k_along_ms);
        start.live.vitals.energy = suit::describe(suit).energy / 2;
        Stepper a{map};
        PlayerState const locked =
            a.run(start, 30, skiAttach(k_yaw_py), [&](int t, PlayerState const& s) {
                ASSERT_TRUE(s.live.body.ski_locked) << suit::name(suit) << " tick " << t;
                ASSERT_GE(horizontalSpeedMms(s), 12'000.0);
            });
        PlayerState flyer = bodyAt(suit, -20'000.0, 0.0, 30'000.0);
        flyer.live.vitals.energy = start.live.vitals.energy;
        Stepper b{map};
        PlayerState const free = b.run(flyer, 30, PlayerInputState{});
        EXPECT_EQ(locked.live.vitals.energy, free.live.vitals.energy) << suit::name(suit);
        EXPECT_EQ(locked.live.body.ski_lock_drain_millis, 0) << suit::name(suit);
    }
}

// funded = min(1, energy / (k_energy_drain_per_second * tick)) reads the tick-start pool, so a
// tick that starts empty gets no assist and the edge alone cannot hold a resting body.
TEST(SkiStepTest, ATickThatStartsWithAnEmptyPoolSinksWhereAFundedOneHolds) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper a{map};
        PlayerState const locked = a.run(besideWall(suit, layerMm()), 20, skiAttach(k_yaw_py));
        ASSERT_TRUE(locked.live.body.ski_locked);
        ASSERT_GE(velocityMms(locked).z, -5.0);
        PlayerState empty = locked;
        empty.live.vitals.energy = 0;
        PlayerState const funded_next = a.once(locked, skiAttach(k_yaw_py)).state;
        Stepper b{map};
        b.tick = a.tick - 1;
        PlayerState const empty_next = b.once(empty, skiAttach(k_yaw_py)).state;
        EXPECT_GE(velocityMms(funded_next).z, -5.0) << suit::name(suit);
        EXPECT_LT(velocityMms(empty_next).z, velocityMms(funded_next).z - 10.0) << suit::name(suit);
    }
}

// --- determinism of the rules (layer fade, costed lock with no regen) ---

struct Trace {
    std::vector<PlayerState> states;
    bool fade_band = false;    // a tick started strictly inside (layer, layer + ramp)
    bool costed_lock = false;  // a locked tick lost energy
};

Trace skiFadeAndLock(suit::SuitType suit) {
    Trace trace;
    double const layer = layerMm();
    double const ramp = Length{k_ski_layer_ramp}.numerical_value_in(mm);
    auto record = [&](GameMap const& map, PlayerState s, PlayerInputState const& in, int ticks) {
        Stepper stepper{map};
        for (int t = 0; t < ticks; ++t) {
            SkiSurface const surface = surfaceOf(s, map);
            double const d = surface.distance.numerical_value_in(mm);
            trace.fade_band = trace.fade_band || (surface.found && d > layer && d < layer + ramp);
            PlayerState const next = stepper.once(s, in).state;
            trace.costed_lock =
                trace.costed_lock ||
                (next.live.body.ski_locked && next.live.vitals.energy < s.live.vitals.energy);
            trace.states.push_back(next);
            s = next;
        }
    };
    constexpr double k_slope_deg = 30.0;
    double const x0 = -30'000.0;
    record(bigSlopeDownX(k_slope_deg),
           bodyAt(suit, x0, 0.0, slopeHeightMm(k_slope_deg, x0) + layer + ramp / 2.0), ski(),
           k_one_second);
    PlayerState wall = besideWall(suit, layer + ramp / 2.0);
    wall.live.vitals.energy = suit::describe(suit).energy / 2;
    record(flatWithWall(), wall, skiAttach(k_yaw_py), k_one_second);
    return trace;
}

TEST(SkiStepTest, SkiingThroughTheFadeBandAndACostedLockReSimulatesBitIdentically) {
    for (suit::SuitType suit : k_suits) {
        Trace const a = skiFadeAndLock(suit);
        Trace const b = skiFadeAndLock(suit);
        EXPECT_TRUE(a.fade_band) << suit::name(suit) << ": the scenario never entered the fade";
        EXPECT_TRUE(a.costed_lock) << suit::name(suit) << ": the scenario never paid for a lock";
        ASSERT_EQ(a.states.size(), b.states.size());
        for (std::size_t i = 0; i < a.states.size(); ++i) {
            PlayerState const& x = a.states[i];
            PlayerState const& y = b.states[i];
            ASSERT_EQ(x.live.body.position.x, y.live.body.position.x)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.position.y, y.live.body.position.y)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.position.z, y.live.body.position.z)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.velocity.x, y.live.body.velocity.x)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.velocity.y, y.live.body.velocity.y)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.velocity.z, y.live.body.velocity.z)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.vitals.energy, y.live.vitals.energy)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.ski_lock_drain_millis, y.live.body.ski_lock_drain_millis)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.skiing, y.live.body.skiing) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.ski_locked, y.live.body.ski_locked)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.ski_heading.x, y.live.body.ski_heading.x)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.ski_heading.y, y.live.body.ski_heading.y)
                << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.live.body.ski_heading.z, y.live.body.ski_heading.z)
                << suit::name(suit) << " tick " << i;
        }
    }
}

// --- attach_work_mm_s, through stepWorld ---

// One agent stepped through stepWorld on `map` in a free-heading session.
struct WorldStepper {
    GameMap const& map;
    WorldState world;
    WorldStepper(GameMap const& m, PlayerState agent) : map(m) {
        world.rules.constraint = freeHeading();
        world.agents.push_back(agent);
    }
    PlayerState const& once(PlayerInputState in) {
        WorldInput input;
        input.agent_inputs.push_back(in);
        world = stepWorld(world, input, map);
        return world.agents.at(0);
    }
};

TEST(AttachWorkTest, ZeroOnTheGroundAirborneAndSkiingUnlocked) {
    GameMap const map = bigFlat();
    for (suit::SuitType suit : k_suits) {
        WorldStepper ground{map, bodyAt(suit, -20'000.0, 0.0, 0.0)};
        PlayerInputState walk;
        walk.controls.view_yaw = k_yaw_px;
        for (int t = 0; t < 20; ++t) {
            EXPECT_EQ(ground.once(walk).live.body.attach_work_mm_s, 0) << suit::name(suit) << t;
        }
        WorldStepper air{map, bodyAt(suit, -20'000.0, 0.0, 30'000.0, 10.0, 0.0, 0.0)};
        for (int t = 0; t < 20; ++t) {
            PlayerState const& s = air.once(skiAttach(k_yaw_px));
            ASSERT_FALSE(s.live.body.grounded);
            EXPECT_EQ(s.live.body.attach_work_mm_s, 0) << suit::name(suit) << t;
        }
        WorldStepper skier{map, skierOnFlat(suit, 10.0, 0.0, Vec3<double>{1.0, 0.0, 0.0})};
        bool skied = false;
        for (int t = 0; t < 20; ++t) {
            PlayerState const& s = skier.once(skiAttach(k_yaw_py));
            skied = skied || s.live.body.skiing;
            ASSERT_FALSE(s.live.body.ski_locked);
            EXPECT_EQ(s.live.body.attach_work_mm_s, 0) << suit::name(suit) << t;
        }
        EXPECT_TRUE(skied) << suit::name(suit);
    }
}

// A run along the wall that also drives into it: the layer and the wall resolution work on the
// body every locked tick of the approach.
TEST(AttachWorkTest, PositiveOnALockedTickThatCarvesAndZeroOnTheTickTheLockEnds) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState start = besideWall(suit, layerMm(), 15.0);
        start.live.body.velocity.x = 4000 * mm / s;
        WorldStepper stepper{map, start};
        bool carved = false;
        for (int t = 0; t < 5; ++t) {
            PlayerState const& s = stepper.once(skiAttach(k_yaw_py));
            ASSERT_TRUE(s.live.body.ski_locked) << suit::name(suit) << " tick " << t;
            carved = carved || s.live.body.attach_work_mm_s > 0;
        }
        EXPECT_TRUE(carved) << suit::name(suit);

        PlayerInputState jump = skiAttach(k_yaw_py);
        jump.intents.jump_pressed = true;
        PlayerState const& jumped = stepper.once(jump);
        ASSERT_FALSE(jumped.live.body.ski_locked) << suit::name(suit);
        EXPECT_EQ(jumped.live.body.attach_work_mm_s, 0) << suit::name(suit);
    }
}

// The contacts' removed_normal_speed is a term of the attach work: on the first locked tick, two
// drives that both reach the wall differ in attach work by their difference in closing speed
// (mm/s), the other terms staying close. Both speeds carry the body across the layer gap in a tick.
TEST(AttachWorkTest, AFasterDriveIntoTheWallAddsItsClosingSpeed) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        auto first_tick = [&](std::int64_t into_mm_s) {
            PlayerState start = besideWall(suit, layerMm(), 15.0);
            start.live.body.velocity.x = into_mm_s * mm / s;
            WorldStepper stepper{map, start};
            PlayerState const s = stepper.once(skiAttach(k_yaw_py));
            EXPECT_TRUE(s.live.body.ski_locked) << suit::name(suit);
            return static_cast<double>(s.live.body.attach_work_mm_s);
        };
        double const slow = first_tick(14000);
        double const fast = first_tick(18000);
        EXPECT_NEAR(fast - slow, 4000.0, 400.0) << suit::name(suit) << " " << slow << " " << fast;
    }
}

// --- Upward kept ---

TEST(SkiStepTest, LockedMovingUpTheFaceKeepsItsUpwardSpeedButForGravity) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState locked =
            stepper.once(besideWall(suit, layerMm(), 5.0), skiAttach(k_yaw_py)).state;
        ASSERT_TRUE(locked.live.body.ski_locked);
        locked.live.body.velocity.z = 3000 * mm / s;
        double const gravity_step =
            (Acceleration{k_gravity} * k_physics_tick).numerical_value_in(mm / s);
        PlayerState const next = stepper.once(locked, skiAttach(k_yaw_py)).state;
        EXPECT_TRUE(next.live.body.ski_locked);
        EXPECT_GE(velocityMms(next).z, 3000.0 - gravity_step - 2.0) << suit::name(suit);
    }
}

// --- Jump ---

TEST(SkiStepTest, AJumpWhileSkiingPushesAlongTheSkiNormal) {
    GameMap const map = bigFlat();
    for (suit::SuitType suit : k_suits) {
        PlayerState const start = skierOnFlat(suit, 10.0, 0.0, Vec3<double>{1.0, 0.0, 0.0});
        PlayerInputState jump = ski();
        jump.intents.jump_pressed = true;
        Stepper a{map};
        Stepper b{map};
        PlayerState const jumped = a.once(start, jump).state;
        PlayerState const stayed = b.once(start, ski()).state;
        Vec3<Speed> const impulse =
            jumpImpulse(suit, velocityOf(start), Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{});
        EXPECT_NEAR(velocityMms(jumped).z - velocityMms(stayed).z,
                    impulse.z.numerical_value_in(mm / s), 2.0)
            << suit::name(suit);
    }
}

TEST(SkiStepTest, AJumpFromALockLeavesAwayFromTheWallAndEndsTheLock) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState const locked =
            stepper.run(besideWall(suit, layerMm(), 5.0), 10, skiAttach(k_yaw_py));
        ASSERT_TRUE(locked.live.body.ski_locked);
        Vec3<double> const n = locked.live.body.ski_normal;
        PlayerInputState jump = skiAttach(k_yaw_py);
        jump.intents.jump_pressed = true;
        PlayerState const jumped = stepper.once(locked, jump).state;
        EXPECT_FALSE(jumped.live.body.ski_locked) << suit::name(suit);
        Vec3<Speed> const impulse = jumpImpulse(suit, velocityOf(locked), n, Vec3<double>{});
        double const away = dot(velocityMms(jumped) - velocityMms(locked), n);
        EXPECT_GT(away, 0.5 * dot(impulse, n).numerical_value_in(mm / s)) << suit::name(suit);
        // And it does leave: a few ticks later the wall is farther than the layer.
        PlayerState const later = stepper.run(jumped, 10, ski(k_yaw_py));
        EXPECT_LT(later.live.body.position.x, locked.live.body.position.x) << suit::name(suit);
    }
}

// A body locked on the wall (ten ticks of ski + attach), every suit.
PlayerState lockedOnWall(Stepper* stepper, suit::SuitType suit) {
    return stepper->run(besideWall(suit, layerMm(), 5.0), 10, skiAttach(k_yaw_py));
}

TEST(SkiStepTest, AJumpFromALockActsAsAttachHeldThatTick) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper lock_stepper{map};
        PlayerState const locked = lockedOnWall(&lock_stepper, suit);
        ASSERT_TRUE(locked.live.body.ski_locked) << suit::name(suit);
        PlayerInputState held = skiAttach(k_yaw_py);
        held.intents.jump_pressed = true;
        PlayerInputState released = ski(k_yaw_py);
        released.intents.jump_pressed = true;
        Stepper a{map};
        Stepper b{map};
        a.tick = b.tick = lock_stepper.tick;
        PlayerState const with_attach = a.once(locked, held).state;
        PlayerState const without = b.once(locked, released).state;
        auto const& va = with_attach.live.body.velocity;
        auto const& vb = without.live.body.velocity;
        EXPECT_QUANTITY_EQ(va.x, vb.x) << suit::name(suit);
        EXPECT_QUANTITY_EQ(va.y, vb.y) << suit::name(suit);
        EXPECT_QUANTITY_EQ(va.z, vb.z) << suit::name(suit);
        auto const& pa = with_attach.live.body.position;
        auto const& pb = without.live.body.position;
        EXPECT_QUANTITY_EQ(pa.x, pb.x) << suit::name(suit);
        EXPECT_QUANTITY_EQ(pa.y, pb.y) << suit::name(suit);
        EXPECT_QUANTITY_EQ(pa.z, pb.z) << suit::name(suit);
        EXPECT_FALSE(without.live.body.ski_locked) << suit::name(suit);
    }
}

TEST(SkiStepTest, ALockedJumpDropsTheVelocityIntoTheFace) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper lock_stepper{map};
        PlayerState const locked = lockedOnWall(&lock_stepper, suit);
        ASSERT_TRUE(locked.live.body.ski_locked) << suit::name(suit);
        Vec3<double> const n = locked.live.body.ski_normal;  // outward, about -x
        PlayerState pressing = locked;
        pressing.live.body.velocity.x = pressing.live.body.velocity.x + 2000 * mm / s;  // into it
        PlayerInputState jump = skiAttach(k_yaw_py);
        jump.intents.jump_pressed = true;
        Stepper a{map};
        Stepper b{map};
        a.tick = b.tick = lock_stepper.tick;
        PlayerState const from_rest = a.once(locked, jump).state;
        PlayerState const from_pressing = b.once(pressing, jump).state;
        double const away_rest = dot(velocityMms(from_rest), n);
        double const away_pressing = dot(velocityMms(from_pressing), n);
        EXPECT_GT(away_pressing, 0.0) << suit::name(suit);
        EXPECT_NEAR(away_pressing, away_rest, 2.0) << suit::name(suit);
    }
}

TEST(SkiStepTest, ALockedJumpWithAKeyIntoTheFacePushesOffLikeOneWithout) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper lock_stepper{map};
        PlayerState const locked = lockedOnWall(&lock_stepper, suit);
        ASSERT_TRUE(locked.live.body.ski_locked) << suit::name(suit);
        Vec3<double> const n = locked.live.body.ski_normal;
        PlayerInputState plain = skiAttach(k_yaw_py);
        plain.intents.jump_pressed = true;
        PlayerInputState toward = plain;
        toward.controls.move_right = true;  // view along +y: right is +x, into the wall
        Stepper a{map};
        Stepper b{map};
        a.tick = b.tick = lock_stepper.tick;
        PlayerState const off_plain = a.once(locked, plain).state;
        PlayerState const off_toward = b.once(locked, toward).state;
        double const away_plain = dot(velocityMms(off_plain), n);
        double const away_toward = dot(velocityMms(off_toward), n);
        EXPECT_GT(away_toward, 0.0) << suit::name(suit);
        EXPECT_NEAR(away_toward, away_plain, 2.0) << suit::name(suit);
        double const speed = std::sqrt(dot(velocityMms(locked), velocityMms(locked)));
        double const one_turn =
            (k_ski_heading_max_rate * k_physics_tick).numerical_value_in(mp_units::one);
        EXPECT_LE(velocityMms(off_toward).z - velocityMms(off_plain).z, speed * one_turn + 2.0)
            << suit::name(suit);
        EXPECT_GE(velocityMms(off_toward).z, velocityMms(off_plain).z - 2.0) << suit::name(suit);
    }
}

// --- No leg drive while skiing ---

TEST(SkiStepTest, SkiAndADirectionBelowTheSpeedGateStillRuns) {
    GameMap const map = bigFlat();
    for (suit::SuitType suit : k_suits) {
        PlayerInputState in = ski(k_yaw_px);
        in.controls.move_forward = true;
        Stepper stepper{map};
        PlayerState const s = stepper.run(bodyAt(suit, 0.0, 0.0, 0.0), 30, in);
        EXPECT_GT(velocityMms(s).x, 1000.0) << suit::name(suit);
    }
}

TEST(SkiStepTest, SkiingAboveTheSpeedGateTheLegsDoNotDrive) {
    GameMap const map = bigFlat();
    double const above_gate = Speed{k_ski_min_speed}.numerical_value_in(m / s) + 1.0;
    ASSERT_LT(above_gate * 1000.0, Speed{k_run_top_speed}.numerical_value_in(mm / s));
    for (suit::SuitType suit : k_suits) {
        PlayerInputState forward = ski(k_yaw_px);
        forward.controls.move_forward = true;
        Stepper a{map};
        PlayerState const skied =
            a.run(skierOnFlat(suit, above_gate, 0.0, Vec3<double>{1.0, 0.0, 0.0}), 20, forward);
        EXPECT_LE(horizontalSpeedMms(skied), above_gate * 1000.0) << suit::name(suit);
    }
}

// --- step rule 14: presentation flags ---

// The rule-14 surface of an end-of-tick state: within k_ski_prepare_range and approached.
bool approachesWithinPrepareRange(PlayerState const& s, GameMap const& map) {
    SkiSurface const surface =
        skiSurfaceWithin(map, map.structures, feetOf(s), suitCapsule(s.spawn.suit_type), skiUp(s),
                         k_ski_prepare_range);
    return surface.found && dot(velocityMms(s), surface.normal) < 0.0;
}

double floorDistanceMm(PlayerState const& s, GameMap const& map) {
    SkiSurface const surface = skiSurfaceWithin(
        map, map.structures, feetOf(s), suitCapsule(s.spawn.suit_type), skiUp(s), 100'000.0 * mm);
    return surface.found ? surface.distance.numerical_value_in(mm) : 1e12;
}

TEST(SkiPreparingTest, AFallOntoAFloorWithSkiHeldPreparesFromTheRangeUntilTouchdown) {
    GameMap const map = bigFlat();
    double const range_mm = Length{k_ski_prepare_range}.numerical_value_in(mm);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        bool prepared = false;
        bool skied = false;
        bool prepared_before_skiing = false;
        stepper.run(
            bodyAt(suit, 0.0, 0.0, 3.0 * range_mm, 0.0, 0.0, -2.0), k_one_second, ski(),
            [&](int t, PlayerState const& s) {
                double const d = floorDistanceMm(s, map);
                if (s.live.body.skiing) {
                    skied = true;
                    EXPECT_FALSE(stepper.sample.ski_preparing) << suit::name(suit) << " tick " << t;
                    return;
                }
                if (d > range_mm) {
                    EXPECT_FALSE(stepper.sample.ski_preparing) << suit::name(suit) << " tick " << t;
                } else {
                    EXPECT_TRUE(stepper.sample.ski_preparing)
                        << suit::name(suit) << " tick " << t << " distance " << d;
                }
                prepared = prepared || stepper.sample.ski_preparing;
                if (!skied && stepper.sample.ski_preparing) prepared_before_skiing = true;
                if (skied) {
                    EXPECT_FALSE(stepper.sample.ski_preparing) << suit::name(suit) << " tick " << t;
                }
            });
        EXPECT_TRUE(prepared_before_skiing) << suit::name(suit);
        EXPECT_TRUE(skied) << suit::name(suit);
    }
}

TEST(SkiPreparingTest, TheFlagIsExactlyRuleFourteenOnEveryTickOfTheFall) {
    GameMap const map = bigFlat();
    double const range_mm = Length{k_ski_prepare_range}.numerical_value_in(mm);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        stepper.run(bodyAt(suit, 0.0, 0.0, 3.0 * range_mm, 0.0, 0.0, -2.0), k_one_second, ski(),
                    [&](int t, PlayerState const& s) {
                        EXPECT_EQ(stepper.sample.ski_preparing,
                                  !s.live.body.skiing && approachesWithinPrepareRange(s, map))
                            << suit::name(suit) << " tick " << t;
                    });
    }
}

TEST(SkiPreparingTest, TheSameFallWithoutSkiNeverPrepares) {
    GameMap const map = bigFlat();
    double const range_mm = Length{k_ski_prepare_range}.numerical_value_in(mm);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        stepper.run(bodyAt(suit, 0.0, 0.0, 3.0 * range_mm, 0.0, 0.0, -2.0), k_one_second,
                    PlayerInputState{}, [&](int t, PlayerState const& s) {
                        EXPECT_FALSE(stepper.sample.ski_preparing)
                            << suit::name(suit) << " tick " << t;
                    });
    }
}

TEST(SkiPreparingTest, RisingWithinRangeWithSkiHeldDoesNotPrepare) {
    GameMap const map = bigFlat();
    // Between the ski range and the prepare range, so the field does not engage.
    double const z = 0.5 * (k_ski_range + k_ski_prepare_range).numerical_value_in(mm);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState const s = stepper.once(bodyAt(suit, 0.0, 0.0, z, 0.0, 0.0, 3.0), ski()).state;
        ASSERT_GT(velocityMms(s).z, 0.0);
        ASSERT_LE(floorDistanceMm(s, map), Length{k_ski_prepare_range}.numerical_value_in(mm));
        EXPECT_FALSE(stepper.sample.ski_preparing) << suit::name(suit);
    }
}

// A flight parallel to a plumb face within the prepare range: dot(velocity, normal) == 0.
TEST(SkiPreparingTest, FlyingAlongAFaceWithinRangeDoesNotPrepare) {
    GameMap const map = flatWithWall();
    double const gap = 0.5 * (k_ski_range + k_ski_prepare_range).numerical_value_in(mm);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState const s = stepper.once(besideWall(suit, gap, 10.0), ski(k_yaw_py)).state;
        ASSERT_FALSE(s.live.body.skiing) << suit::name(suit);
        ASSERT_EQ(velocityMms(s).x, 0.0);
        SkiSurface const face = skiSurfaceWithin(map, map.structures, feetOf(s), suitCapsule(suit),
                                                 skiUp(s), k_ski_prepare_range);
        ASSERT_TRUE(face.found) << suit::name(suit);
        ASSERT_EQ(face.kind, SkiSurfaceKind::k_structure);
        EXPECT_FALSE(stepper.sample.ski_preparing) << suit::name(suit);
    }
}

TEST(SkiPreparingTest, FlyingTowardAFaceWithinRangePrepares) {
    GameMap const map = flatWithWall();
    double const gap = 0.5 * (k_ski_range + k_ski_prepare_range).numerical_value_in(mm);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState start = besideWall(suit, gap);
        start.live.body.velocity.x = 2000 * mm / s;
        PlayerState const s = stepper.once(start, ski(k_yaw_py)).state;
        ASSERT_FALSE(s.live.body.skiing) << suit::name(suit);
        EXPECT_TRUE(stepper.sample.ski_preparing) << suit::name(suit);
    }
}

TEST(SkiLockAssistingTest, TrueOnHeldTicksOfALockWithEnergy) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState start = besideWall(suit, layerMm());
        start.live.vitals.energy = suit::describe(suit).energy / 2;
        Stepper stepper{map};
        int assisted = 0;
        stepper.run(start, k_one_second, skiAttach(k_yaw_py), [&](int t, PlayerState const& s) {
            ASSERT_TRUE(s.live.body.ski_locked) << suit::name(suit) << " tick " << t;
            ASSERT_GT(s.live.vitals.energy, 0);
            if (t >= 1) {  // tick 0 forms the lock, so it was not locked at its start
                EXPECT_TRUE(stepper.sample.ski_lock_assisting) << suit::name(suit) << " tick " << t;
            }
            assisted += stepper.sample.ski_lock_assisting ? 1 : 0;
        });
        EXPECT_GT(assisted, 0) << suit::name(suit);
    }
}

TEST(SkiLockAssistingTest, FalseWhileJetsAreHeldInTheLock) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState s = stepper.run(besideWall(suit, layerMm()), 20, skiAttach(k_yaw_py));
        ASSERT_TRUE(s.live.body.ski_locked) << suit::name(suit);
        PlayerInputState jets = skiAttach(k_yaw_py);
        jets.controls.jet_held = true;
        stepper.run(s, 20, jets, [&](int t, PlayerState const& now) {
            if (now.live.body.jetting) {
                EXPECT_FALSE(stepper.sample.ski_lock_assisting)
                    << suit::name(suit) << " tick " << t;
            }
        });
    }
}

TEST(SkiLockAssistingTest, FalseWithAnEmptyPool) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState s = stepper.run(besideWall(suit, layerMm()), 20, skiAttach(k_yaw_py));
        ASSERT_TRUE(s.live.body.ski_locked) << suit::name(suit);
        s.live.vitals.energy = 0;
        stepper.run(s, k_one_second / 2, skiAttach(k_yaw_py), [&](int t, PlayerState const& now) {
            ASSERT_EQ(now.live.vitals.energy, 0);
            EXPECT_FALSE(stepper.sample.ski_lock_assisting) << suit::name(suit) << " tick " << t;
        });
    }
}

TEST(SkiLockAssistingTest, FalseWheneverNotLocked) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        auto const check = [&](Stepper const& stepper) {
            return [&](int t, PlayerState const& s) {
                if (!s.live.body.ski_locked) {
                    EXPECT_FALSE(stepper.sample.ski_lock_assisting)
                        << suit::name(suit) << " tick " << t;
                }
            };
        };
        Stepper a{map};
        a.run(besideWall(suit, layerMm()), 50, ski(k_yaw_py), check(a));
        Stepper b{map};
        b.run(bodyAt(suit, 0.0, 0.0, 2000.0), 100, skiAttach(k_yaw_py), check(b));
    }
}

// The flag follows the tick-start lock: the assist runs on the tick a jump clears ski_locked.
TEST(SkiLockAssistingTest, TrueOnTheJumpTickThatEndsALockWithEnergy) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState const locked =
            stepper.run(besideWall(suit, layerMm()), 20, skiAttach(k_yaw_py));
        ASSERT_TRUE(locked.live.body.ski_locked) << suit::name(suit);
        ASSERT_TRUE(stepper.sample.ski_lock_assisting) << suit::name(suit);
        PlayerInputState jump = skiAttach(k_yaw_py);
        jump.intents.jump_pressed = true;
        PlayerState const jumped = stepper.once(locked, jump).state;
        ASSERT_FALSE(jumped.live.body.ski_locked) << suit::name(suit);
        ASSERT_GT(jumped.live.vitals.energy, 0);
        EXPECT_TRUE(stepper.sample.ski_lock_assisting) << suit::name(suit);
    }
}

TEST(SkiPresentationFlagsTest, AHeldBodyClearsBoth) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState start = besideWall(suit, layerMm());
        start.live.body.ski_locked = true;
        start.live.body.ski_normal = Vec3<double>{-1.0, 0.0, 0.0};
        start.live.vitals.spawn_hold_remaining_ns = 10 * k_physics_tick_ns * ns;
        Stepper stepper{map};
        PlayerState const s = stepper.once(start, skiAttach(k_yaw_py)).state;
        EXPECT_FALSE(stepper.sample.ski_preparing) << suit::name(suit);
        EXPECT_FALSE(stepper.sample.ski_lock_assisting) << suit::name(suit);
    }
}

// --- step rules 4 and 11b: the lock's minimum height ---

Length radiusOf(suit::SuitType suit) { return suitCapsule(suit).radiusMm(); }
double minHeightMm(suit::SuitType suit) {
    return skiLockMinHeight(radiusOf(suit)).numerical_value_in(mm);
}
// The clearance of a state's board on its own ski normal (the lock face while locked).
double clearanceMm(PlayerState const& s, GameMap const& map) {
    return skiLockBoardClearance(map, feetOf(s), s.live.body.ski_normal,
                                 radiusOf(s.spawn.suit_type))
        .numerical_value_in(mm);
}
double clearanceOnMm(PlayerState const& s, GameMap const& map, Vec3<double> const& normal) {
    return skiLockBoardClearance(map, feetOf(s), normal, radiusOf(s.spawn.suit_type))
        .numerical_value_in(mm);
}
Vec3<double> const k_wall_normal{-1.0, 0.0, 0.0};
// One position quantum and the stored normal's rounding, never a tuning value.
constexpr double k_line_tol_mm = 1.0;

// The wall's ski layer away from the face, `z_mm` above the floor.
PlayerState besideWallAt(suit::SuitType suit, double z_mm) {
    return bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - layerMm(), 0.0, z_mm);
}

TEST(SkiLockLineTest, ANewLockNeedsTheLeanedBoardsClearance) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState const low = besideWallAt(suit, 0.8 * minHeightMm(suit));
        PlayerState const high = besideWallAt(suit, minHeightMm(suit) + 100.0);
        ASSERT_LT(clearanceOnMm(low, map, k_wall_normal), 0.0);
        ASSERT_GT(clearanceOnMm(high, map, k_wall_normal), 0.0);
        Stepper a{map};
        EXPECT_FALSE(a.once(low, skiAttach(k_yaw_py)).state.live.body.ski_locked)
            << suit::name(suit);
        Stepper b{map};
        EXPECT_TRUE(b.once(high, skiAttach(k_yaw_py)).state.live.body.ski_locked)
            << suit::name(suit);
    }
}

TEST(SkiLockLineTest, AHeldLockBelowTheLineIsKeptAndRaisedOntoIt) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState locked =
            stepper.run(besideWallAt(suit, minHeightMm(suit) + 300.0), 5, skiAttach(k_yaw_py));
        ASSERT_TRUE(locked.live.body.ski_locked) << suit::name(suit);
        // Moved below the line with a downward velocity, as a previous tick could not have left it.
        locked.live.body.position.z = exactLengthFromMm(std::llround(0.8 * minHeightMm(suit)));
        locked.live.body.prev_position = locked.live.body.position;
        locked.live.body.velocity.z = -800 * mm / s;
        ASSERT_LT(clearanceMm(locked, map), 0.0);
        PlayerState const next = stepper.once(locked, skiAttach(k_yaw_py)).state;
        EXPECT_TRUE(next.live.body.ski_locked) << suit::name(suit);
        EXPECT_NEAR(clearanceOnMm(next, map, k_wall_normal), 0.0, k_line_tol_mm)
            << suit::name(suit);
        EXPECT_GE(velocityMms(next).z, 0.0) << suit::name(suit);
    }
}

// Every locked end-of-tick state is on or above the line; the run must reach the line.
void expectLockNeverBelowTheLine(GameMap const& map, PlayerState start, PlayerInputState in,
                                 int ticks, char const* where) {
    Stepper stepper{map};
    int locked = 0;
    int on_line = 0;
    stepper.run(start, ticks, in, [&](int t, PlayerState const& s) {
        if (!s.live.body.ski_locked) return;
        ++locked;
        double const c = clearanceMm(s, map);
        EXPECT_GE(c, -k_line_tol_mm)
            << where << " " << suit::name(s.spawn.suit_type) << " tick " << t;
        if (c < k_line_tol_mm) {
            ++on_line;
            EXPECT_GE(velocityMms(s).z, 0.0)
                << where << " " << suit::name(s.spawn.suit_type) << " tick " << t;
        }
    });
    EXPECT_GT(locked, ticks / 2) << where << " " << suit::name(start.spawn.suit_type);
    EXPECT_GT(on_line, 0) << where << " " << suit::name(start.spawn.suit_type)
                          << ": the run never reached the lock line";
}

TEST(SkiLockLineTest, AnUnfundedLockSlidingDownAWallStopsAtTheLine) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState start = besideWallAt(suit, minHeightMm(suit) + 400.0);
        start.live.vitals.energy = 0;
        expectLockNeverBelowTheLine(map, start, skiAttach(k_yaw_py), 2 * k_one_second,
                                    "flat floor");
    }
}

// The floor rises along the wall (+y) under a skier riding the lock along it: the line moves up.
GameMap risingAlongWall(double deg) {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    double const slope = std::tan(deg * k_deg);
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, 0.0, slope, [slope](double, double y) { return slope * y; }));
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_wall_face_x_mm + 1000.0;
    wall.center_z_mm = 0.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 40'000.0;
    wall.half_z_mm = 20'000.0;
    map.structures.push_back(wall);
    buildRegionIndex(&map);
    return map;
}

TEST(SkiLockLineTest, OnGroundRisingUnderTheLockTheLineRisesWithIt) {
    constexpr double k_deg_rise = 10.0;
    GameMap const map = risingAlongWall(k_deg_rise);
    for (suit::SuitType suit : k_suits) {
        double const y0 = -8000.0;
        double const ground0 = std::tan(k_deg_rise * k_deg) * y0;
        PlayerState start = bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - layerMm(), y0,
                                   ground0 + minHeightMm(suit) + 50.0, 0.0, 8.0, 0.0);
        start.live.vitals.energy = 0;
        Stepper stepper{map};
        PlayerState const end = stepper.run(start, k_one_second, skiAttach(k_yaw_py));
        expectLockNeverBelowTheLine(map, start, skiAttach(k_yaw_py), k_one_second, "rising");
        if (end.live.body.ski_locked) {
            EXPECT_GT(zMm(end), zMm(start)) << suit::name(suit);
        }
    }
}

// A half pipe's corner: a plumb box wall whose foot the terrain curves up into, z = u^2 / (2 *
// 2000 mm) over the last k_pipe_run_mm before the face (u the distance into the curve), flat
// before it. The lock clearance is measured under the board's outer (low) edge, which over the
// curve still lies on it: the line follows curved ground, not the flat floor.
constexpr double k_pipe_face_x_mm = 5000.0;
constexpr double k_pipe_run_mm = 1500.0;
double pipeHeightMm(double x) {
    double const u = x - (k_pipe_face_x_mm - k_pipe_run_mm);
    return u > 0.0 ? u * u / (2.0 * 2000.0) : 0.0;
}

GameMap halfPipeCorner() {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 250.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [](double x, double) { return pipeHeightMm(x); }));
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_pipe_face_x_mm + 1000.0;
    wall.center_z_mm = 5000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 9000.0;
    wall.half_z_mm = 5000.0;
    map.structures.push_back(wall);
    buildRegionIndex(&map);
    return map;
}

TEST(SkiLockLineTest, AWallCurvingIntoTheFloorLocksAndHoldsTheLineOverTheCurve) {
    GameMap const map = halfPipeCorner();
    for (suit::SuitType suit : k_suits) {
        double const x = k_pipe_face_x_mm - radiusMm(suit) - layerMm();
        double const outer_ground = pipeHeightMm(
            x - Length{radiusOf(suit) * std::cos(k_ski_lock_board_lean)}.numerical_value_in(mm));
        ASSERT_GT(outer_ground, 1.0) << suit::name(suit);  // on the curve, off the flat floor
        PlayerState start = bodyAt(suit, x, 0.0, pipeHeightMm(x) + minHeightMm(suit) + 600.0);
        start.live.vitals.energy = 0;
        Stepper stepper{map};
        EXPECT_TRUE(stepper.once(start, skiAttach(k_yaw_py)).state.live.body.ski_locked)
            << suit::name(suit);
        expectLockNeverBelowTheLine(map, start, skiAttach(k_yaw_py), 2 * k_one_second, "half pipe");
    }
}

// The mirror of the half pipe's corner: the terrain curves down away from the floor into the
// foot of the plumb wall, z = -u^2 / (2 * 2000 mm) over the last k_pipe_run_mm before the face.
// Here the ground under the board's outer (low) edge is higher than under the feet, so the line
// must follow the ground under that edge, not the ground under the feet.
double dipHeightMm(double x) { return -pipeHeightMm(x); }

GameMap wallCurvingAwayFromTheFloor() {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 250.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [](double x, double) { return dipHeightMm(x); }));
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_pipe_face_x_mm + 1000.0;
    wall.center_z_mm = 5000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 9000.0;
    wall.half_z_mm = 6000.0;
    map.structures.push_back(wall);
    buildRegionIndex(&map);
    return map;
}

TEST(SkiLockLineTest, AWallCurvingAwayFromTheFloorLocksAndHoldsTheLineOverTheOuterEdge) {
    GameMap const map = wallCurvingAwayFromTheFloor();
    for (suit::SuitType suit : k_suits) {
        double const x = k_pipe_face_x_mm - radiusMm(suit) - layerMm();
        double const outer_ground = dipHeightMm(
            x - Length{radiusOf(suit) * std::cos(k_ski_lock_board_lean)}.numerical_value_in(mm));
        ASSERT_GT(outer_ground, dipHeightMm(x) + 1.0) << suit::name(suit);
        PlayerState start = bodyAt(suit, x, 0.0, outer_ground + minHeightMm(suit) + 600.0);
        start.live.vitals.energy = 0;
        Stepper stepper{map};
        EXPECT_TRUE(stepper.once(start, skiAttach(k_yaw_py)).state.live.body.ski_locked)
            << suit::name(suit);
        expectLockNeverBelowTheLine(map, start, skiAttach(k_yaw_py), 2 * k_one_second,
                                    "curving away");
    }
}

// A steep TERRAIN face (a 70-degree plane rising along +x, normals baked) is exempt from the
// lock's minimum height: every suit at the ski layer with ski and attach held locks on the first
// tick, holds the lock for a second, and rule 11b never lifts it off the face.
GameMap steepTerrainFace(double deg) {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    double const slope = std::tan(deg * k_deg);
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, slope, 0.0, [slope](double x, double) { return slope * x; }));
    buildRegionIndex(&map);
    return map;
}

// The feet height at (x, 0) whose ski surface is the terrain face at the ski layer: the lowest
// whole mm, searched downward from well above, at which skiSurface reports terrain within it.
double feetAtTheLayerMm(GameMap const& map, suit::SuitType suit, double x) {
    double const top =
        sampleGround(map, x * mm, 0.0 * mm).height_mm.numerical_value_in(mm) + 5000.0;
    double z = top;
    for (double candidate = top; candidate > top - 10000.0; candidate -= 1.0) {
        SkiSurface const surface = surfaceOf(bodyAt(suit, x, 0.0, candidate), map);
        if (!surface.found || surface.kind != SkiSurfaceKind::k_terrain) continue;
        if (Length{surface.distance}.numerical_value_in(mm) <= layerMm()) {
            z = candidate;
            break;
        }
    }
    return z;
}

// Every suit at the ski layer of terrain lock face `map` at (x, 0), ski and attach held, locks on
// the first tick and holds the lock for a second within the layer's ramp band (a terrain
// face is exempt from rule 4's clearance and from 11b, so nothing lifts it off the face).
void expectTerrainFaceLocksAndHolds(GameMap const& map, double x, char const* where) {
    double const band_low = layerMm() - Length{k_ski_layer_ramp}.numerical_value_in(mm);
    double const band_high = layerMm() + Length{k_ski_layer_ramp}.numerical_value_in(mm);
    for (suit::SuitType suit : k_suits) {
        PlayerState const start = bodyAt(suit, x, 0.0, feetAtTheLayerMm(map, suit, x));
        SkiSurface const at_start = surfaceOf(start, map);
        ASSERT_TRUE(at_start.found) << where << " " << suit::name(suit);
        ASSERT_EQ(at_start.kind, SkiSurfaceKind::k_terrain) << where << " " << suit::name(suit);
        ASSERT_TRUE(isSkiLockFace(at_start.normal, skiUp(start)))
            << where << " " << suit::name(suit);
        Stepper stepper{map};
        PlayerState const first = stepper.once(start, skiAttach(k_yaw_py)).state;
        EXPECT_TRUE(first.live.body.ski_locked) << where << " " << suit::name(suit);
        stepper.run(first, k_one_second, skiAttach(k_yaw_py), [&](int t, PlayerState const& s) {
            ASSERT_TRUE(s.live.body.ski_locked)
                << where << " " << suit::name(suit) << " tick " << t;
            SkiSurface const surface = surfaceOf(s, map);
            ASSERT_TRUE(surface.found) << where << " " << suit::name(suit) << " tick " << t;
            double const d = Length{surface.distance}.numerical_value_in(mm);
            EXPECT_GE(d, band_low - 1.0) << where << " " << suit::name(suit) << " tick " << t;
            EXPECT_LE(d, band_high + 1.0) << where << " " << suit::name(suit) << " tick " << t;
        });
    }
}

TEST(SkiLockLineTest, ASteepTerrainFaceLocksEverySuitAtTheLayerAndHoldsIt) {
    expectTerrainFaceLocksAndHolds(steepTerrainFace(70.0), 0.0, "70-degree plane");
}

// A terrain half pipe: z = x^2 / 4000 mm, its analytic normals baked per sample, no structure.
// High up either side the face is a lock face; the terrain exemption lets the lock form and hold.
GameMap terrainHalfPipe() {
    constexpr std::uint32_t k_n = 161;
    constexpr double k_cell = 250.0;
    auto height = [](double x, double) { return x * x / 4000.0; };
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    MapLayer layer = map_fixtures_detail::buildLayer(k_n, k_n, k_cell, height);
    double const half = static_cast<double>(k_n - 1) * k_cell / 2.0;
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            double const nx = -(static_cast<double>(ix) * k_cell - half) / 2000.0;
            double const len = std::sqrt(nx * nx + 1.0);
            std::size_t const i = static_cast<std::size_t>(iy) * k_n + ix;
            layer.normals_xyz_m[i * 3 + 0] = static_cast<float>(nx / len);
            layer.normals_xyz_m[i * 3 + 1] = 0.0f;
            layer.normals_xyz_m[i * 3 + 2] = static_cast<float>(1.0 / len);
        }
    }
    map.layers.push_back(std::move(layer));
    buildRegionIndex(&map);
    return map;
}

TEST(SkiLockLineTest, ATerrainHalfPipeLocksEverySuitFromTheLayerAndHoldsIt) {
    GameMap const map = terrainHalfPipe();
    expectTerrainFaceLocksAndHolds(map, 5000.0, "half pipe +x");
    expectTerrainFaceLocksAndHolds(map, -5000.0, "half pipe -x");
}

// --- steering a lock with the side keys (view +y: right is +x, into the wall) ---

constexpr int k_ride_vy_mms = 12'000;
double speedMms(PlayerState const& p) { return magnitude(velocityMms(p)); }

PlayerInputState steered(PlayerInputState in, bool toward) {
    (toward ? in.controls.move_right : in.controls.move_left) = true;
    return in;
}
// Beside the tall wall at `z_mm`, riding along +y from y = -20 m.
PlayerState ridingWall(suit::SuitType suit, double z_mm) {
    return bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - layerMm(), -20'000.0, z_mm, 0.0,
                  k_ride_vy_mms / 1000.0, 0.0);
}
double gravityStepMms() {
    return (Acceleration{k_gravity} * k_physics_tick).numerical_value_in(mm / s);
}

// Rides `start` for `ticks` with each side key and with none: the key toward the face ends higher
// and slower than the twin, the key away ends lower, and both stay locked.
void expectSteersAgainstATwin(GameMap const& map, PlayerState const& start, int ticks,
                              char const* where) {
    PlayerInputState const plain = skiAttach(k_yaw_py);
    std::string const name =
        std::string(where) + " " + std::string(suit::name(start.spawn.suit_type));
    Stepper level_stepper{map};
    PlayerState const level = level_stepper.run(start, ticks, plain);
    ASSERT_TRUE(level.live.body.ski_locked) << name;
    for (bool toward : {true, false}) {
        Stepper stepper{map};
        PlayerState const end =
            stepper.run(start, ticks, steered(plain, toward), [&](int t, PlayerState const& now) {
                ASSERT_TRUE(now.live.body.ski_locked)
                    << name << " toward " << toward << " tick " << t;
            });
        if (toward) {
            EXPECT_GT(zMm(end), zMm(level)) << name;
            EXPECT_LT(speedMms(end), speedMms(level)) << name;
        } else {
            EXPECT_LT(zMm(end), zMm(level)) << name;
        }
    }
}

TEST(SkiLockSteerStepTest, TheSideKeysClimbAndDescendAStructureWall) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        expectSteersAgainstATwin(map, ridingWall(suit, 10'000.0), k_one_second, "wall");
    }
}

TEST(SkiLockSteerStepTest, TheSideKeysClimbAndDescendATerrainFace) {
    GameMap const map = steepTerrainFace(70.0);
    for (suit::SuitType suit : k_suits) {
        PlayerState start = bodyAt(suit, 0.0, 0.0, feetAtTheLayerMm(map, suit, 0.0));
        start.live.body.velocity.y = k_ride_vy_mms * mm / s;
        expectSteersAgainstATwin(map, start, k_one_second / 2, "terrain face");
    }
}

TEST(SkiLockSteerStepTest, TheSideKeysClimbAndDescendATerrainHalfPipe) {
    GameMap const map = terrainHalfPipe();
    for (suit::SuitType suit : k_suits) {
        constexpr double k_x = 8000.0;
        PlayerState start = bodyAt(suit, k_x, 0.0, feetAtTheLayerMm(map, suit, k_x));
        start.live.body.velocity.y = k_ride_vy_mms * mm / s;
        expectSteersAgainstATwin(map, start, k_one_second / 4, "terrain pipe");
    }
}

TEST(SkiLockSteerStepTest, TheAwayKeyLeavesATerrainPipeLockForSkiingWithinTheExitBound) {
    GameMap const map = terrainHalfPipe();
    for (suit::SuitType suit : k_suits) {
        constexpr double k_x = 4500.0;
        PlayerState body = bodyAt(suit, k_x, -8000.0, feetAtTheLayerMm(map, suit, k_x));
        body.live.body.velocity.y = k_ride_vy_mms * mm / s;
        Stepper stepper{map};
        body = stepper.once(body, skiAttach(k_yaw_py)).state;
        ASSERT_TRUE(body.live.body.ski_locked) << suit::name(suit);
        PlayerInputState const away = steered(skiAttach(k_yaw_py), false);
        bool exited = false;
        for (int t = 0; t < 2 * k_one_second && !exited; ++t) {
            PlayerState const next = stepper.once(body, away).state;
            if (!next.live.body.ski_locked) {
                exited = true;
                EXPECT_TRUE(next.live.body.skiing) << suit::name(suit);
                // At the 60 degree contour: the face just left is no lock face, the last one was.
                EXPECT_GE(next.live.body.ski_normal.z, k_ski_lock_max_up_cos - k_quantum_angle)
                    << suit::name(suit);
                EXPECT_LT(body.live.body.ski_normal.z, k_ski_lock_max_up_cos + k_quantum_angle)
                    << suit::name(suit);
                Speed const speed = speedMms(body) * mm / s;
                double const cap_step =
                    Speed{skiEdgeCap(speed) * k_physics_tick}.numerical_value_in(mm / s);
                EXPECT_LE(speedMms(body) - speedMms(next), cap_step + gravityStepMms() + 2.0)
                    << suit::name(suit);
            }
            body = next;
        }
        EXPECT_TRUE(exited) << suit::name(suit);
    }
}

TEST(SkiLockSteerStepTest, BothSideKeysHeldRideLikeNoKey) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerInputState both = skiAttach(k_yaw_py);
        both.controls.move_left = both.controls.move_right = true;
        Stepper a{map};
        Stepper b{map};
        PlayerState const none =
            a.run(ridingWall(suit, 10'000.0), k_one_second, skiAttach(k_yaw_py));
        PlayerState const held = b.run(ridingWall(suit, 10'000.0), k_one_second, both);
        EXPECT_QUANTITY_EQ(none.live.body.position.z, held.live.body.position.z)
            << suit::name(suit);
        EXPECT_QUANTITY_EQ(none.live.body.velocity.y, held.live.body.velocity.y)
            << suit::name(suit);
    }
}

TEST(SkiLockSteerStepTest, LookingAtTheWallTheSideKeysDoNotTiltTheLine) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerInputState in = skiAttach(k_yaw_px);
        in.controls.move_left = true;
        PlayerState start = ridingWall(suit, 10'000.0);
        start.live.body.ski_locked = true;
        Stepper stepper{map};
        stepper.run(start, k_one_second / 2, in, [&](int t, PlayerState const& now) {
            ASSERT_TRUE(now.live.body.ski_locked) << suit::name(suit) << " tick " << t;
            EXPECT_NEAR(now.live.body.ski_heading.z, 0.0, k_quantum_angle)
                << suit::name(suit) << " tick " << t;
        });
    }
}

TEST(SkiLockSteerStepTest, ASettledDescentGainsSpeedOnAPlumbWall) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        std::optional<double> settled_speed;
        // stepSkiHeading closes in on its command, so "settled" is most of the way there.
        double const settled_tilt = 0.9 * std::sin(k_ski_lock_steer_angle);
        PlayerState const end =
            stepper.run(ridingWall(suit, 18'000.0), 3 * k_one_second / 2,
                        steered(skiAttach(k_yaw_py), false), [&](int, PlayerState const& now) {
                            if (!settled_speed && now.live.body.ski_heading.z <= -settled_tilt) {
                                settled_speed = speedMms(now);
                            }
                        });
        ASSERT_TRUE(settled_speed.has_value()) << suit::name(suit);
        ASSERT_TRUE(end.live.body.ski_locked) << suit::name(suit);
        EXPECT_GT(speedMms(end), *settled_speed) << suit::name(suit);
    }
}

TEST(SkiLockSteerStepTest, TheTowardKeyStillClimbsWhenTravellingBackwardWithSHeld) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerInputState back = skiAttach(k_yaw_py);
        back.controls.move_back = true;
        Stepper a{map};
        Stepper b{map};
        PlayerState const twin = a.run(ridingWall(suit, 10'000.0), k_one_second / 2, back);
        PlayerState const end =
            b.run(ridingWall(suit, 10'000.0), k_one_second / 2, steered(back, true));
        ASSERT_TRUE(end.live.body.ski_locked) << suit::name(suit);
        EXPECT_GT(zMm(end), zMm(twin)) << suit::name(suit);
    }
}

// One tick from a lock whose heading already sits on the full line of `steer`, with speed across
// that line up the face: how much of that speed the tick took beyond gravity's share.
double upwardLateralTaken(GameMap const& map, suit::SuitType suit, double steer) {
    constexpr double k_along_mms = 8000.0;
    constexpr double k_lateral_mms = 1500.0;
    Stepper stepper{map};
    PlayerState locked = stepper.run(besideWall(suit, layerMm(), 8.0), 5, skiAttach(k_yaw_py));
    EXPECT_TRUE(locked.live.body.ski_locked);
    Vec3<double> const level{0.0, 1.0, 0.0};
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const h = skiLockSteeredLine(level, k_wall_normal, up, steer, velocityOf(locked));
    double const along_up = dot(up, h);
    Vec3<double> const across =
        normalized(Vec3<double>{-along_up * h.x, -along_up * h.y, 1.0 - along_up * h.z});
    locked.live.body.ski_heading = h;
    locked.live.body.velocity.y =
        std::llround(k_along_mms * h.y + k_lateral_mms * across.y) * mm / s;
    locked.live.body.velocity.z =
        std::llround(k_along_mms * h.z + k_lateral_mms * across.z) * mm / s;
    double const before = dot(velocityMms(locked), across);
    PlayerInputState in = skiAttach(k_yaw_py);
    if (steer != 0.0) in = steered(in, steer > 0.0);
    PlayerState const next = stepper.once(locked, in).state;
    EXPECT_TRUE(next.live.body.ski_locked);
    return before - gravityStepMms() * across.z - dot(velocityMms(next), across);
}

TEST(SkiLockSteerStepTest, OnlyADescendingLockTakesUpwardSpeedAcrossItsLine) {
    GameMap const map = flatWithWall();
    constexpr double k_drag_and_rounding_mms = 5.0;
    for (suit::SuitType suit : k_suits) {
        EXPECT_LE(upwardLateralTaken(map, suit, 0.0), k_drag_and_rounding_mms) << suit::name(suit);
        EXPECT_LE(upwardLateralTaken(map, suit, 1.0), k_drag_and_rounding_mms) << suit::name(suit);
        EXPECT_GT(upwardLateralTaken(map, suit, -1.0), k_drag_and_rounding_mms) << suit::name(suit);
    }
}

TEST(SkiLockSteerStepTest, AtRestTheTowardKeyNeverRaisesTheRider) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState const start = besideWall(suit, layerMm());
        ASSERT_EQ(start.live.vitals.energy, suit::describe(suit).energy);
        double const z0 = zMm(start);
        Stepper stepper{map};
        stepper.run(start, 2 * k_one_second, steered(skiAttach(k_yaw_py), true),
                    [&](int t, PlayerState const& now) {
                        EXPECT_LE(zMm(now), z0) << suit::name(suit) << " tick " << t;
                    });
    }
}

TEST(SkiLockSteerStepTest, AtRestSteeringDrainsNoFasterThanALevelLock) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState start = besideWall(suit, layerMm());
        start.live.vitals.energy = suit::describe(suit).energy / 2;
        Stepper level{map};
        auto const level_end =
            level.run(start, k_one_second, skiAttach(k_yaw_py)).live.vitals.energy;
        for (bool toward : {true, false}) {
            Stepper stepper{map};
            auto const end = stepper.run(start, k_one_second, steered(skiAttach(k_yaw_py), toward))
                                 .live.vitals.energy;
            EXPECT_GE(end, level_end) << suit::name(suit) << " toward " << toward;
        }
    }
}

TEST(SkiLockSteerStepTest, AnEmptyPoolSlidesWhileSteeredAndGainsNoEnergy) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState body = stepper.run(besideWall(suit, layerMm()), 20, skiAttach(k_yaw_py));
        ASSERT_TRUE(body.live.body.ski_locked) << suit::name(suit);
        body.live.vitals.energy = 0;
        double const z0 = zMm(body);
        body = stepper.run(body, k_one_second / 2, steered(skiAttach(k_yaw_py), true),
                           [&](int t, PlayerState const& now) {
                               ASSERT_EQ(now.live.vitals.energy, 0)
                                   << suit::name(suit) << " tick " << t;
                           });
        EXPECT_LT(zMm(body), z0) << suit::name(suit);
    }
}

// Locked at rest, then `flip` against a twin that keeps its line: the heading's level part reverses
// on the first tick and the height loss stays within a layer of the twin's.
void expectFlipInOneTick(GameMap const& map, suit::SuitType suit, PlayerInputState const& flip) {
    Stepper stepper{map};
    PlayerState const locked = stepper.run(besideWall(suit, layerMm()), 20, skiAttach(k_yaw_py));
    ASSERT_TRUE(locked.live.body.ski_locked) << suit::name(suit);
    Vec3<double> const before = horizontal(locked.live.body.ski_heading);
    Stepper flipper{map};
    Stepper keeper{map};
    flipper.tick = keeper.tick = stepper.tick;
    PlayerState const first = flipper.once(locked, flip).state;
    EXPECT_TRUE(first.live.body.ski_locked) << suit::name(suit);
    EXPECT_LT(dot(horizontal(first.live.body.ski_heading), before), 0.0) << suit::name(suit);
    PlayerState const flipped = flipper.run(first, k_one_second, flip);
    PlayerState const kept = keeper.run(locked, k_one_second + 1, skiAttach(k_yaw_py));
    EXPECT_LE(zMm(locked) - zMm(flipped), zMm(locked) - zMm(kept) + layerMm()) << suit::name(suit);
}

TEST(SkiLockSteerStepTest, PressingSReversesTheLineInOneTickWithoutSinking) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerInputState back = skiAttach(k_yaw_py);
        back.controls.move_back = true;
        expectFlipInOneTick(map, suit, back);
    }
}

TEST(SkiLockSteerStepTest, SwingingTheViewAcrossTheGateReversesTheLineInOneTickWithoutSinking) {
    GameMap const map = flatWithWall();
    constexpr std::uint16_t k_yaw_ny = 49152;  // view along -y
    for (suit::SuitType suit : k_suits) {
        expectFlipInOneTick(map, suit, skiAttach(k_yaw_ny));
    }
}

// flatWithWall with the wall raised to 80 m, for a long stop high on it.
GameMap flatWithTallWall() {
    GameMap map = bigFlat();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_wall_face_x_mm + 1000.0;
    wall.center_z_mm = 40'000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 40'000.0;
    wall.half_z_mm = 40'000.0;
    map.structures.push_back(wall);
    return map;
}

TEST(SkiLockSteerStepTest, AStoppedRiderHoldingTheTowardKeyNeverSwingsUp) {
    GameMap const map = flatWithTallWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState const start =
            bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - layerMm(), 0.0, 60'000.0);
        Stepper stepper{map};
        PlayerInputState const in = steered(skiAttach(k_yaw_py), true);
        PlayerState const at_one = stepper.run(start, k_one_second, in);
        ASSERT_TRUE(at_one.live.body.ski_locked) << suit::name(suit);
        PlayerState const end =
            stepper.run(at_one, 14 * k_one_second, in, [&](int t, PlayerState const& now) {
                EXPECT_LE(velocityMms(now).z, 0.0)
                    << suit::name(suit) << " tick " << k_one_second + t;
            });
        EXPECT_LE(zMm(end), zMm(at_one)) << suit::name(suit);
    }
}

TEST(SkiLockSteerStepTest, ASlowBackwardRiderWithTheTowardKeyRisesAlongItsTravel) {
    GameMap const map = flatWithWall();
    double const slow_mms = Speed{k_ski_min_speed}.numerical_value_in(mm / s) / 2.0;
    for (suit::SuitType suit : k_suits) {
        // View along +y (the level line), travelling slowly along -y.
        PlayerState const start = bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - layerMm(), 0.0,
                                         10'000.0, 0.0, -slow_mms / 1000.0, 0.0);
        Stepper a{map};
        Stepper b{map};
        PlayerState const twin = a.run(start, k_one_second / 2, skiAttach(k_yaw_py));
        bool rose_backward = false;
        PlayerState const end =
            b.run(start, k_one_second / 2, steered(skiAttach(k_yaw_py), true),
                  [&](int, PlayerState const& now) {
                      if (now.live.body.ski_locked && now.live.body.ski_heading.y > 0.0 &&
                          now.live.body.ski_heading.z < -k_quantum_angle) {
                          rose_backward = true;
                      }
                  });
        ASSERT_TRUE(twin.live.body.ski_locked) << suit::name(suit);
        ASSERT_TRUE(end.live.body.ski_locked) << suit::name(suit);
        ASSERT_LT(velocityMms(end).y, 0.0) << suit::name(suit);
        EXPECT_TRUE(rose_backward) << suit::name(suit);
        EXPECT_GT(zMm(end), zMm(twin)) << suit::name(suit);
    }
}

// Whether `a` and `b` sit on the same side of the level line along +y.
bool sameLineSign(Vec3<double> const& a, Vec3<double> const& b) { return a.y * b.y > 0.0; }

TEST(SkiLockSteerStepTest, AHeldSideKeyTurnsTheLockedHeadingAtMostTheLockTiltRatePerTick) {
    GameMap const map = flatWithWall();
    double const tilt_step =
        (k_ski_lock_tilt_max_rate * k_physics_tick).numerical_value_in(mp_units::one);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState body = stepper.run(ridingWall(suit, 10'000.0), 10, skiAttach(k_yaw_py));
        ASSERT_TRUE(body.live.body.ski_locked) << suit::name(suit);
        int checked = 0;
        for (bool toward : {true, false, true}) {
            for (int t = 0; t < k_one_second / 2; ++t) {
                PlayerState const next =
                    stepper.once(body, steered(skiAttach(k_yaw_py), toward)).state;
                if (body.live.body.ski_locked && body.live.body.skiing &&
                    next.live.body.ski_locked &&
                    sameLineSign(body.live.body.ski_heading, next.live.body.ski_heading)) {
                    EXPECT_LE(angleBetween(next.live.body.ski_heading, body.live.body.ski_heading),
                              tilt_step + k_quantum_angle)
                        << suit::name(suit) << " toward " << toward << " tick " << t;
                    ++checked;
                }
                body = next;
            }
        }
        EXPECT_GT(checked, k_one_second) << suit::name(suit);
    }
}

TEST(SkiLockSteerStepTest, ReleasingTheSideKeyEasesFasterThanTheLockTiltRate) {
    GameMap const map = flatWithWall();
    double const tilt_step =
        (k_ski_lock_tilt_max_rate * k_physics_tick).numerical_value_in(mp_units::one);
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState body =
            stepper.run(ridingWall(suit, 5000.0), k_one_second, steered(skiAttach(k_yaw_py), true));
        ASSERT_TRUE(body.live.body.ski_locked) << suit::name(suit);
        double largest = 0.0;
        for (int t = 0; t < 10; ++t) {
            PlayerState const next = stepper.once(body, skiAttach(k_yaw_py)).state;
            ASSERT_TRUE(next.live.body.ski_locked) << suit::name(suit);
            largest = std::max(
                largest, angleBetween(next.live.body.ski_heading, body.live.body.ski_heading));
            body = next;
        }
        EXPECT_GT(largest, tilt_step + k_quantum_angle) << suit::name(suit);
    }
}

TEST(SkiLockSteerStepTest, TheFirstLockedTickStaysRateLimited) {
    GameMap const map = flatWithWall();
    double const max_turn =
        (k_ski_heading_max_rate * k_physics_tick).numerical_value_in(mp_units::one);
    for (suit::SuitType suit : k_suits) {
        for (bool steer : {false, true}) {
            PlayerState start = besideWall(suit, layerMm());
            start.live.body.skiing = true;
            start.live.body.ski_normal = k_wall_normal;
            start.live.body.ski_heading = Vec3<double>{0.0, -1.0, 0.0};  // against the line
            PlayerInputState const in =
                steer ? steered(skiAttach(k_yaw_py), true) : skiAttach(k_yaw_py);
            Stepper stepper{map};
            PlayerState const first = stepper.once(start, in).state;
            ASSERT_TRUE(first.live.body.ski_locked) << suit::name(suit);
            EXPECT_LE(angleBetween(first.live.body.ski_heading, start.live.body.ski_heading),
                      max_turn + k_quantum_angle)
                << suit::name(suit) << " steer " << steer;
        }
    }
}

TEST(SkiLockSteerStepTest, ReleasingTheKeyLevelsTheLineAndHoldsTheNewHeight) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Stepper stepper{map};
        PlayerState const start = ridingWall(suit, 5000.0);
        PlayerState body = stepper.run(start, k_one_second / 2, steered(skiAttach(k_yaw_py), true));
        ASSERT_TRUE(body.live.body.ski_locked) << suit::name(suit);
        ASSERT_GT(body.live.body.ski_heading.z, k_quantum_angle) << suit::name(suit);
        body = stepper.run(body, 3 * k_one_second, skiAttach(k_yaw_py));
        ASSERT_TRUE(body.live.body.ski_locked) << suit::name(suit);
        // A one-tick turn smaller than half a stored quantum rounds away, so the heading rests a
        // little short of level.
        EXPECT_NEAR(body.live.body.ski_heading.z, 0.0, 0.01 * std::sin(k_ski_lock_steer_angle))
            << suit::name(suit);
        double const held_z = zMm(body);
        EXPECT_GT(held_z, zMm(start)) << suit::name(suit);
        double lowest = held_z;
        stepper.run(body, k_one_second / 2, skiAttach(k_yaw_py),
                    [&](int, PlayerState const& now) { lowest = std::min(lowest, zMm(now)); });
        EXPECT_GE(lowest, held_z - Length{k_ski_layer_ramp}.numerical_value_in(mm))
            << suit::name(suit);
    }
}

TEST(SkiLockSteerStepTest, DescendingToTheLineAStructureLockHoldsItStillLocked) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState const start = bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - layerMm(),
                                         -20'000.0, minHeightMm(suit) + 600.0, 0.0, 10.0, 0.0);
        PlayerInputState const away = steered(skiAttach(k_yaw_py), false);
        expectLockNeverBelowTheLine(map, start, away, 2 * k_one_second, "descending");
        Stepper stepper{map};
        EXPECT_TRUE(stepper.run(start, 2 * k_one_second, away).live.body.ski_locked)
            << suit::name(suit);
    }
}

std::vector<PlayerState> steeredRide(GameMap const& map, suit::SuitType suit) {
    std::vector<PlayerState> states;
    auto const record = [&](int, PlayerState const& now) { states.push_back(now); };
    Stepper stepper{map};
    PlayerState body = stepper.run(ridingWall(suit, 10'000.0), k_one_second / 2,
                                   steered(skiAttach(k_yaw_py), true), record);
    body = stepper.run(body, k_one_second / 2, steered(skiAttach(k_yaw_py), false), record);
    stepper.run(body, k_one_second / 2, skiAttach(k_yaw_py), record);
    return states;
}

TEST(SkiLockSteerStepTest, ASteeredLockReSimulatesBitIdentically) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        std::vector<PlayerState> const a = steeredRide(map, suit);
        std::vector<PlayerState> const b = steeredRide(map, suit);
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            auto const& x = a[i].live;
            auto const& y = b[i].live;
            ASSERT_EQ(x.body.position.z, y.body.position.z) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.body.position.y, y.body.position.y) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.body.velocity.z, y.body.velocity.z) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.body.velocity.y, y.body.velocity.y) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.vitals.energy, y.vitals.energy) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.body.ski_locked, y.body.ski_locked) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.body.position.x, y.body.position.x) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.body.velocity.x, y.body.velocity.x) << suit::name(suit) << " tick " << i;
            ASSERT_EQ(x.body.ski_heading.x, y.body.ski_heading.x) << suit::name(suit);
            ASSERT_EQ(x.body.ski_heading.y, y.body.ski_heading.y) << suit::name(suit);
            ASSERT_EQ(x.body.ski_heading.z, y.body.ski_heading.z) << suit::name(suit);
        }
    }
}

TEST(SkiLockSteerStepTest, TheAwayKeyOverARisingTerrainFloorKeepsTheBoardOnTheLine) {
    constexpr double k_deg_rise = 10.0;
    GameMap const map = risingAlongWall(k_deg_rise);
    for (suit::SuitType suit : k_suits) {
        double const y0 = -8000.0;
        double const ground0 = std::tan(k_deg_rise * k_deg) * y0;
        PlayerState const start = bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - layerMm(), y0,
                                         ground0 + minHeightMm(suit) + 50.0, 0.0, 10.0, 0.0);
        expectLockNeverBelowTheLine(map, start, steered(skiAttach(k_yaw_py), false), k_one_second,
                                    "rising, away key");
    }
}

// flatWithWall plus a low box against the wall from y = 0 on: a structure floor under the line.
constexpr double k_step_top_mm = 3000.0;
GameMap wallWithStructureFloor() {
    GameMap map = flatWithWall();
    StructurePrimitive floor;
    floor.kind = StructureKind::k_box;
    floor.center_x_mm = k_wall_face_x_mm - 5000.0;
    floor.center_y_mm = 15'000.0;
    floor.center_z_mm = k_step_top_mm / 2.0;
    floor.half_x_mm = 5000.0;
    floor.half_y_mm = 15'000.0;
    floor.half_z_mm = k_step_top_mm / 2.0;
    map.structures.push_back(floor);
    return map;
}

TEST(SkiLockSteerStepTest, TheAwayKeyOntoAStructureFloorEndsTheLockAsTheNearestSurface) {
    GameMap const map = wallWithStructureFloor();
    for (suit::SuitType suit : k_suits) {
        PlayerState body = bodyAt(suit, k_wall_face_x_mm - radiusMm(suit) - layerMm(), 1000.0,
                                  k_step_top_mm + 900.0, 0.0, 10.0, 0.0);
        Stepper stepper{map};
        body = stepper.once(body, skiAttach(k_yaw_py)).state;
        ASSERT_TRUE(body.live.body.ski_locked) << suit::name(suit);
        PlayerInputState const away = steered(skiAttach(k_yaw_py), false);
        bool ended = false;
        for (int t = 0; t < k_one_second && !ended; ++t) {
            body = stepper.once(body, away).state;
            ended = !body.live.body.ski_locked;
        }
        EXPECT_TRUE(ended) << suit::name(suit);
        EXPECT_TRUE(body.live.body.skiing) << suit::name(suit);
        EXPECT_GT(body.live.body.ski_normal.z, k_ski_lock_max_up_cos) << suit::name(suit);
        EXPECT_GE(zMm(body), k_step_top_mm) << suit::name(suit);
    }
}

// --- rule 4: a lock opens only while the view looks along the face ---
// Every lock face below faces -x (out direction o = -x), so its level line runs along +-y.

constexpr std::uint16_t k_yaw_ny = 49152;  // view along -y
constexpr double k_yaw_quantum_rad = 2.0 * std::numbers::pi / 65536.0;

// Whole view_yaw quanta from the level line still inside the entry gate; one more is outside.
int gateQuantaInside() {
    return static_cast<int>(std::floor(std::acos(k_ski_lock_entry_view_cos) / k_yaw_quantum_rad));
}

struct EntryView {
    std::string name;
    std::uint16_t yaw;
    bool opens;
};

std::vector<EntryView> entryViews() {
    int const in = gateQuantaInside();
    int const out = in + 1;
    auto yaw = [](int q) { return static_cast<std::uint16_t>(q & 0xFFFF); };
    std::vector<EntryView> views = {{"along +y", k_yaw_py, true},
                                    {"along -y", k_yaw_ny, true},
                                    {"out of the face (-x)", k_yaw_nx, false},
                                    {"into the face (+x)", k_yaw_px, false}};
    for (int line : {int{k_yaw_py}, int{k_yaw_ny}}) {
        for (int sign : {-1, 1}) {
            std::string const at = std::to_string(line) + (sign > 0 ? "+" : "-");
            views.push_back({at + "inside", yaw(line + sign * in), true});
            views.push_back({at + "outside", yaw(line + sign * out), false});
        }
    }
    return views;
}

Vec3<double> viewForwardOf(std::uint16_t yaw) {
    double const a = static_cast<double>(yaw) * k_yaw_quantum_rad;
    return Vec3<double>{std::cos(a), std::sin(a), 0.0};
}

struct LockFaceCase {
    char const* name;
    GameMap map;
    std::function<PlayerState(suit::SuitType)> start;
};

std::vector<LockFaceCase> lockFaceCases() {
    GameMap terrain = steepTerrainFace(70.0);
    GameMap pipe = terrainHalfPipe();
    GameMap const wall = flatWithWall();
    auto on_terrain = [m = terrain](suit::SuitType suit) {
        return bodyAt(suit, 0.0, 0.0, feetAtTheLayerMm(m, suit, 0.0));
    };
    auto on_pipe = [m = pipe](suit::SuitType suit) {
        return bodyAt(suit, 5000.0, 0.0, feetAtTheLayerMm(m, suit, 5000.0));
    };
    auto on_wall = [](suit::SuitType suit) {
        return besideWallAt(suit, minHeightMm(suit) + 300.0);
    };
    return {{"70-degree terrain", std::move(terrain), on_terrain},
            {"terrain half pipe", std::move(pipe), on_pipe},
            {"structure wall", wall, on_wall}};
}

TEST(SkiLockEntryTest, TheGateQuantaStraddleTheEntryCosine) {
    double const gate = std::acos(k_ski_lock_entry_view_cos);
    EXPECT_LT(gateQuantaInside() * k_yaw_quantum_rad, gate);
    EXPECT_GT((gateQuantaInside() + 1) * k_yaw_quantum_rad, gate);
}

TEST(SkiLockEntryTest, AnUnlockedBodyLocksOnTheFirstTickOnlyWhileTheViewLooksAlongTheFace) {
    for (LockFaceCase const& face : lockFaceCases()) {
        for (suit::SuitType suit : k_suits) {
            PlayerState const start = face.start(suit);
            ASSERT_FALSE(start.live.body.ski_locked);
            ASSERT_TRUE(isSkiLockFace(surfaceOf(start, face.map).normal, skiUp(start)))
                << face.name << " " << suit::name(suit);
            Vec3<double> const face_normal = surfaceOf(start, face.map).normal;
            for (EntryView const& view : entryViews()) {
                Stepper stepper{face.map};
                PlayerState const s = stepper.once(start, skiAttach(view.yaw)).state;
                EXPECT_EQ(s.live.body.ski_locked, view.opens)
                    << face.name << " " << suit::name(suit) << " " << view.name;
                if (!view.opens) continue;
                // A lock skis against the face it opened on.
                EXPECT_TRUE(s.live.body.skiing)
                    << face.name << " " << suit::name(suit) << " " << view.name;
                EXPECT_GT(dot(s.live.body.ski_normal, face_normal), 0.99)
                    << face.name << " " << suit::name(suit) << " " << view.name;
            }
        }
    }
}

TEST(SkiLockEntryTest, SkiTickStartLocksOnlyWhileTheViewLooksAlongTheFace) {
    for (LockFaceCase const& face : lockFaceCases()) {
        for (suit::SuitType suit : k_suits) {
            PlayerState const start = face.start(suit);
            for (EntryView const& view : entryViews()) {
                SkiDirections directions;
                directions.view_forward = viewForwardOf(view.yaw);
                SkiStart const s = skiTickStart(start, skiAttach(view.yaw), directions,
                                                freeHeading(), face.map, face.map.structures);
                EXPECT_TRUE(s.engaged) << face.name << " " << suit::name(suit) << " " << view.name;
                EXPECT_EQ(s.lock, view.opens)
                    << face.name << " " << suit::name(suit) << " " << view.name;
            }
        }
    }
}

TEST(SkiLockEntryTest, ViewPitchDoesNotChangeTheEntry) {
    auto const pitch80 = static_cast<std::int16_t>(std::lround(80.0 / 360.0 * 65536.0));
    for (LockFaceCase const& face : lockFaceCases()) {
        for (suit::SuitType suit : k_suits) {
            PlayerState const start = face.start(suit);
            for (EntryView const& view : entryViews()) {
                Stepper level{face.map};
                bool const at_zero =
                    level.once(start, skiAttach(view.yaw)).state.live.body.ski_locked;
                for (std::int16_t pitch : {pitch80, static_cast<std::int16_t>(-pitch80)}) {
                    PlayerInputState in = skiAttach(view.yaw);
                    in.controls.view_pitch = pitch;
                    Stepper stepper{face.map};
                    EXPECT_EQ(stepper.once(start, in).state.live.body.ski_locked, at_zero)
                        << face.name << " " << suit::name(suit) << " " << view.name << " pitch "
                        << pitch;
                }
            }
        }
    }
}

TEST(SkiLockEntryTest, AHeldLockKeepsForEveryViewAndEndsWhenAttachIsReleased) {
    for (LockFaceCase const& face : lockFaceCases()) {
        for (suit::SuitType suit : k_suits) {
            Stepper stepper{face.map};
            PlayerState const locked = stepper.once(face.start(suit), skiAttach(k_yaw_py)).state;
            ASSERT_TRUE(locked.live.body.ski_locked) << face.name << " " << suit::name(suit);
            for (EntryView const& view : entryViews()) {
                Stepper keep{face.map};
                EXPECT_TRUE(keep.once(locked, skiAttach(view.yaw)).state.live.body.ski_locked)
                    << face.name << " " << suit::name(suit) << " " << view.name;
                Stepper release{face.map};
                EXPECT_FALSE(release.once(locked, ski(view.yaw)).state.live.body.ski_locked)
                    << face.name << " " << suit::name(suit) << " " << view.name;
            }
        }
    }
}

TEST(SkiLockEntryTest, AHeldLockLatchesForASecondWhileTheViewTurnsOutInAndBack) {
    for (LockFaceCase const& face : lockFaceCases()) {
        for (suit::SuitType suit : k_suits) {
            Stepper stepper{face.map};
            PlayerState body = stepper.once(face.start(suit), skiAttach(k_yaw_py)).state;
            ASSERT_TRUE(body.live.body.ski_locked) << face.name << " " << suit::name(suit);
            for (int t = 0; t < k_one_second; ++t) {
                std::uint16_t const yaw = t < 30 ? k_yaw_nx : t < 60 ? k_yaw_px : k_yaw_py;
                body = stepper.once(body, skiAttach(yaw)).state;
                ASSERT_TRUE(body.live.body.ski_locked)
                    << face.name << " " << suit::name(suit) << " tick " << t;
            }
        }
    }
}

TEST(SkiLockEntryTest, LookingDownTheFaceTheBodySkisTheFallLine) {
    GameMap const map = steepTerrainFace(70.0);
    Vec3<double> const n{-std::sin(70.0 * k_deg), 0.0, std::cos(70.0 * k_deg)};
    for (suit::SuitType suit : k_suits) {
        PlayerState const start = bodyAt(suit, 0.0, 0.0, feetAtTheLayerMm(map, suit, 0.0));
        Stepper stepper{map};
        PlayerState const end =
            stepper.run(start, k_one_second, skiAttach(k_yaw_nx), [&](int t, PlayerState const& s) {
                ASSERT_FALSE(s.live.body.ski_locked) << suit::name(suit) << " tick " << t;
            });
        Vec3<double> const v = velocityMms(end);
        Vec3<double> const tangential = v - n * dot(v, n);
        EXPECT_GT(magnitude(tangential), 0.0) << suit::name(suit);
        EXPECT_LE(std::abs(v.y), 0.1 * magnitude(tangential)) << suit::name(suit);
        EXPECT_LT(zMm(end), zMm(start)) << suit::name(suit);
    }
}

TEST(SkiLockEntryTest, AClampedSessionNeverLocksForAnyView) {
    for (LockFaceCase const& face : lockFaceCases()) {
        for (suit::SuitType suit : k_suits) {
            for (EntryView const& view : entryViews()) {
                Stepper stepper{face.map, MovementConstraint{}};
                EXPECT_FALSE(
                    stepper.once(face.start(suit), skiAttach(view.yaw)).state.live.body.ski_locked)
                    << face.name << " " << suit::name(suit) << " " << view.name;
            }
        }
    }
}

// --- the extracted ski rules ---

TEST(SkiBearingShareTest, FullAtAndBelowTheLayerNoneAtAndAboveTheRampLinearBetween) {
    Length const layer = k_ski_layer;
    Length const ramp = k_ski_layer_ramp;
    EXPECT_EQ(skiBearingShare(layer), 1.0);
    EXPECT_EQ(skiBearingShare(layer / 2.0), 1.0);
    EXPECT_EQ(skiBearingShare(0.0 * mm), 1.0);
    EXPECT_EQ(skiBearingShare(layer + ramp), 0.0);
    EXPECT_EQ(skiBearingShare(layer + 2.0 * ramp), 0.0);
    for (double f : {0.1, 0.5, 0.9}) {
        double const share = skiBearingShare(layer + f * ramp);
        EXPECT_GT(share, 0.0) << f;
        EXPECT_LT(share, 1.0) << f;
        EXPECT_NEAR(share, 1.0 - f, 1e-9) << f;
    }
    double last = 1.0;
    for (int i = 0; i <= 200; ++i) {
        double const share = skiBearingShare(layer + ramp * (i / 100.0 - 0.5));
        EXPECT_LE(share, last) << i;
        last = share;
    }
}

// A start locked on the -x facing wall, its heading the +y level line.
SkiStart lockedOnWall() {
    SkiStart s;
    s.surface.found = true;
    s.surface.kind = SkiSurfaceKind::k_structure;
    s.surface.normal = k_wall_normal;
    s.surface.distance = k_ski_layer;
    s.engaged = true;
    s.lock = true;
    s.bears = true;
    s.heading = Vec3<double>{0.0, 1.0, 0.0};
    s.steered = true;
    return s;
}
Vec3<Speed> speedMmsVec(double x, double y, double z) {
    return Vec3<Speed>{x * mm / s, y * mm / s, z * mm / s};
}

TEST(SkiHoldTest, WithoutACommandTheVelocityIsUnchangedAndEveryNumberZero) {
    SkiStart start = lockedOnWall();
    start.steered = false;
    Vec3<Speed> const v = speedMmsVec(0.0, 5000.0, -2000.0);
    for (suit::SuitType suit : k_suits) {
        SkiHold const held = skiHold(start, v, suit, false, suit::describe(suit).energy);
        EXPECT_QUANTITY_EQ(held.velocity.x, v.x) << suit::name(suit);
        EXPECT_QUANTITY_EQ(held.velocity.y, v.y) << suit::name(suit);
        EXPECT_QUANTITY_EQ(held.velocity.z, v.z) << suit::name(suit);
        EXPECT_EQ(held.edge_change_mm_s, 0.0) << suit::name(suit);
        EXPECT_QUANTITY_EQ(held.assist_applied, Speed{}) << suit::name(suit);
        EXPECT_QUANTITY_EQ(held.assist_wanted, Speed{}) << suit::name(suit);
    }
}

TEST(SkiHoldTest, JettingRunsNoAssist) {
    Vec3<Speed> const v = speedMmsVec(0.0, 5000.0, -2000.0);
    for (suit::SuitType suit : k_suits) {
        SkiHold const held = skiHold(lockedOnWall(), v, suit, true, suit::describe(suit).energy);
        EXPECT_QUANTITY_EQ(held.assist_applied, Speed{}) << suit::name(suit);
        EXPECT_QUANTITY_EQ(held.assist_wanted, Speed{}) << suit::name(suit);
    }
}

TEST(SkiHoldTest, AnEmptyPoolOnADriftingLockAppliesNothingButStillWantsTheAssist) {
    // A downward drift several ticks of the edge cap deep, so the edge alone cannot hold it.
    double const along_mms = 5000.0;
    double const cap_step_mms =
        Speed{skiEdgeCap(along_mms * mm / s) * k_physics_tick}.numerical_value_in(mm / s);
    Vec3<Speed> const v = speedMmsVec(0.0, along_mms, -4.0 * cap_step_mms);
    Speed const speed = std::hypot(along_mms, 4.0 * cap_step_mms) * mm / s;
    ASSERT_GT(4.0 * cap_step_mms,
              2.0 * Speed{skiEdgeCap(speed) * k_physics_tick}.numerical_value_in(mm / s));
    for (suit::SuitType suit : k_suits) {
        SkiHold const held = skiHold(lockedOnWall(), v, suit, false, 0);
        EXPECT_QUANTITY_EQ(held.assist_applied, Speed{}) << suit::name(suit);
        EXPECT_GT(held.assist_wanted, Speed{}) << suit::name(suit);
    }
}

TEST(SkiLockJumpTest, WithoutALockDirectionAndVelocityAreUnchanged) {
    SkiStart start = lockedOnWall();
    start.lock = false;
    Vec3<double> const into{0.6, 0.0, 0.8};
    Vec3<Speed> const toward = speedMmsVec(3000.0, 1000.0, 500.0);
    SkiJumpStart const j = skiLockJump(start, into, toward);
    EXPECT_EQ(j.direction.x, into.x);
    EXPECT_EQ(j.direction.y, into.y);
    EXPECT_EQ(j.direction.z, into.z);
    EXPECT_QUANTITY_EQ(j.velocity.x, toward.x);
    EXPECT_QUANTITY_EQ(j.velocity.y, toward.y);
    EXPECT_QUANTITY_EQ(j.velocity.z, toward.z);
}

TEST(SkiLockJumpTest, ALockDropsTheDirectionPartIntoTheFaceAndKeepsOneAwayOrAlong) {
    SkiJumpStart const into = skiLockJump(lockedOnWall(), Vec3<double>{0.6, 0.0, 0.8}, {});
    // Only the into-face part goes; the rest is not renormalized.
    EXPECT_NEAR(into.direction.x, 0.0, 1e-12);
    EXPECT_NEAR(into.direction.y, 0.0, 1e-12);
    EXPECT_NEAR(into.direction.z, 0.8, 1e-12);
    SkiJumpStart const straight = skiLockJump(lockedOnWall(), Vec3<double>{1.0, 0.0, 0.0}, {});
    EXPECT_NEAR(magnitude(straight.direction), 0.0, 1e-12) << "straight into the face is zero";
    for (Vec3<double> const kept : {Vec3<double>{-0.6, 0.0, 0.8}, Vec3<double>{0.0, 0.6, 0.8}}) {
        SkiJumpStart const j = skiLockJump(lockedOnWall(), kept, {});
        EXPECT_NEAR(j.direction.x, kept.x, 1e-12);
        EXPECT_NEAR(j.direction.y, kept.y, 1e-12);
        EXPECT_NEAR(j.direction.z, kept.z, 1e-12);
    }
}

TEST(SkiLockJumpTest, ALockDropsTheVelocityTowardTheFaceAndKeepsOneAway) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    SkiJumpStart const toward = skiLockJump(lockedOnWall(), up, speedMmsVec(3000.0, 1000.0, 500.0));
    EXPECT_QUANTITY_NEAR(toward.velocity.x, 0.0 * mm / s, 1e-6 * mm / s);
    EXPECT_QUANTITY_NEAR(toward.velocity.y, 1000.0 * mm / s, 1e-6 * mm / s);
    EXPECT_QUANTITY_NEAR(toward.velocity.z, 500.0 * mm / s, 1e-6 * mm / s);
    Vec3<Speed> const away_v = speedMmsVec(-3000.0, 1000.0, 500.0);
    SkiJumpStart const away = skiLockJump(lockedOnWall(), up, away_v);
    EXPECT_QUANTITY_EQ(away.velocity.x, away_v.x);
    EXPECT_QUANTITY_EQ(away.velocity.y, away_v.y);
    EXPECT_QUANTITY_EQ(away.velocity.z, away_v.z);
}

TEST(SkiLiftToLockLineTest, NoLockOrATerrainLockLeavesTheMotionUnchanged) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState const low = besideWallAt(suit, 0.8 * minHeightMm(suit));
        SkiMotion const motion{feetOf(low), speedMmsVec(0.0, 1000.0, -800.0)};
        SkiStart unlocked = lockedOnWall();
        unlocked.lock = false;
        SkiStart terrain = lockedOnWall();
        terrain.surface.kind = SkiSurfaceKind::k_terrain;
        for (SkiStart const& start : {unlocked, terrain}) {
            SkiMotion const out = skiLiftToLockLine(start, map, radiusOf(suit), motion);
            EXPECT_QUANTITY_EQ(out.feet.z, motion.feet.z) << suit::name(suit);
            EXPECT_QUANTITY_EQ(out.feet.x, motion.feet.x) << suit::name(suit);
            EXPECT_QUANTITY_EQ(out.velocity.z, motion.velocity.z) << suit::name(suit);
        }
    }
}

TEST(SkiLiftToLockLineTest, AStructureLockBelowTheLineRisesOntoItAndStopsFalling) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState const low = besideWallAt(suit, 0.8 * minHeightMm(suit));
        ASSERT_LT(clearanceOnMm(low, map, k_wall_normal), 0.0) << suit::name(suit);
        for (double vz : {-800.0, 800.0}) {
            SkiMotion const motion{feetOf(low), speedMmsVec(0.0, 1000.0, vz)};
            SkiMotion const out = skiLiftToLockLine(lockedOnWall(), map, radiusOf(suit), motion);
            EXPECT_QUANTITY_NEAR(
                skiLockBoardClearance(map, out.feet, k_wall_normal, radiusOf(suit)), 0.0 * mm,
                1.0 * mm)
                << suit::name(suit);
            EXPECT_GT(out.feet.z, motion.feet.z) << suit::name(suit);
            EXPECT_QUANTITY_EQ(out.feet.x, motion.feet.x) << suit::name(suit);
            if (vz < 0.0) {
                EXPECT_QUANTITY_EQ(out.velocity.z, Speed{}) << suit::name(suit);
            } else {
                EXPECT_QUANTITY_EQ(out.velocity.z, motion.velocity.z) << suit::name(suit);
            }
        }
    }
}

TEST(SkiTickEndTest, SkiNotHeldFindsNothingAndSetsNoFlag) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        PlayerState const body = besideWallAt(suit, minHeightMm(suit) + 300.0);
        PlayerInputState in = skiAttach(k_yaw_py);
        in.controls.ski_held = false;
        SkiEnd const end = skiTickEnd(lockedOnWall(), in, false, suit, map, map.structures,
                                      feetOf(body), speedMmsVec(1000.0, 0.0, 0.0));
        EXPECT_FALSE(end.surface.found) << suit::name(suit);
        EXPECT_FALSE(end.skiing) << suit::name(suit);
        EXPECT_FALSE(end.locked) << suit::name(suit);
        EXPECT_FALSE(end.bears) << suit::name(suit);
        EXPECT_FALSE(end.preparing) << suit::name(suit);
    }
}

TEST(SkiTickEndTest, TheLockEndsOnAJumpOnAReleasedAttachOrOffALockFace) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        Vec3<Length> const at_wall = feetOf(besideWallAt(suit, minHeightMm(suit) + 300.0));
        Vec3<Length> const on_floor = feetOf(bodyAt(suit, -20'000.0, 0.0, layerMm()));
        Vec3<Speed> const v = speedMmsVec(0.0, 1000.0, 0.0);
        SkiStart const start = lockedOnWall();
        PlayerInputState const held = skiAttach(k_yaw_py);
        EXPECT_TRUE(skiTickEnd(start, held, false, suit, map, map.structures, at_wall, v).locked)
            << suit::name(suit);
        EXPECT_FALSE(skiTickEnd(start, held, true, suit, map, map.structures, at_wall, v).locked)
            << suit::name(suit);
        EXPECT_FALSE(
            skiTickEnd(start, ski(k_yaw_py), false, suit, map, map.structures, at_wall, v).locked)
            << suit::name(suit);
        SkiEnd const floor = skiTickEnd(start, held, false, suit, map, map.structures, on_floor, v);
        ASSERT_TRUE(floor.surface.found) << suit::name(suit);
        EXPECT_FALSE(floor.locked) << suit::name(suit);
    }
}

// Feet at the ski layer of a terrain floor, and of a plumb structure wall far above the floor.
struct EndSpot {
    char const* name;
    Vec3<Length> feet;
    Vec3<double> normal;
};
std::vector<EndSpot> endSpots(suit::SuitType suit) {
    return {{"floor", feetOf(bodyAt(suit, -20'000.0, 0.0, layerMm())), {0.0, 0.0, 1.0}},
            {"wall", feetOf(besideWall(suit, layerMm())), k_wall_normal}};
}

TEST(SkiTickEndTest, NotEngagedBesideASurfaceItFindsNoneAndStillPreparesOnAnApproach) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        for (EndSpot const& spot : endSpots(suit)) {
            SCOPED_TRACE(::testing::Message() << spot.name << " " << suit::name(suit));
            SkiStart start;  // ski held at tick start below the speed gate: not engaged
            ASSERT_FALSE(start.engaged);
            ASSERT_TRUE(
                skiSurface(map, map.structures, spot.feet, suitCapsule(suit), start.up).found);
            // Toward the surface, along it and away from it.
            for (double const toward : {1000.0, 0.0, -1000.0}) {
                Vec3<Speed> const v =
                    speedMmsVec(-toward * spot.normal.x, 1000.0, -toward * spot.normal.z);
                SkiEnd const end = skiTickEnd(start, skiAttach(k_yaw_py), false, suit, map,
                                              map.structures, spot.feet, v);
                EXPECT_FALSE(end.surface.found) << toward;
                EXPECT_FALSE(end.skiing) << toward;
                EXPECT_FALSE(end.locked) << toward;
                EXPECT_FALSE(end.bears) << toward;
                EXPECT_EQ(end.preparing, toward > 0.0) << toward;
            }
        }
    }
}

TEST(SkiTickEndTest, EngagedItReportsTheSkiSurfaceAtTheFeetAndDoesNotPrepare) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        for (EndSpot const& spot : endSpots(suit)) {
            SCOPED_TRACE(::testing::Message() << spot.name << " " << suit::name(suit));
            SkiStart start;
            start.engaged = true;
            SkiSurface const want =
                skiSurface(map, map.structures, spot.feet, suitCapsule(suit), start.up);
            ASSERT_TRUE(want.found);
            Vec3<Speed> const toward =
                speedMmsVec(-1000.0 * spot.normal.x, 1000.0, -1000.0 * spot.normal.z);
            SkiEnd const end = skiTickEnd(start, ski(k_yaw_py), false, suit, map, map.structures,
                                          spot.feet, toward);
            EXPECT_TRUE(end.surface.found);
            EXPECT_EQ(end.surface.kind, want.kind);
            EXPECT_QUANTITY_EQ(end.surface.distance, want.distance);
            EXPECT_EQ(end.surface.normal.x, want.normal.x);
            EXPECT_EQ(end.surface.normal.y, want.normal.y);
            EXPECT_EQ(end.surface.normal.z, want.normal.z);
            EXPECT_EQ(end.surface.solid_surface, want.solid_surface);
            EXPECT_TRUE(end.skiing);
            EXPECT_TRUE(end.bears);
            EXPECT_FALSE(end.locked);  // no lock at tick start
            EXPECT_FALSE(end.preparing);
        }
    }
}

TEST(SkiTickEndTest, EngagedWithNoSurfaceInRangeItEndsTheSkiing) {
    GameMap const map = flatWithWall();
    for (suit::SuitType suit : k_suits) {
        SkiStart start;
        start.engaged = true;
        Vec3<Length> const high = feetOf(bodyAt(suit, -20'000.0, 0.0, 30'000.0));
        SkiEnd const end = skiTickEnd(start, ski(k_yaw_py), false, suit, map, map.structures, high,
                                      speedMmsVec(0.0, 0.0, -1000.0));
        EXPECT_FALSE(end.surface.found) << suit::name(suit);
        EXPECT_FALSE(end.skiing) << suit::name(suit);
        EXPECT_FALSE(end.bears) << suit::name(suit);
        EXPECT_FALSE(end.preparing) << suit::name(suit);
    }
}

// --- the lock's minimum height on stacked maps (rules 4 and 11b against the floor) ---

// An 80 m square floor at 0 under a slab [3000, 4000] mm with open sky above, and a solid
// wall-shape region standing on the slab along y, its -x face at x = k_slab_wall_face_x_mm.
constexpr double k_stack_slab_top_mm = 4000.0;
constexpr double k_slab_wall_face_x_mm = 6000.0;
GameMap slabWithRegionWall() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : {0.0, 3000.0, k_stack_slab_top_mm}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.base_layer = 2;
    wall.z_min_mm = 0.0;
    wall.z_max_mm = 8000.0;
    wall.half_width_mm = 200.0;
    wall.ax_mm = k_slab_wall_face_x_mm + wall.half_width_mm;
    wall.ay_mm = -38'000.0;
    wall.bx_mm = wall.ax_mm;
    wall.by_mm = 38'000.0;
    map.regions.push_back(wall);
    buildRegionIndex(&map);
    return map;
}

// An 80 m square ground at 4000 mm with a round pit of radius k_pit_radius_mm carved down to a
// floor at k_pit_floor_mm round the origin: the pit's wall is a region face below the rim.
constexpr double k_pit_floor_mm = 1000.0;
constexpr double k_pit_radius_mm = 8000.0;
GameMap groundWithPit() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 4000.0; }));
    Region pit;
    pit.shape = RegionShape::k_circle;
    pit.sign = RegionSign::k_void;
    pit.extent = RegionExtent::k_layer_offset;
    pit.base_layer = 0;
    pit.z_min_mm = k_pit_floor_mm - 4000.0;
    pit.z_max_mm = 0.0;
    pit.radius_mm = k_pit_radius_mm;
    map.regions.push_back(pit);
    buildRegionIndex(&map);
    return map;
}

struct StackedWall {
    char const* name;
    GameMap map;
    double face_x_mm;  // the face's x on the y = 0 line; its normal is -x there
    double floor_mm;   // the floor under the board's edge
};
std::vector<StackedWall> stackedWalls() {
    return {
        {"region wall on a slab", slabWithRegionWall(), k_slab_wall_face_x_mm, k_stack_slab_top_mm},
        {"pit wall below the rim", groundWithPit(), k_pit_radius_mm, k_pit_floor_mm}};
}

// On the face's ski layer, `z_mm` high.
PlayerState besideFaceAt(StackedWall const& w, suit::SuitType suit, double z_mm) {
    return bodyAt(suit, w.face_x_mm - radiusMm(suit) - layerMm(), 0.0, z_mm);
}

TEST(SkiLockFloorTest, ANewLockOnAStackedRegionFaceNeedsTheMinimumHeightOverItsFloor) {
    for (StackedWall const& w : stackedWalls()) {
        for (suit::SuitType suit : k_suits) {
            double const line = w.floor_mm + minHeightMm(suit);
            PlayerState const low = besideFaceAt(w, suit, std::floor(line) - 1.0);
            PlayerState const high = besideFaceAt(w, suit, std::ceil(line));
            for (PlayerState const* body : {&low, &high}) {
                SkiSurface const s = surfaceOf(*body, w.map);
                ASSERT_TRUE(s.found) << w.name << " " << suit::name(suit);
                ASSERT_EQ(s.kind, SkiSurfaceKind::k_region) << w.name << " " << suit::name(suit);
                ASSERT_TRUE(isSkiLockFace(s.normal, skiUp(*body)))
                    << w.name << " " << suit::name(suit);
            }
            EXPECT_LT(clearanceOnMm(low, w.map, k_wall_normal), 0.0)
                << w.name << " " << suit::name(suit);
            EXPECT_GE(clearanceOnMm(high, w.map, k_wall_normal), 0.0)
                << w.name << " " << suit::name(suit);
            SkiDirections directions;
            directions.view_forward = viewForwardOf(k_yaw_py);
            EXPECT_FALSE(skiTickStart(low, skiAttach(k_yaw_py), directions, freeHeading(), w.map,
                                      w.map.structures)
                             .lock)
                << w.name << " " << suit::name(suit);
            EXPECT_TRUE(skiTickStart(high, skiAttach(k_yaw_py), directions, freeHeading(), w.map,
                                     w.map.structures)
                            .lock)
                << w.name << " " << suit::name(suit);
            Stepper a{w.map};
            EXPECT_FALSE(a.once(low, skiAttach(k_yaw_py)).state.live.body.ski_locked)
                << w.name << " " << suit::name(suit);
            Stepper b{w.map};
            EXPECT_TRUE(b.once(high, skiAttach(k_yaw_py)).state.live.body.ski_locked)
                << w.name << " " << suit::name(suit);
        }
    }
}

// A lock on a region face with the face's normal, as rule 4 leaves it.
SkiStart lockedOnRegionFace() {
    SkiStart s = lockedOnWall();
    s.surface.kind = SkiSurfaceKind::k_region;
    return s;
}

TEST(SkiLockFloorTest, LiftToLockLineRaisesAStackedLockOntoItsFloorsLineAndLeavesAHighOne) {
    for (StackedWall const& w : stackedWalls()) {
        for (suit::SuitType suit : k_suits) {
            double const line = w.floor_mm + minHeightMm(suit);
            SkiMotion const low{feetOf(besideFaceAt(w, suit, w.floor_mm + 0.8 * minHeightMm(suit))),
                                speedMmsVec(0.0, 1000.0, -800.0)};
            SkiMotion const out =
                skiLiftToLockLine(lockedOnRegionFace(), w.map, radiusOf(suit), low);
            EXPECT_GE(out.feet.z, (line - k_line_tol_mm) * mm) << w.name << " " << suit::name(suit);
            EXPECT_GE(skiLockBoardClearance(w.map, out.feet, k_wall_normal, radiusOf(suit)),
                      -k_line_tol_mm * mm)
                << w.name << " " << suit::name(suit);
            EXPECT_QUANTITY_EQ(out.velocity.z, Speed{}) << w.name << " " << suit::name(suit);

            SkiMotion const high{feetOf(besideFaceAt(w, suit, line + 300.0)),
                                 speedMmsVec(0.0, 1000.0, -800.0)};
            SkiMotion const kept =
                skiLiftToLockLine(lockedOnRegionFace(), w.map, radiusOf(suit), high);
            EXPECT_QUANTITY_EQ(kept.feet.z, high.feet.z) << w.name << " " << suit::name(suit);
            EXPECT_QUANTITY_EQ(kept.velocity.z, high.velocity.z)
                << w.name << " " << suit::name(suit);

            SkiStart terrain = lockedOnRegionFace();
            terrain.surface.kind = SkiSurfaceKind::k_terrain;
            SkiMotion const exempt = skiLiftToLockLine(terrain, w.map, radiusOf(suit), low);
            EXPECT_QUANTITY_EQ(exempt.feet.z, low.feet.z) << w.name << " " << suit::name(suit);
            EXPECT_QUANTITY_EQ(exempt.velocity.z, low.velocity.z)
                << w.name << " " << suit::name(suit);
        }
    }
}

TEST(SkiLockFloorTest, AHeldStackedLockPushedBelowItsFloorsLineIsKeptAndRaisedOntoIt) {
    for (StackedWall const& w : stackedWalls()) {
        for (suit::SuitType suit : k_suits) {
            double const line = w.floor_mm + minHeightMm(suit);
            Stepper stepper{w.map};
            PlayerState locked =
                stepper.run(besideFaceAt(w, suit, line + 300.0), 5, skiAttach(k_yaw_py));
            ASSERT_TRUE(locked.live.body.ski_locked) << w.name << " " << suit::name(suit);
            locked.live.body.position.z =
                exactLengthFromMm(std::llround(w.floor_mm + 0.8 * minHeightMm(suit)));
            locked.live.body.prev_position = locked.live.body.position;
            locked.live.body.velocity.z = -800 * mm / s;
            PlayerState const next = stepper.once(locked, skiAttach(k_yaw_py)).state;
            EXPECT_TRUE(next.live.body.ski_locked) << w.name << " " << suit::name(suit);
            EXPECT_GE(zMm(next), line - k_line_tol_mm) << w.name << " " << suit::name(suit);
            EXPECT_GE(velocityMms(next).z, 0.0) << w.name << " " << suit::name(suit);
        }
    }
}

// Smoke: the app's entry point, stepWorld, riding a region wall on a slab from just above the
// line with attach held and an empty pool, so the lock sinks onto the line and must stay on it.
TEST(SkiLockFloorSmokeTest, AStepWorldLockAlongARegionWallOnASlabNeverSinksBelowTheSlabsLine) {
    GameMap const map = slabWithRegionWall();
    for (suit::SuitType suit : k_suits) {
        double const line = k_stack_slab_top_mm + minHeightMm(suit);
        PlayerState start = bodyAt(suit, k_slab_wall_face_x_mm - radiusMm(suit) - layerMm(),
                                   -12'000.0, line + 50.0, 0.0, 8.0, 0.0);
        start.live.vitals.energy = 0;
        WorldStepper stepper{map, start};
        int locked = 0;
        int on_line = 0;
        for (int t = 0; t < 2 * k_one_second; ++t) {
            PlayerState const& s = stepper.once(skiAttach(k_yaw_py));
            if (t == 0) {
                ASSERT_TRUE(s.live.body.ski_locked) << suit::name(suit);
            }
            if (!s.live.body.ski_locked) continue;
            ++locked;
            double const c = clearanceOnMm(s, map, k_wall_normal);
            EXPECT_GE(zMm(s), line - k_line_tol_mm) << suit::name(suit) << " tick " << t;
            EXPECT_GE(c, -k_line_tol_mm) << suit::name(suit) << " tick " << t;
            if (c < k_line_tol_mm) ++on_line;
        }
        EXPECT_EQ(locked, 2 * k_one_second) << suit::name(suit) << ": the lock did not hold";
        EXPECT_GT(on_line, 0) << suit::name(suit) << ": the run never reached the lock line";
    }
}

// --- unstructured faces never take a lock ---

GameMap flatWithUnstructuredWall() {
    GameMap map = flatWithWall();
    map.structures.back().surface = StructureSurface::k_unstructured;
    return map;
}

TEST(SkiStepTest, SkiAndAttachBesideAnUnstructuredPlumbWallDoNotLock) {
    GameMap const built = flatWithWall();
    GameMap const rock = flatWithUnstructuredWall();
    for (suit::SuitType suit : k_suits) {
        Stepper a{built};
        EXPECT_TRUE(
            a.once(besideWall(suit, layerMm()), skiAttach(k_yaw_py)).state.live.body.ski_locked)
            << suit::name(suit);
        Stepper b{rock};
        EXPECT_FALSE(
            b.once(besideWall(suit, layerMm()), skiAttach(k_yaw_py)).state.live.body.ski_locked)
            << suit::name(suit);
    }
}

TEST(SkiTickEndTest, AHeldLockEndsOnAnUnstructuredFaceAndHoldsOnItsStructuredTwin) {
    GameMap const built = flatWithWall();
    GameMap const rock = flatWithUnstructuredWall();
    for (suit::SuitType suit : k_suits) {
        Vec3<Length> const at_wall = feetOf(besideWallAt(suit, minHeightMm(suit) + 300.0));
        Vec3<Speed> const v = speedMmsVec(0.0, 1000.0, 0.0);
        SkiStart const start = lockedOnWall();
        PlayerInputState const held = skiAttach(k_yaw_py);
        ASSERT_TRUE(held.controls.attach_held);
        EXPECT_TRUE(
            skiTickEnd(start, held, false, suit, built, built.structures, at_wall, v).locked)
            << suit::name(suit);
        SkiEnd const end = skiTickEnd(start, held, false, suit, rock, rock.structures, at_wall, v);
        ASSERT_TRUE(end.surface.found) << suit::name(suit);
        EXPECT_FALSE(end.locked) << suit::name(suit);
    }
}

}  // namespace
}  // namespace unbound
