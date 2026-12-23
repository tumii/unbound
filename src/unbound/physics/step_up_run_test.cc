/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The step-up rule end to end through step(): every suit running onto a low box rises onto it with
// no hop and keeps its speed; a taller box stops it like a wall; a skier is not launched by either;
// an airborne body a little short of a ledge ends on it, one far short does not; a region pad is
// still a wall. Every relation is against the same suit's run on the bare floor.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/step_up.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

// Every box's near (-x) face; runs go along +x.
constexpr double k_edge_x_mm = 0.0;
constexpr std::int64_t k_run_mm_s = 8333;
constexpr std::int64_t k_ski_mm_s = 30'000;

StructurePrimitive boxOfTop(double top_mm) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = 20'000.0;
    s.half_y_mm = 5000.0;
    s.half_z_mm = top_mm / 2.0;
    s.center_x_mm = k_edge_x_mm + s.half_x_mm;
    s.center_z_mm = top_mm / 2.0;
    return s;
}

PlayerState agentAt(suit::SuitType type, double x_mm, double z_mm, std::int64_t vx_mm_s,
                    bool grounded) {
    PlayerState p;
    p.spawn.agent_id = 1;
    p.spawn.suit_type = type;
    p.live.vitals.energy = suit::describe(type).energy;
    p.live.vitals.armor = suit::describe(type).armor;
    Vec3Point<ExactLength> const feet{exactLengthFromMm(std::llround(x_mm)), 0 * mm,
                                      exactLengthFromMm(std::llround(z_mm))};
    p.live.body.position = feet;
    p.live.body.prev_position = feet;
    p.live.body.velocity = Vec3<ExactSpeed>{vx_mm_s * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    p.live.body.grounded = grounded;
    return p;
}

double xMm(PlayerState const& p) {
    return static_cast<double>(toMillimeters(p.live.body.position.x));
}
double zMm(PlayerState const& p) {
    return static_cast<double>(toMillimeters(p.live.body.position.z));
}

double asMs(ExactSpeed v) { return static_cast<double>(v.numerical_value_in(mm / s)) / 1000.0; }
// What a body on the stairs keeps of the speed it would have on the bare floor.
constexpr double k_kept_share = 0.99;

int ticksFor(double seconds) {
    return static_cast<int>(seconds * 1e9 / static_cast<double>(k_physics_tick_ns));
}

enum class Drive : std::uint8_t { k_run, k_ski, k_none };

AgentInput inputFor(Drive d) {
    PlayerInputState in;
    in.controls.view_yaw = 0;
    in.controls.move_forward = d == Drive::k_run;
    in.controls.ski_held = d == Drive::k_ski;
    return AgentInput{in};
}

struct Trace {
    PlayerState end;
    double max_z_mm = -1e18;
    ExactSpeed max_vz{};
};

Trace run(PlayerState p, Drive d, GameMap const& map, std::span<StructurePrimitive const> solids,
          double seconds) {
    Trace r;
    r.max_vz = p.live.body.velocity.z;
    AgentInput const in = inputFor(d);
    for (int t = 0; t < ticksFor(seconds); ++t) {
        TickPoint const now = tickFromNanos(k_physics_tick_ns * (t + 1));
        p = step(p, in, now, map, freeHeading(), solids).state;
        r.max_z_mm = std::max(r.max_z_mm, zMm(p));
        r.max_vz = std::max(r.max_vz, p.live.body.velocity.z);
    }
    r.end = p;
    return r;
}

constexpr double k_walk_start_mm = -6000.0;
constexpr double k_walk_s = 2.0;
constexpr double k_ski_start_mm = -8000.0;
constexpr double k_ski_s = 0.8;

std::vector<StructurePrimitive> const k_none;

TEST(StepUpRunTest, EverySuitRunningOntoALowBoxEndsOnTopWithoutAHopAndKeepsItsSpeed) {
    GameMap const map = wideFlatFloor();
    for (double const top : {100.0, k_step_height_mm}) {
        std::vector<StructurePrimitive> const solids{boxOfTop(top)};
        for (suit::SuitType const type : k_suits) {
            PlayerState const start = agentAt(type, k_walk_start_mm, 0.0, k_run_mm_s, true);
            Trace const flat = run(start, Drive::k_run, map, k_none, k_walk_s);
            Trace const boxed = run(start, Drive::k_run, map, solids, k_walk_s);
            ASSERT_GT(xMm(boxed.end), k_edge_x_mm + 2000.0)
                << "setup: must end over the box " << static_cast<int>(type) << " " << top;
            EXPECT_TRUE(boxed.end.live.body.grounded) << static_cast<int>(type) << " " << top;
            EXPECT_NEAR(top, zMm(boxed.end), k_ground_epsilon_mm)
                << static_cast<int>(type) << " " << top;
            EXPECT_LE(boxed.max_z_mm, top) << static_cast<int>(type) << " " << top;
            EXPECT_EQ(flat.end.live.body.velocity.x, boxed.end.live.body.velocity.x)
                << static_cast<int>(type) << " " << top;
        }
    }
}

TEST(StepUpRunTest, EverySuitRunningIntoATallerBoxIsStoppedAtFloorHeight) {
    GameMap const map = wideFlatFloor();
    for (double const top : {300.0, 500.0}) {
        std::vector<StructurePrimitive> const solids{boxOfTop(top)};
        for (suit::SuitType const type : k_suits) {
            PlayerState const start = agentAt(type, k_walk_start_mm, 0.0, k_run_mm_s, true);
            Trace const boxed = run(start, Drive::k_run, map, solids, k_walk_s);
            EXPECT_LE(boxed.max_z_mm, 0.0) << static_cast<int>(type) << " " << top;
            EXPECT_LT(xMm(boxed.end), k_edge_x_mm) << static_cast<int>(type) << " " << top;
        }
    }
}

TEST(StepUpRunTest, ASkierOverALowBoxRisesNoHigherThanOnTheFloorAndKeepsItsSpeed) {
    GameMap const map = wideFlatFloor();
    for (double const top : {100.0, 150.0}) {
        std::vector<StructurePrimitive> const solids{boxOfTop(top)};
        for (suit::SuitType const type : k_suits) {
            PlayerState const start = agentAt(type, k_ski_start_mm, 0.0, k_ski_mm_s, true);
            Trace const flat = run(start, Drive::k_ski, map, k_none, k_ski_s);
            Trace const boxed = run(start, Drive::k_ski, map, solids, k_ski_s);
            ASSERT_GT(xMm(boxed.end), k_edge_x_mm + 2000.0)
                << "setup: must end over the box " << static_cast<int>(type) << " " << top;
            EXPECT_LE(boxed.max_z_mm - top, flat.max_z_mm) << static_cast<int>(type) << " " << top;
            EXPECT_EQ(flat.end.live.body.velocity.x, boxed.end.live.body.velocity.x)
                << static_cast<int>(type) << " " << top;
        }
    }
}

TEST(StepUpRunTest, ASkierIntoATallerBoxIsNotLaunched) {
    GameMap const map = wideFlatFloor();
    for (double const top : {300.0, 500.0}) {
        std::vector<StructurePrimitive> const solids{boxOfTop(top)};
        for (suit::SuitType const type : k_suits) {
            PlayerState const start = agentAt(type, k_ski_start_mm, 0.0, k_ski_mm_s, true);
            Trace const flat = run(start, Drive::k_ski, map, k_none, k_ski_s);
            Trace const boxed = run(start, Drive::k_ski, map, solids, k_ski_s);
            EXPECT_LE(boxed.max_vz, flat.max_vz) << static_cast<int>(type) << " " << top;
        }
    }
}

// Feet `short_mm` below the top of a 2 m box, the hemisphere 5 mm short of its edge, drifting at
// 4 m/s toward it with no input.
PlayerState driftingShortOfLedge(suit::SuitType type, double top, double short_mm) {
    double const r = suitCapsule(type).radiusMm().numerical_value_in(mm);
    double const rise = r - short_mm;
    double const dx = std::sqrt(r * r - rise * rise) + 5.0;
    return agentAt(type, k_edge_x_mm - dx, top - short_mm, 4000, false);
}

TEST(StepUpRunTest, AnAirborneBodyALittleShortOfALedgeEndsOnIt) {
    GameMap const map = wideFlatFloor();
    double const top = 2000.0;
    std::vector<StructurePrimitive> const solids{boxOfTop(top)};
    for (double const short_mm : {50.0, 100.0}) {
        for (suit::SuitType const type : k_suits) {
            Trace const r =
                run(driftingShortOfLedge(type, top, short_mm), Drive::k_none, map, solids, 1.0);
            EXPECT_TRUE(r.end.live.body.grounded) << static_cast<int>(type) << " " << short_mm;
            EXPECT_LE(zMm(r.end), top) << static_cast<int>(type) << " " << short_mm;
            EXPECT_GE(zMm(r.end), top - 2.0) << static_cast<int>(type) << " " << short_mm;
        }
    }
}

TEST(StepUpRunTest, AnAirborneBodyFarShortOfALedgeDoesNotEndOnIt) {
    GameMap const map = wideFlatFloor();
    double const top = 2000.0;
    std::vector<StructurePrimitive> const solids{boxOfTop(top)};
    for (double const short_mm : {200.0, 300.0}) {
        for (suit::SuitType const type : k_suits) {
            Trace const r =
                run(driftingShortOfLedge(type, top, short_mm), Drive::k_none, map, solids, 1.0);
            EXPECT_LT(zMm(r.end), top - 2.0) << static_cast<int>(type) << " " << short_mm;
        }
    }
}

TEST(StepUpRunTest, ARegionPadAsHighAsTheStepHeightStillStopsAWalker) {
    GameMap map = wideFlatFloor();
    Region pad;
    pad.shape = RegionShape::k_polygon;
    pad.sign = RegionSign::k_solid;
    pad.extent = RegionExtent::k_z_span;
    pad.z_min_mm = -500.0;
    pad.z_max_mm = k_step_height_mm;
    pad.first_point = static_cast<std::uint32_t>(map.region_points.size());
    pad.point_count = 4;
    map.region_points.push_back({k_edge_x_mm, -5000.0});
    map.region_points.push_back({k_edge_x_mm + 20'000.0, -5000.0});
    map.region_points.push_back({k_edge_x_mm + 20'000.0, 5000.0});
    map.region_points.push_back({k_edge_x_mm, 5000.0});
    map.regions.push_back(pad);
    buildRegionIndex(&map);
    for (suit::SuitType const type : k_suits) {
        PlayerState const start = agentAt(type, k_walk_start_mm, 0.0, k_run_mm_s, true);
        Trace const r = run(start, Drive::k_run, map, k_none, k_walk_s);
        EXPECT_LT(xMm(r.end), k_edge_x_mm) << static_cast<int>(type);
    }
}

// --- stairs ---

constexpr double k_tread_mm = 400.0;
constexpr int k_stairs = 10;

// Ten steps of `rise`, `k_tread_mm` deep, climbing along +x from the edge at x = 0 (or along -x,
// so that a run along +x goes down them), then a landing.
std::vector<StructurePrimitive> stairs(double rise, bool up) {
    std::vector<StructurePrimitive> out;
    for (int i = 0; i < k_stairs; ++i) {
        StructurePrimitive s = boxOfTop(rise * (i + 1));
        s.center_x_mm += i * k_tread_mm;
        if (!up) s.center_x_mm = -s.center_x_mm;
        out.push_back(s);
    }
    return out;
}

TEST(StairsRunTest, UpStairsNobodyIsThrownBackAndTheSpeedStays) {
    GameMap const map = wideFlatFloor();
    for (Drive const d : {Drive::k_run, Drive::k_ski}) {
        bool const ski = d == Drive::k_ski;
        for (double const rise : {100.0, 149.0}) {
            std::vector<StructurePrimitive> const solids = stairs(rise, true);
            for (suit::SuitType const type : k_suits) {
                SCOPED_TRACE(::testing::Message() << (ski ? "ski" : "run") << ", rise " << rise
                                                  << ", suit " << static_cast<int>(type));
                PlayerState p = agentAt(type, ski ? k_ski_start_mm : k_walk_start_mm, 0.0,
                                        ski ? k_ski_mm_s : k_run_mm_s, true);
                PlayerState flat = p;
                AgentInput const in = inputFor(d);
                for (int t = 0; t < ticksFor(ski ? k_ski_s : k_walk_s); ++t) {
                    TickPoint const now = tickFromNanos(k_physics_tick_ns * (t + 1));
                    double const before = xMm(p);
                    p = step(p, in, now, map, freeHeading(), solids).state;
                    flat = step(flat, in, now, map, freeHeading(), k_none).state;
                    ASSERT_GT(xMm(p), before) << "tick " << t;
                    ASSERT_GE(asMs(p.live.body.velocity.x),
                              k_kept_share * asMs(flat.live.body.velocity.x))
                        << "tick " << t;
                }
                EXPECT_GT(xMm(p), k_stairs * k_tread_mm) << "setup: must pass the last step";
                EXPECT_GE(zMm(p), k_stairs * rise - k_ground_epsilon_mm);
            }
        }
    }
}

TEST(StairsRunTest, DownStairsEveryBodyComesToTheFloorAndNobodyHangsWhereItStops) {
    GameMap const map = wideFlatFloor();
    for (double const rise : {100.0, 149.0}) {
        std::vector<StructurePrimitive> const solids = stairs(rise, false);
        for (std::int64_t const speed : {k_run_mm_s, k_ski_mm_s}) {
            Drive const d = speed == k_ski_mm_s ? Drive::k_ski : Drive::k_run;
            for (suit::SuitType const type : k_suits) {
                SCOPED_TRACE(::testing::Message() << speed << " mm/s, rise " << rise << ", suit "
                                                  << static_cast<int>(type));
                PlayerState const top =
                    agentAt(type, -k_stairs * k_tread_mm - 1500.0, k_stairs * rise, speed, true);
                // Let go after this long, and given time to come to rest.
                for (double const driven_s : {0.1, 0.2, 0.3, 0.45, 0.6}) {
                    PlayerState const let_go = run(top, d, map, solids, driven_s).end;
                    PlayerState const end = run(let_go, Drive::k_none, map, solids, 3.0).end;
                    EXPECT_TRUE(end.live.body.grounded) << "driven for " << driven_s << " s";
                    EXPECT_LE(std::abs(asMs(end.live.body.velocity.z)), 0.1) << driven_s;
                    if (xMm(end) > 1000.0) EXPECT_LE(zMm(end), k_ground_epsilon_mm) << driven_s;
                }
            }
        }
    }
}

// Every tick's presentation step_rise of a run through step().
std::vector<MilliMeterF64> stepRises(PlayerState p, Drive d, GameMap const& map,
                                     std::span<StructurePrimitive const> solids, double seconds) {
    std::vector<MilliMeterF64> rises;
    AgentInput const in = inputFor(d);
    for (int t = 0; t < ticksFor(seconds); ++t) {
        TickPoint const now = tickFromNanos(k_physics_tick_ns * (t + 1));
        AgentStep const out = step(p, in, now, map, freeHeading(), solids);
        rises.push_back(out.presentation.step_rise);
        p = out.state;
    }
    return rises;
}

TEST(StepRiseTest, IsZeroEveryTickOnAFlatFloor) {
    GameMap const map = wideFlatFloor();
    for (suit::SuitType const type : k_suits) {
        for (Drive const d : {Drive::k_run, Drive::k_ski, Drive::k_none}) {
            PlayerState const start = agentAt(type, k_walk_start_mm, 0.0, k_run_mm_s, true);
            std::vector<MilliMeterF64> const rises = stepRises(start, d, map, k_none, k_walk_s);
            for (std::size_t i = 0; i < rises.size(); ++i) {
                EXPECT_EQ(0.0 * mm, rises[i]) << static_cast<int>(type) << " tick " << i;
            }
        }
    }
}

TEST(StepRiseTest, EverySuitRunningOntoAStepBoxRisesByAboutTheBoxTop) {
    GameMap const map = wideFlatFloor();
    double const top = k_step_height_mm;
    std::vector<StructurePrimitive> const solids{boxOfTop(top)};
    for (suit::SuitType const type : k_suits) {
        PlayerState const start = agentAt(type, k_walk_start_mm, 0.0, k_run_mm_s, true);
        std::vector<MilliMeterF64> const rises =
            stepRises(start, Drive::k_run, map, solids, k_walk_s);
        MilliMeterF64 sum = 0.0 * mm;
        int lifted_ticks = 0;
        for (MilliMeterF64 const r : rises) {
            EXPECT_GE(r, 0.0 * mm) << static_cast<int>(type);
            sum += r;
            if (r > 0.0 * mm) ++lifted_ticks;
        }
        EXPECT_GE(lifted_ticks, 1) << static_cast<int>(type);
        // The lifts carry the body up to the box top within the grounded tolerance: step_lift
        // excludes the ground clamp (body_contacts.hpp), which may settle the last of it.
        EXPECT_GE(sum, (top - k_ground_epsilon_mm) * mm) << static_cast<int>(type);
        EXPECT_LE(sum, (top + 2.0 * lifted_ticks) * mm) << static_cast<int>(type);
    }
}

// The pose one tick before a live run first reports a step rise; a spawn hold on that same pose
// reports none (physics_world.hpp AgentStep: a held body's step_rise is 0).
TEST(StepRiseTest, ASpawnHeldBodyReportsNoRiseWhereALiveOneIsLifted) {
    GameMap const map = wideFlatFloor();
    std::vector<StructurePrimitive> const solids{boxOfTop(k_step_height_mm)};
    AgentInput const in = inputFor(Drive::k_run);
    for (suit::SuitType const type : k_suits) {
        PlayerState p = agentAt(type, k_walk_start_mm, 0.0, k_run_mm_s, true);
        bool found = false;
        for (int t = 0; t < ticksFor(k_walk_s) && !found; ++t) {
            TickPoint const now = tickFromNanos(k_physics_tick_ns * (t + 1));
            AgentStep const live = step(p, in, now, map, freeHeading(), solids);
            if (live.presentation.step_rise > 0.0 * mm) {
                found = true;
                PlayerState held = p;
                held.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
                AgentStep const out = step(held, in, now, map, freeHeading(), solids);
                EXPECT_EQ(0.0 * mm, out.presentation.step_rise) << static_cast<int>(type);
            }
            p = live.state;
        }
        EXPECT_TRUE(found) << "setup: the live run must step onto the box "
                           << static_cast<int>(type);
    }
}

}  // namespace
}  // namespace unbound
