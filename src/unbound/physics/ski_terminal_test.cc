/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// skiTerminalSpeed (kinematics/suit.hpp) against step(): on a uniform slope a skier just below the
// terminal speed speeds up and one just above it slows down, and on the shipped skatepark midline
// pipe the arrival speed matches the drag-only closed form. Every number comes from
// suit::describe, suit::airDrag, k_gravity, k_ski_friction_coeff and k_ski_layer.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::uint16_t k_yaw_along_px = 0;
constexpr std::uint16_t k_yaw_along_ny = 49152;

// A plane descending along +x at `deg` degrees, 300 m along the fall line, centred on the origin.
GameMap longSlopeDownX(double deg) {
    constexpr std::uint32_t k_n = 61;
    constexpr double k_cell = 5000.0;
    double const slope = -std::tan(deg * k_deg);
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, slope, 0.0, [slope](double x, double) { return slope * x; }));
    buildRegionIndex(&map);
    return map;
}

double layerMm() { return Length{k_ski_layer}.numerical_value_in(mm); }

Vec3<Length> feetOf(PlayerState const& p) {
    return Vec3<Length>{Length{p.live.body.position.x}, Length{p.live.body.position.y},
                        Length{p.live.body.position.z}};
}
Speed speedOf(PlayerState const& p) {
    return magnitude(Vec3<Speed>{Speed{p.live.body.velocity.x}, Speed{p.live.body.velocity.y},
                                 Speed{p.live.body.velocity.z}});
}

PlayerState bodyAt(suit::SuitType suit, double x, double y, double z, Vec3<double> v_mms = {}) {
    PlayerState p;
    p.spawn.agent_id = 3;
    p.spawn.suit_type = suit;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                                  exactLengthFromMm(std::llround(y)),
                                                  exactLengthFromMm(std::llround(z))};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity =
        Vec3<ExactSpeed>{std::llround(v_mms.x) * mm / s, std::llround(v_mms.y) * mm / s,
                         std::llround(v_mms.z) * mm / s};
    return p;
}

PlayerInputState skiInput(std::uint16_t yaw, bool forward) {
    PlayerInputState in;
    in.controls.ski_held = true;
    in.controls.view_yaw = yaw;
    in.controls.move_forward = forward;
    return in;
}

struct Stepper {
    GameMap const& map;
    std::vector<StructurePrimitive> solids = worldSolids(map, {});
    int tick = 0;
    PlayerState once(PlayerState const& s, PlayerInputState in) {
        ++tick;
        TickPoint const now = tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
        in.controls.tick = now;
        return step(s, in, now, map, freeHeading(), solids).state;
    }
};

// --- uniform slope: the terminal speed is where the speed along the fall line turns ---

constexpr std::array<double, 4> k_slope_degrees = {10.0, 20.0, 30.0, 45.0};
// Near the high end, with 250 m of slope ahead.
constexpr double k_slope_start_x_mm = -100'000.0;
constexpr int k_slope_ticks = 50;

struct SlopeRun {
    Speed initial;
    Speed final;
    bool skiing_every_tick;
};

SlopeRun runOnSlope(suit::SuitType suit, double deg, bool omni, double k) {
    GameMap const map = longSlopeDownX(deg);
    double const sin_t = std::sin(deg * k_deg);
    double const cos_t = std::cos(deg * k_deg);
    Speed const v_start = k * skiTerminalSpeed(suit, sin_t, omni);
    double const v_mms = v_start.numerical_value_in(mm / s);
    double const x0 = k_slope_start_x_mm;
    double const z0 = -std::tan(deg * k_deg) * x0 + layerMm() / cos_t;
    PlayerState agent = bodyAt(suit, x0, 0.0, z0, Vec3<double>{v_mms * cos_t, 0.0, -v_mms * sin_t});
    agent.live.body.skiing = true;
    agent.live.body.grounded = true;
    agent.live.body.ski_normal = Vec3<double>{sin_t, 0.0, cos_t};
    agent.live.body.ski_heading = Vec3<double>{cos_t, 0.0, -sin_t};

    SlopeRun run{speedOf(agent), speedOf(agent), true};
    Stepper stepper{map};
    PlayerInputState const in = skiInput(k_yaw_along_px, !omni);
    for (int t = 0; t < k_slope_ticks; ++t) {
        agent = stepper.once(agent, in);
        if (!agent.live.body.skiing) run.skiing_every_tick = false;
    }
    run.final = speedOf(agent);
    return run;
}

TEST(SkiTerminalStepTest, JustBelowTheTerminalSpeedTheSkierSpeedsUp) {
    for (suit::SuitType const suit : k_suits) {
        for (double const deg : k_slope_degrees) {
            for (bool const omni : {true, false}) {
                SlopeRun const run = runOnSlope(suit, deg, omni, 0.95);
                EXPECT_GT(run.final, run.initial)
                    << suit::name(suit) << " " << deg << " deg omni " << omni;
                EXPECT_TRUE(run.skiing_every_tick)
                    << suit::name(suit) << " " << deg << " deg omni " << omni;
            }
        }
    }
}

TEST(SkiTerminalStepTest, JustAboveTheTerminalSpeedTheSkierSlowsDown) {
    for (suit::SuitType const suit : k_suits) {
        for (double const deg : k_slope_degrees) {
            for (bool const omni : {true, false}) {
                SlopeRun const run = runOnSlope(suit, deg, omni, 1.05);
                EXPECT_LT(run.final, run.initial)
                    << suit::name(suit) << " " << deg << " deg omni " << omni;
                EXPECT_TRUE(run.skiing_every_tick)
                    << suit::name(suit) << " " << deg << " deg omni " << omni;
            }
        }
    }
}

// --- smoke: the shipped skatepark midline pipe, from rest at its high end ---

GameMap const& skatepark() {
    static GameMap const k_map = loadMap("maps/ubd_skatepark.map.ubd");
    return k_map;
}

// A plan point and the ride bottom height there.
struct PipePoint {
    double x_mm;
    double y_mm;
    double ride_bottom_mm;
};

// The map's start pipe in the north-east quadrant running along y: its high and low ends.
struct MidlinePipe {
    PipePoint high;
    PipePoint low;
};

// Half the flag's height: every start pipe is above it, every lower-floor piece below it.
double upperFloorSplitMm(GameMap const& map) {
    for (MapObjective const& o : map.objectives) {
        if (o.kind == ObjectiveKind::k_flag_stand) return o.z_mm / 2.0;
    }
    return 0.0;
}

std::optional<MidlinePipe> northEastMidlinePipe(GameMap const& map) {
    double const split_mm = upperFloorSplitMm(map);
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind != StructureKind::k_arc || s.center_x_mm <= 0.0 || s.center_y_mm <= 0.0 ||
            s.center_z_mm < split_mm) {
            continue;
        }
        double const dx = -std::sin(s.yaw_rad);
        double const dy = std::cos(s.yaw_rad);
        if (std::abs(dy) <= std::abs(dx)) continue;
        double const h = s.length_mm / 2.0;
        PipePoint const plus{s.center_x_mm + dx * h, s.center_y_mm + dy * h,
                             s.center_z_mm + s.slope * h - s.radius_mm};
        PipePoint const minus{s.center_x_mm - dx * h, s.center_y_mm - dy * h,
                              s.center_z_mm - s.slope * h - s.radius_mm};
        if (plus.ride_bottom_mm > minus.ride_bottom_mm) return MidlinePipe{plus, minus};
        return MidlinePipe{minus, plus};
    }
    return std::nullopt;
}

constexpr double k_pipe_start_along_mm = 5'000.0;
constexpr double k_pipe_start_lift_mm = 400.0;
constexpr int k_pipe_tick_cap = 3000;

TEST(SkiTerminalSmokeTest, SkateparkMidlinePipeArrivesNearTheDragOnlyClosedForm) {
    GameMap const& map = skatepark();
    std::optional<MidlinePipe> const pipe = northEastMidlinePipe(map);
    ASSERT_TRUE(pipe.has_value());
    double const run_y = pipe->low.y_mm - pipe->high.y_mm;
    double const start_y = pipe->high.y_mm + std::copysign(k_pipe_start_along_mm, run_y);
    for (suit::SuitType const suit : k_suits) {
        Stepper stepper{map};
        PlayerState agent = bodyAt(suit, pipe->high.x_mm, start_y,
                                   pipe->high.ride_bottom_mm + k_pipe_start_lift_mm);
        PlayerInputState const in = skiInput(k_yaw_along_ny, false);
        std::optional<Vec3<Length>> p0;
        Speed v0 = 0.0 * m / s;
        bool skiing_since_p0 = true;
        bool arrived = false;
        for (int t = 0; t < k_pipe_tick_cap; ++t) {
            agent = stepper.once(agent, in);
            if (!p0 && agent.live.body.skiing) {
                p0 = feetOf(agent);
                v0 = speedOf(agent);
            } else if (p0 && !agent.live.body.skiing) {
                skiing_since_p0 = false;
            }
            if (feetOf(agent).y <= pipe->low.y_mm * mm) {
                arrived = true;
                break;
            }
        }
        ASSERT_TRUE(arrived) << suit::name(suit) << " never reached the low end";
        ASSERT_TRUE(p0.has_value()) << suit::name(suit) << " never skied";
        EXPECT_TRUE(skiing_since_p0) << suit::name(suit);

        Vec3<Length> const p1 = feetOf(agent);
        Length const path = magnitude(p1 - *p0);
        Length const drop = p0->z - p1.z;
        double const sin_t = (drop / path).numerical_value_in(mp_units::one);
        PerMilliMeterF64 const c = suit::airDrag(suit::describe(suit));
        Speed const v_t = skiTerminalSpeed(suit, sin_t, false);
        double const decay = std::exp((-2.0 * c * path).numerical_value_in(mp_units::one));
        Speed const v_d = sqrt(v0 * v0 * decay + v_t * v_t * (1.0 - decay));
        Speed const arrival = speedOf(agent);

        EXPECT_GE(arrival, 0.90 * v_d) << suit::name(suit);
        EXPECT_LE(arrival, 1.01 * v_d) << suit::name(suit);
        EXPECT_LT(arrival, sqrt(v0 * v0 + 2.0 * k_gravity * drop)) << suit::name(suit);
    }
}

}  // namespace
}  // namespace unbound
