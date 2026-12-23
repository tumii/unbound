/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/physics/body_contacts.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/physics/step_up.hpp"
#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/physics/touched_solids.hpp"
#include "src/unbound/physics/volume_contact.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The path of an agent through one tick (resolveBodyContacts step (4)): it stops at the first solid
// on its way, slides on along what it meets, climbs step edges, and does not end inside a solid.
// The terrain lies far below, so every contact is with a structure.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

using V = Vec3<double>;
using Solids = std::vector<StructurePrimitive>;

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};
constexpr KilogramF64 k_mass = 100.0 * kg;
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr double k_tick_s = k_physics_tick.numerical_value_in(s);
// About one tick of gravity: what presses a resting body onto its floor.
constexpr double k_press_ms = 0.1;
// The clearance a body is swept at bounds what its place and its depth may be off.
constexpr double k_tol_mm = k_sweep_clearance_mm;
constexpr double k_near_mm = 0.01;
constexpr double k_speed_tol_ms = 1e-6;

double rMm(Capsule const& c) { return c.radiusMm().numerical_value_in(mm); }
double hMm(Capsule const& c) { return c.heightMm().numerical_value_in(mm); }
double wayMm(double v_ms) { return v_ms * k_tick_s * 1000.0; }

Vec3<Length> lengths(V v) { return {v.x * mm, v.y * mm, v.z * mm}; }
Vec3<Speed> speeds(V v) { return {v.x * m / s, v.y * m / s, v.z * m / s}; }
V inMm(Vec3<Length> const& p) {
    return {p.x.numerical_value_in(mm), p.y.numerical_value_in(mm), p.z.numerical_value_in(mm)};
}
V inMs(Vec3<Speed> const& v) {
    return {v.x.numerical_value_in(m / s), v.y.numerical_value_in(m / s),
            v.z.numerical_value_in(m / s)};
}

// 160 m x 160 m of terrain 50 m below the origin.
GameMap const& farFloor() {
    static GameMap const k_map = [] {
        constexpr std::uint32_t k_n = 9;
        constexpr double k_cell = 20'000.0;
        GameMap far;
        map_fixtures_detail::initExtent(&far, k_n, k_n, k_cell);
        far.layers.push_back(map_fixtures_detail::buildLayer(
            k_n, k_n, k_cell, [](double, double) { return -50'000.0; }));
        buildRegionIndex(&far);
        return far;
    }();
    return k_map;
}

struct End {
    V feet;
    V velocity;
    double lift_mm = 0.0;
    BodyContacts raw;
};

End moveIn(GameMap const& map, SolidSet const& solids, Capsule const& c, V feet, V velocity,
           MovementConstraint const& constraint) {
    Vec3<Length> const start = lengths(feet);
    std::optional<FaceId> const face =
        classifyVolumeContact(map, FootprintDisc{start.x.in(mm), start.y.in(mm), c.radiusMm()},
                              start.z.in(mm))
            .face;
    BodyContacts const r =
        resolveBodyContacts(start, speeds(velocity), c, k_mass, face, tickFromNanos(10'000'000),
                            map, constraint, solids, {});
    return {inMm(r.feet), inMs(r.velocity), r.step_lift.numerical_value_in(mm), r};
}

End move(SolidSet const& solids, Capsule const& c, V feet, V velocity,
         MovementConstraint const& constraint = freeHeading()) {
    return moveIn(farFloor(), solids, c, feet, velocity, constraint);
}

// How deep the capsule stands in the solid it is deepest in.
double depthMm(SolidSet const& solids, Capsule const& c, V feet) {
    double deepest = 0.0;
    for (SurfaceContact const& contact :
         queryStructureContacts(solids, lengths(feet + V{0.0, 0.0, rMm(c)}),
                                lengths(feet + V{0.0, 0.0, hMm(c) - rMm(c)}), c.radiusMm())) {
        deepest = std::max(deepest, contact.penetration.numerical_value_in(mm));
    }
    return deepest;
}

std::string text(V v) {
    return "(" + std::to_string(v.x) + ", " + std::to_string(v.y) + ", " + std::to_string(v.z) +
           ")";
}

std::string trace(std::string const& what, suit::SuitType t, V velocity) {
    return what + ", suit " + std::to_string(static_cast<int>(t)) + ", velocity " + text(velocity);
}

// --- the solids ----------------------------------------------------------------------------------

StructurePrimitive box(V low, V high) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = (low.x + high.x) / 2.0;
    s.center_y_mm = (low.y + high.y) / 2.0;
    s.center_z_mm = (low.z + high.z) / 2.0;
    s.half_x_mm = (high.x - low.x) / 2.0;
    s.half_y_mm = (high.y - low.y) / 2.0;
    s.half_z_mm = (high.z - low.z) / 2.0;
    return s;
}

// A floor of 40 m x 40 m with its top at z = 0.
StructurePrimitive levelFloor() { return box({-20e3, -20e3, -1000.0}, {20e3, 20e3, 0.0}); }

// A block of 60 m x 60 m x 10 m, one large face of which passes through `at` with the outward
// normal `normal`.
StructurePrimitive faceThrough(V at, V normal) {
    constexpr double k_half_z = 5000.0;
    V const n = normalized(normal);
    V const centre = at - n * k_half_z;
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = centre.x;
    s.center_y_mm = centre.y;
    s.center_z_mm = centre.z;
    s.half_x_mm = 30e3;
    s.half_y_mm = 30e3;
    s.half_z_mm = k_half_z;
    // Pitch leans local +z toward local +x, yaw turns that to the normal's plan direction.
    s.pitch_rad = std::acos(std::clamp(n.z, -1.0, 1.0));
    s.yaw_rad = std::atan2(n.y, n.x);
    // A normal that points down is the underside's.
    if (s.pitch_rad > std::numbers::pi / 2.0) s.pitch_rad -= std::numbers::pi;
    return s;
}

// A closed pipe along y whose axis passes through (0, 0, axis_z).
StructurePrimitive pipe(double axis_z, double ride, bool inside) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_z_mm = axis_z;
    s.radius_mm = ride;
    s.arc_concave = inside;
    s.sweep_rad = 2.0 * std::numbers::pi;
    s.length_mm = 40e3;
    return s;
}

// Half a ring of a closed tube about the z axis; its top runs through (`bend`, 0, 0) along y.
StructurePrimitive bentTube(double bend, double ride) {
    StructurePrimitive s;
    s.kind = StructureKind::k_bend;
    s.center_z_mm = -ride;
    s.radius_mm = ride;
    s.arc_concave = false;
    s.sweep_rad = 2.0 * std::numbers::pi;
    s.bend_radius_mm = bend;
    s.yaw_rad = -std::numbers::pi / 2.0;
    s.bend_rad = std::numbers::pi;
    return s;
}

// The x at which the lower hemisphere of a body with its feet at `feet_z` meets the edge
// (0, `top`) of a step on its +x side.
double edgeTouchX(Capsule const& c, double top, double feet_z) {
    double const rise = feet_z + rMm(c) - top;
    return -std::sqrt(rMm(c) * rMm(c) - rise * rise);
}

// --- a wall across the way -----------------------------------------------------------------------

struct Ride {
    char const* name;
    StructurePrimitive solid;
    double x;  // where the body rests on it with its feet at z = 0, moving along +y
};

std::vector<Ride> rides(Capsule const& c) {
    return {{"top of a pipe", pipe(-2000.0, 2000.0, false), 0.0},
            {"top of a bend", bentTube(20e3, 2000.0), 20e3},
            {"bottom inside a pipe", pipe(6000.0, 6000.0, true), 0.0},
            {"side on a flat wall", box({rMm(c), -20e3, -3000.0}, {rMm(c) + 500.0, 20e3, 6000.0}),
             0.0}};
}

TEST(AgentPathTest, ABodyThatTouchesASurfaceStopsAtAThinWallAcrossItsWay) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (Ride const& ride : rides(c)) {
            for (double const speed : {5.0, 10.0, 20.0, 40.0, 60.0, 80.0, 100.0}) {
                for (double const share : {0.1, 0.5, 0.9}) {
                    for (double const press : {0.0, k_press_ms}) {
                        V const v{0.0, speed, -press};
                        SCOPED_TRACE(trace(ride.name, t, v) + ", wall at " + std::to_string(share));
                        double const near = rMm(c) + share * wayMm(speed);
                        Solids const solids{ride.solid,
                                            box({ride.x - 1500.0, near, -1000.0},
                                                {ride.x + 1500.0, near + 50.0, 4000.0})};
                        End const end = move(solids, c, {ride.x, 0.0, 0.0}, v);
                        EXPECT_LE(end.feet.y + rMm(c), near + k_near_mm);
                        EXPECT_GE(end.feet.y + rMm(c), near - k_tol_mm) << "it gets to the wall";
                        EXPECT_LE(end.velocity.y, k_speed_tol_ms);
                    }
                }
            }
        }
    }
}

// --- joints --------------------------------------------------------------------------------------

struct Joints {
    char const* name;
    bool floor;
    bool wall;
};

// Cuts from y = -2 m to y = 60 m into pieces of 310 to 900 mm.
std::vector<double> cuts(std::size_t first) {
    constexpr double k_lengths[] = {500.0, 310.0, 900.0, 420.0, 350.0, 610.0};
    std::vector<double> out{-2000.0};
    for (std::size_t i = first; out.back() < 60e3; ++i) {
        out.push_back(out.back() + k_lengths[i % 6]);
    }
    return out;
}

// Flush blocks along y under and beside a body whose axis is at x = 0. Every other floor block
// stands `offset` proud, and the blocks differ in depth, so their centres do too.
Solids joints(Joints const& j, double radius, double offset) {
    Solids out;
    std::vector<double> const under = cuts(0);
    std::vector<double> const beside = cuts(2);
    for (std::size_t i = 0; j.floor && i + 1 < under.size(); ++i) {
        double const top = i % 2 == 1 ? offset : 0.0;
        out.push_back(box({-2000.0 - 90.0 * static_cast<double>(i % 3), under[i],
                           -400.0 - 150.0 * static_cast<double>(i % 4)},
                          {2500.0, under[i + 1], top}));
    }
    for (std::size_t i = 0; j.wall && i + 1 < beside.size(); ++i) {
        double const back = radius + 300.0 + 120.0 * static_cast<double>(i % 4);
        out.push_back(box({radius, beside[i], -700.0 + 100.0 * static_cast<double>(i % 3)},
                          {back, beside[i + 1], 4000.0}));
    }
    return out;
}

// Forty ticks along the joints for every suit, pressed against the faces, each from the whole
// millimetres agents stand on.
template <typename Check>
void runAlongJoints(Check const& check) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (Joints const& j : {Joints{"floor", true, false}, Joints{"wall", false, true},
                                Joints{"corner", true, true}}) {
            for (double const offset : {0.0, 0.3, 0.7}) {
                Solids const solids = joints(j, rMm(c), offset);
                for (double const speed : {5.0, 30.0, 60.0, 75.0, 90.0}) {
                    V const v{j.wall ? 0.5 : 0.0, speed, j.floor ? -k_press_ms : 0.0};
                    SCOPED_TRACE(trace(j.name, t, v) + ", offset " + std::to_string(offset));
                    V feet{0.0, 0.0, 0.0};
                    for (int tick = 0; tick < 40; ++tick) {
                        SCOPED_TRACE("from " + text(feet));
                        End const end = move(solids, c, feet, v);
                        check(feet, v, end);
                        feet = {std::round(end.feet.x), std::round(end.feet.y),
                                std::round(end.feet.z)};
                    }
                }
            }
        }
    }
}

TEST(AgentPathTest, AlongFlushJointsTheWholeWayIsKept) {
    runAlongJoints([](V start, V v, End const& end) {
        EXPECT_NEAR(end.feet.y - start.y, wayMm(v.y), k_tol_mm);
        EXPECT_LE(std::abs(end.feet.x), 2.0 * k_tol_mm);
        EXPECT_LE(std::abs(end.feet.z), 2.0 * k_tol_mm);
    });
}

constexpr double k_kick_ms = 0.2;

TEST(AgentPathTest, AlongFlushJointsNoSpeedAwayFromTheFacesAppears) {
    runAlongJoints([](V, V, End const& end) {
        EXPECT_GE(end.velocity.x, -k_kick_ms);
        EXPECT_LE(end.velocity.z, k_kick_ms);
    });
}

// Flush blocks beside a body at the origin, their faces at x = `face`, with joints at `at`.
Solids wallWithJoints(double face, std::vector<double> const& at) {
    Solids out;
    double from = -9000.0;
    for (std::size_t i = 0; i <= at.size(); ++i) {
        double const to = i < at.size() ? at[i] : 9000.0;
        out.push_back(
            box({face, from, -1000.0}, {face + 400.0 + 90.0 * static_cast<double>(i), to, 4000.0}));
        from = to;
    }
    return out;
}

// Joints from `first` to `last` with blocks of 200 to 520 mm between them; one block when there is
// no room for two.
std::vector<double> jointsBetween(double first, double last) {
    std::vector<double> at{first};
    for (double length = 200.0; last - at.back() - length >= 200.0;) {
        at.push_back(at.back() + length);
        length = length > 300.0 ? 200.0 : length + 60.0;
    }
    at.push_back(last);
    return at;
}

TEST(AgentPathTest, InsideAFlushWallJointsAtBothEndsOfTheWayNeitherKickNorStop) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const inside : {0.2, 0.5, 0.9}) {
            for (double const speed : {5.0, 15.0, 35.0, 60.0, 90.0}) {
                double const way = wayMm(speed);
                for (double const behind : {1.0, 6.0, 17.0, 28.0, 43.0}) {
                    for (double const ahead : {1.0, 4.0, 9.0, 16.0, 25.0, 33.0, 60.0}) {
                        Solids const solids =
                            wallWithJoints(rMm(c) - inside, jointsBetween(-behind, way + ahead));
                        for (double const into : {0.0, 0.5, 2.0}) {
                            V const v{into, speed, 0.0};
                            SCOPED_TRACE(trace("wall", t, v) + ", " + std::to_string(inside) +
                                         " inside, joints " + std::to_string(behind) +
                                         " behind and " + std::to_string(ahead) + " ahead");
                            End const end = move(solids, c, {}, v);
                            EXPECT_GE(end.velocity.x, -k_kick_ms);
                            EXPECT_NEAR(end.velocity.y, speed, k_kick_ms);
                            EXPECT_GE(end.feet.y, way - k_tol_mm);
                            // Pressed off an edge just behind it the body gains a little.
                            EXPECT_LE(end.feet.y, way + 2.0 * k_tol_mm);
                            EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                        }
                    }
                }
            }
        }
    }
}

// --- grazed and met ------------------------------------------------------------------------------

TEST(AgentPathTest, ABlockGrazedAtTheEndMovesTheBodyAndLeavesItsVelocity) {
    constexpr double k_inside_mm = 0.5;
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const speed : {10.0, 30.0, 90.0}) {
            for (double const ahead : {2.0, 8.0, 14.0}) {
                V const v{0.0, speed, 0.0};
                SCOPED_TRACE(trace("wall", t, v) + ", " + std::to_string(ahead) + " ahead");
                Solids const solids = wallWithJoints(rMm(c) - k_inside_mm, {wayMm(speed) + ahead});
                // At the end of the way the body overlaps the next block's edge.
                ASSERT_GT(depthMm(Solids{solids[1]}, c, {0.0, wayMm(speed), 0.0}), 0.0) << "setup";
                ASSERT_EQ(depthMm(Solids{solids[1]}, c, {}), 0.0) << "setup";
                End const end = move(solids, c, {}, v);
                EXPECT_LE(depthMm(solids, c, end.feet), k_near_mm) << "moved out of both";
                EXPECT_LT(end.feet.x, 0.0);
                EXPECT_NEAR(magnitude(end.velocity - v), 0.0, k_speed_tol_ms);
                EXPECT_QUANTITY_NEAR(0.0 * m / s, end.raw.removed_normal_speed, 1e-6 * m / s);
                EXPECT_EQ(end.raw.impact_demand, 0.0);
            }
        }
    }
}

TEST(AgentPathTest, ABlockTheBodyRunsIntoTakesTheSpeedIntoItHoweverLittleItOverlaps) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const inside : {0.5, 3.0, 50.0}) {
            for (double const speed : {10.0, 30.0, 90.0}) {
                V const v{0.0, speed, 0.0};
                SCOPED_TRACE(trace("edge", t, v) + ", " + std::to_string(inside) + " inside");
                // No wall leads to this block: its edge stands in the way.
                double const face = rMm(c) - inside;
                double const lean = std::sqrt(rMm(c) * rMm(c) - face * face);
                double const edge = lean + 0.5 * wayMm(speed);
                Solids const solids{box({face, edge, -1000.0}, {face + 500.0, 9000.0, 4000.0})};
                V const n{-face / rMm(c), -lean / rMm(c), 0.0};
                End const end = move(solids, c, {}, v);
                EXPECT_GE(dot(end.velocity, n), -k_kick_ms);
                EXPECT_QUANTITY_NEAR(-dot(v, n) * m / s, end.raw.removed_normal_speed,
                                     k_kick_ms * m / s);
                EXPECT_LT(end.velocity.x, 0.0);
                EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
            }
        }
        // Head-on: it ends at the wall, only touching it, and has lost the speed.
        Solids const wall{box({-3000.0, rMm(c) + 50.0, -1000.0}, {3000.0, 9000.0, 4000.0})};
        End const end = move(wall, c, {}, {0.0, 30.0, 0.0});
        EXPECT_LE(end.velocity.y, k_speed_tol_ms);
        EXPECT_QUANTITY_NEAR(30.0 * m / s, end.raw.removed_normal_speed, 1e-6 * m / s);
    }
}

// --- two faces that lean -------------------------------------------------------------------------

TEST(AgentPathTest, FallingIntoAValleyTheBodyKeepsItsWayAlongIt) {
    V const left = normalized(V{0.86, 0.0, 0.5});
    V const right = normalized(V{-0.86, 0.0, 0.5});
    Solids const solids{faceThrough({}, left), faceThrough({}, right)};
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        // The lower hemisphere's centre is r / n.z over the valley's line when it touches both.
        double const seat = rMm(c) / left.z - rMm(c);
        for (double const above : {0.0, 5.0, 60.0, 200.0}) {
            for (double const sideways : {0.0, 3.0, -3.0}) {
                for (double const along : {5.0, 20.0, 60.0}) {
                    for (double const fall : {1.0, 8.0, 30.0}) {
                        V const v{sideways, along, -fall};
                        SCOPED_TRACE(trace("valley", t, v) + ", from " + std::to_string(above) +
                                     " over it");
                        End const end = move(solids, c, {0.0, 0.0, seat + above}, v);
                        EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                        EXPECT_NEAR(end.feet.y, wayMm(along), k_tol_mm);
                        EXPECT_NEAR(end.velocity.y, along, k_speed_tol_ms);
                        EXPECT_GE(end.feet.z, seat - 2.0 * k_tol_mm) << "it stays over the line";
                    }
                }
            }
        }
    }
}

TEST(AgentPathTest, DownASlopeOntoALevelFloorTheBodyEndsInNeither) {
    for (double const deg : {25.0, 45.0, 65.0}) {
        V const n{std::sin(deg * k_deg), 0.0, std::cos(deg * k_deg)};
        V const down{n.z, 0.0, -n.x};
        Solids const solids{faceThrough({}, n), levelFloor()};
        for (suit::SuitType const t : k_suits) {
            Capsule const c = suitCapsule(t);
            // In the foot of the slope the lower hemisphere touches both faces.
            V const foot{rMm(c) * std::tan(deg * k_deg / 2.0), 0.0, 0.0};
            for (double const speed : {5.0, 20.0, 60.0}) {
                for (double const share : {0.0, 0.3, 0.8}) {
                    V const v = down * speed - n * k_press_ms;
                    SCOPED_TRACE(trace("slope of " + std::to_string(deg), t, v) + ", floor at " +
                                 std::to_string(share));
                    V const start = foot - down * (share * wayMm(speed));
                    End const end = move(solids, c, start, v);
                    EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                    EXPECT_NEAR(end.feet.z, 0.0, k_tol_mm);
                    EXPECT_GE(end.feet.x,
                              foot.x + (1.0 - share) * wayMm(speed) * n.z - 2.0 * k_tol_mm)
                        << "it goes on along the floor in the same tick";
                }
            }
        }
    }
}

TEST(AgentPathTest, UnderACeilingThatMeetsTheFloorTheBodyEndsInNeither) {
    for (double const deg : {15.0, 35.0, 60.0}) {
        V const n{-std::sin(deg * k_deg), 0.0, -std::cos(deg * k_deg)};
        for (suit::SuitType const t : k_suits) {
            Capsule const c = suitCapsule(t);
            // On the floor at x = 0 the head touches the ceiling.
            V const touch = V{0.0, 0.0, hMm(c) - rMm(c)} - n * rMm(c);
            Solids const solids{levelFloor(), faceThrough(touch, n)};
            ASSERT_LE(depthMm(solids, c, {-1.0, 0.0, 0.0}), k_near_mm) << "setup";
            ASSERT_GT(depthMm(solids, c, {50.0, 0.0, 0.0}), 5.0) << "setup";
            for (double const speed : {5.0, 20.0, 60.0}) {
                for (double const share : {0.0, 0.5, 0.9}) {
                    for (double const across : {0.0, 10.0}) {
                        V const v{speed, across, -k_press_ms};
                        SCOPED_TRACE(trace("ceiling of " + std::to_string(deg), t, v) +
                                     ", reached at " + std::to_string(share));
                        End const end = move(solids, c, {-share * wayMm(speed), 0.0, 0.0}, v);
                        EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                        EXPECT_NEAR(end.feet.y, wayMm(across), k_tol_mm) << "it goes on along both";
                    }
                }
            }
        }
    }
}

// --- one hit in the middle of a tick -------------------------------------------------------------

TEST(AgentPathTest, AnObliqueHitGoesOnAlongTheWallAndCountsItsSpeedOnce) {
    double const safe = k_contact_safe_speed.numerical_value_in(m / s);
    Solids const solids{box({0.0, -20e3, -3000.0}, {500.0, 20e3, 6000.0})};
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const into : {3.0, safe + 5.0, safe + 40.0}) {
            for (double const along : {0.0, 5.0, 40.0}) {
                for (double const share : {0.0, 0.4, 0.9}) {
                    V const v{into, along, 0.0};
                    SCOPED_TRACE(trace("wall", t, v) + ", hit at " + std::to_string(share));
                    End const end = move(solids, c, {-rMm(c) - share * wayMm(into), 0.0, 0.0}, v);
                    EXPECT_NEAR(end.feet.x, -rMm(c), k_near_mm) << "at the wall";
                    EXPECT_NEAR(end.feet.y, wayMm(along), k_near_mm) << "the whole way along it";
                    EXPECT_NEAR(end.velocity.y, along, k_speed_tol_ms);
                    EXPECT_LE(end.velocity.x, k_speed_tol_ms);
                    EXPECT_QUANTITY_NEAR(into * m / s, end.raw.removed_normal_speed, 1e-6 * m / s);
                    double const demand =
                        contactHitpoints(k_mass, k_impact_bounce_fraction, into * m / s);
                    EXPECT_NEAR(end.raw.impact_demand, demand, demand * 1e-6);
                }
            }
        }
    }
}

// --- steps ---------------------------------------------------------------------------------------

// A step 9 m deep on the level floor, its edge at x = 0.
StructurePrimitive stepTo(double top) { return box({0.0, -3000.0, 0.0}, {9000.0, 3000.0, top}); }

// The edge of a step without a floor before it: a block whose top is at z = 0.
StructurePrimitive ledge() { return box({0.0, -3000.0, -3000.0}, {9000.0, 3000.0, 0.0}); }

// The feet's height when the body rests on the ledge with its axis at `x`: on the top, or, a little
// before it, on the edge.
double restZ(Capsule const& c, double x) {
    return x >= 0.0 ? 0.0 : std::sqrt(rMm(c) * rMm(c) - x * x) - rMm(c);
}

TEST(AgentPathTest, AStepTouchedAtTheStartOrMetLaterIsClimbedAtFullSpeed) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const top : {10.0, 100.0, k_step_height_mm - 1.0}) {
            Solids const solids{levelFloor(), stepTo(top)};
            for (double const speed : {8.0, 30.0, 60.0}) {
                for (double const share : {0.0, 0.3, 0.8}) {
                    V const v{speed, 2.0, -k_press_ms};
                    SCOPED_TRACE(trace("step", t, v) + ", top " + std::to_string(top) + ", at " +
                                 std::to_string(share));
                    double const x = edgeTouchX(c, top, 0.0) - share * wayMm(speed);
                    End const end = move(solids, c, {x, 0.0, 0.0}, v);
                    EXPECT_GT(end.lift_mm, 0.0);
                    EXPECT_NEAR(end.feet.x - x, wayMm(speed), k_tol_mm);
                    EXPECT_NEAR(end.velocity.x, speed, k_speed_tol_ms);
                    EXPECT_NEAR(end.velocity.y, 2.0, k_speed_tol_ms);
                    EXPECT_LE(end.feet.z, top + k_tol_mm);
                    EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                }
            }
        }
    }
}

TEST(AgentPathTest, AStepWithoutHeadroomOrTooHighIsAWall) {
    struct Case {
        char const* name;
        double top;
        bool ceiling;
    };
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (Case const& k :
             {Case{"no headroom", 100.0, true}, Case{"too high", k_step_height_mm + 1.0, false}}) {
            Solids solids{levelFloor(), stepTo(k.top)};
            if (k.ceiling) {
                double const under = hMm(c) + k.top / 2.0;
                solids.push_back(box({-9000.0, -3000.0, under}, {9000.0, 3000.0, under + 500.0}));
            }
            for (double const speed : {8.0, 30.0, 60.0}) {
                for (double const share : {0.0, 0.3, 0.8}) {
                    V const v{speed, 2.0, -k_press_ms};
                    SCOPED_TRACE(trace(k.name, t, v) + ", at " + std::to_string(share));
                    double const touch = edgeTouchX(c, k.top, 0.0);
                    End const end = move(solids, c, {touch - share * wayMm(speed), 0.0, 0.0}, v);
                    EXPECT_EQ(end.lift_mm, 0.0);
                    EXPECT_LE(end.velocity.x, k_speed_tol_ms);
                    EXPECT_LE(end.feet.x, touch + k_tol_mm);
                    EXPECT_NEAR(end.feet.y, wayMm(2.0), k_tol_mm) << "it slides on along the edge";
                    EXPECT_NEAR(end.feet.z, 0.0, k_tol_mm);
                    EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                }
            }
        }
    }
}

TEST(AgentPathTest, SinkingOntoAStepEdgeTheBodyEndsOnTheTopWithItsSpeedAndNoFall) {
    Solids const solids{ledge()};
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const below : {10.0, 40.0, 100.0, 145.0}) {
            for (double const speed : {8.0, 20.0, 60.0}) {
                for (double const sink : {2.0, 10.0, 25.0}) {
                    for (double const share : {0.0, 0.4, 0.9}) {
                        V const v{speed, 0.0, -sink};
                        SCOPED_TRACE(trace("sinking", t, v) + ", edge " + std::to_string(below) +
                                     " above the feet, met at " + std::to_string(share));
                        V const touch{edgeTouchX(c, 0.0, -below), 0.0, -below};
                        V const start = touch - v * (share * wayMm(1.0));
                        End const end = move(solids, c, start, v);
                        EXPECT_GE(end.feet.z, restZ(c, end.feet.x) - k_tol_mm) << "on the step";
                        EXPECT_LE(end.feet.z, k_tol_mm);
                        EXPECT_NEAR(end.feet.x - start.x, wayMm(speed), k_tol_mm);
                        EXPECT_NEAR(end.velocity.x, speed, k_speed_tol_ms);
                        EXPECT_GE(end.velocity.z, 0.0) << "no fall left";
                        EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                    }
                }
            }
        }
    }
}

// `count` steps on the level floor, each `k_flight_rise_mm` high and `tread` deep, the first edge
// at x = 0.
constexpr double k_flight_rise_mm = 100.0;
Solids flight(int count, double tread) {
    Solids out{levelFloor()};
    for (int i = 0; i < count; ++i) {
        out.push_back(box({i * tread, -3000.0, 0.0}, {9000.0, 3000.0, (i + 1) * k_flight_rise_mm}));
    }
    return out;
}

TEST(AgentPathTest, TwoAndThreeStepsInOneTickAreClimbedAndTheWholeWayIsKept) {
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (int const steps : {2, 3}) {
            for (double const tread : {200.0, 300.0, 400.0}) {
                Solids const solids = flight(steps, tread);
                // From the first edge or a little before it to somewhere past the last one.
                for (double const before : {0.0, 20.0}) {
                    for (double const past : {50.0, 200.0}) {
                        double const x = edgeTouchX(c, k_flight_rise_mm, 0.0) - before;
                        double const speed = ((steps - 1) * tread + past - x) / wayMm(1.0);
                        V const v{speed, 0.0, -k_press_ms};
                        SCOPED_TRACE(trace(std::to_string(steps) + " steps", t, v) + ", tread " +
                                     std::to_string(tread) + ", from " + std::to_string(before) +
                                     " before");
                        End const end = move(solids, c, {x, 0.0, 0.0}, v);
                        EXPECT_NEAR(end.feet.z, steps * k_flight_rise_mm, k_tol_mm);
                        EXPECT_NEAR(end.lift_mm, steps * k_flight_rise_mm, k_tol_mm);
                        EXPECT_NEAR(end.feet.x - x, wayMm(speed), k_tol_mm);
                        EXPECT_NEAR(end.velocity.x, speed, k_speed_tol_ms);
                        EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                    }
                }
            }
        }
    }
}

TEST(AgentPathTest, AStepTooManyForOneTickHoldsTheBodyAtItsEdgeWithItsSpeed) {
    // The edge is met by a body swept a little higher than it stands.
    constexpr double k_edge_tol_mm = 3.0 * k_sweep_clearance_mm;
    struct Case {
        char const* name;
        int climbed;
        double height;  // of the feet over the floor at the start
        double sink;
    };
    // Three steps met on the way are climbed, one less when the floor is met before them.
    for (Case const& k : {Case{"on the floor", 3, 0.0, k_press_ms}, Case{"landing", 2, 5.0, 2.0}}) {
        for (suit::SuitType const t : k_suits) {
            Capsule const c = suitCapsule(t);
            for (double const tread : {300.0, 400.0}) {
                Solids const solids = flight(k.climbed + 1, tread);
                double const x = edgeTouchX(c, k_flight_rise_mm, 0.0) - 500.0;
                double const speed = (k.climbed * tread + 100.0 - x) / wayMm(1.0);
                V const v{speed, 0.0, -k.sink};
                SCOPED_TRACE(trace(k.name, t, v) + ", tread " + std::to_string(tread));
                End const end = move(solids, c, {x, 0.0, k.height}, v);
                EXPECT_NEAR(end.lift_mm, k.climbed * k_flight_rise_mm, k_tol_mm);
                EXPECT_NEAR(end.feet.z, k.climbed * k_flight_rise_mm, k_tol_mm);
                EXPECT_NEAR(end.feet.x, k.climbed * tread + edgeTouchX(c, k_flight_rise_mm, 0.0),
                            k_edge_tol_mm);
                EXPECT_NEAR(end.velocity.x, speed, k_speed_tol_ms);
                EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                End const next = move(solids, c, end.feet, v);
                EXPECT_NEAR(next.feet.z, (k.climbed + 1) * k_flight_rise_mm, k_tol_mm)
                    << "it climbs on in the next tick";
                EXPECT_NEAR(next.feet.x - end.feet.x, wayMm(speed), k_tol_mm);
            }
        }
    }
}

TEST(AgentPathTest, FallingAtATouchedStepEdgeTheBodyEndsInNoSolid) {
    Solids const solids{ledge()};
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        for (double const below : {0.0, 5.0, 60.0, 145.0}) {
            for (double const fall : {1.0, 5.0, 15.0, 30.0, 60.0}) {
                for (double const toward : {-20.0, -3.0, 0.0, 3.0, 20.0}) {
                    V const v{toward, 0.0, -fall};
                    SCOPED_TRACE(trace("falling", t, v) + ", edge " + std::to_string(below) +
                                 " above the feet");
                    End const end = move(solids, c, {edgeTouchX(c, 0.0, -below), 0.0, -below}, v);
                    EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                    // Beside the step it may fall on; over it, it is on the top.
                    if (end.feet.x > 0.0) EXPECT_GE(end.feet.z, -k_tol_mm);
                }
            }
        }
    }
}

TEST(AgentPathTest, AWallMetTogetherWithAStepStopsTheBody) {
    constexpr double k_top = 100.0;
    for (suit::SuitType const t : k_suits) {
        Capsule const c = suitCapsule(t);
        double const touch = edgeTouchX(c, k_top, 0.0);
        // The wall is reached with the step edge, just before it and just after it.
        for (double const later : {0.0, -5.0, 5.0}) {
            double const face = touch + rMm(c) + later;
            StructurePrimitive const wall =
                box({face, -3000.0, 0.0}, {face + 50.0, 3000.0, 4000.0});
            for (Solids const& solids : {Solids{levelFloor(), stepTo(k_top), wall},
                                         Solids{wall, stepTo(k_top), levelFloor()}}) {
                for (double const speed : {8.0, 30.0, 100.0}) {
                    for (double const share : {0.1, 0.3, 0.8}) {
                        V const v{speed, 0.0, -k_press_ms};
                        SCOPED_TRACE(trace("step and wall", t, v) + ", wall " +
                                     std::to_string(later) + " later, at " + std::to_string(share));
                        double const x = touch + std::min(later, 0.0) - share * wayMm(speed);
                        End const end = move(solids, c, {x, 0.0, 0.0}, v);
                        EXPECT_LE(end.feet.x + rMm(c), face + k_near_mm);
                        EXPECT_LE(end.velocity.x, k_speed_tol_ms);
                        EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm);
                    }
                }
            }
        }
    }
}

// --- wedges --------------------------------------------------------------------------------------

TEST(AgentPathTest, StuckBetweenTwoWallsTheBodyHasNoSpeedLeft) {
    constexpr double k_gravity_ms = 9.81 * k_tick_s;
    for (double const open : {4.0, 10.0, 20.0, 40.0}) {
        double const half = open / 2.0 * k_deg;
        // Upright faces that meet in the z axis; the body comes along +x.
        Solids const solids{levelFloor(), faceThrough({}, {-std::sin(half), std::cos(half), 0.0}),
                            faceThrough({}, {-std::sin(half), -std::cos(half), 0.0})};
        for (suit::SuitType const t : k_suits) {
            Capsule const c = suitCapsule(t);
            double const stuck_x = -rMm(c) / std::sin(half);
            for (double const speed : {5.0, 40.0}) {
                for (double const across : {0.0, 1.0}) {
                    SCOPED_TRACE(trace("wedge", t, {speed, across, 0.0}) + ", open " +
                                 std::to_string(open));
                    V feet{stuck_x - 500.0, 0.0, 0.0};
                    V v{speed, across, 0.0};
                    int stands = 0;
                    for (int tick = 0; tick < 100; ++tick) {
                        v.z -= k_gravity_ms;
                        End const end = move(solids, c, feet, v);
                        double const way = std::hypot(end.feet.x - feet.x, end.feet.y - feet.y);
                        if (way < k_tol_mm) {
                            ++stands;
                            // No speed that would have carried it farther.
                            ASSERT_LE(wayMm(std::hypot(end.velocity.x, end.velocity.y)), k_tol_mm)
                                << "tick " << tick;
                        }
                        feet = end.feet;
                        v = end.velocity;
                    }
                    EXPECT_GT(stands, 0) << "setup: it comes to rest";
                }
            }
        }
    }
}

// --- the clamped view ----------------------------------------------------------------------------

TEST(AgentPathTest, InTheClampedViewTheBodyStaysOnTheSliceOutOfEverySolid) {
    Slice slice;
    slice.origin = Vec3d{0.0, 0.0, 0.0};
    slice.direction = Vec3d{1.0, 0.0, 0.0};
    struct Case {
        char const* name;
        V normal;
        bool stops;
    };
    // Faces whose normals point across the slice too.
    for (Case const& k : {Case{"wall 30 degrees off", {-0.866, 0.5, 0.0}, true},
                          Case{"wall 60 degrees off", {-0.5, 0.866, 0.0}, true},
                          Case{"slope", {-0.35, 0.35, 0.87}, false},
                          Case{"steep slope", {-0.6, 0.4, 0.69}, false}}) {
        V const n = normalized(k.normal);
        for (suit::SuitType const t : k_suits) {
            Capsule const c = suitCapsule(t);
            // On the floor at x = 0 the lower hemisphere touches the face.
            Solids const solids{levelFloor(), faceThrough(V{0.0, 0.0, rMm(c)} - n * rMm(c), n)};
            for (double const speed : {5.0, 20.0, 60.0}) {
                for (double const share : {0.0, 0.4, 0.9}) {
                    SCOPED_TRACE(trace(k.name, t, {speed, 0.0, 0.0}) + ", met at " +
                                 std::to_string(share));
                    V feet{-share * wayMm(speed), 0.0, 0.0};
                    V v{speed, 0.0, -k_press_ms};
                    for (int tick = 0; tick < 4; ++tick) {
                        End const end = move(solids, c, feet, v, clampedTo(slice));
                        EXPECT_NEAR(end.feet.y, 0.0, 1e-6);
                        EXPECT_NEAR(end.velocity.y, 0.0, 1e-9);
                        EXPECT_LE(depthMm(solids, c, end.feet), k_tol_mm) << "tick " << tick;
                        if (k.stops) {
                            EXPECT_NEAR(end.feet.x, 0.0, k_tol_mm) << "tick " << tick;
                            EXPECT_LE(end.velocity.x, k_speed_tol_ms) << "tick " << tick;
                        } else if (tick > 0) {
                            // On the slope from its start: it moves as its velocity says.
                            V const way = (end.feet - feet) * (1.0 / wayMm(1.0));
                            EXPECT_GT(end.velocity.x, 0.0);
                            EXPECT_NEAR(way.x, end.velocity.x, 0.2) << "tick " << tick;
                            EXPECT_NEAR(way.z, end.velocity.z, 0.2) << "tick " << tick;
                        }
                        feet = end.feet;
                        v = {k.stops ? speed : end.velocity.x, 0.0, end.velocity.z - k_press_ms};
                    }
                }
            }
        }
    }
}

// --- the structure grid --------------------------------------------------------------------------

TEST(AgentPathTest, WithAndWithoutAStructureGridTheResultIsTheSame) {
    Capsule const c = suitCapsule(suit::SuitType::k_medium);
    struct Scene {
        Solids solids;
        double x;
    };
    std::vector<Scene> scenes{{joints({"corner", true, true}, rMm(c), 0.7), 0.0},
                              {{levelFloor(), box({-3000.0, 300.0, 0.0}, {3000.0, 9000.0, 100.0}),
                                box({-3000.0, 900.0, 0.0}, {3000.0, 9000.0, 4000.0})},
                               0.0}};
    for (Ride const& ride : rides(c)) {
        scenes.push_back(
            {{ride.solid, box({ride.x - 1500.0, 700.0, -1000.0}, {ride.x + 1500.0, 750.0, 4000.0})},
             ride.x});
    }
    int touched = 0;
    int free = 0;
    for (std::size_t i = 0; i < scenes.size(); ++i) {
        // Far solids that spread the grid over many cells.
        for (double const x : {-70e3, 70e3}) {
            for (double const y : {-70e3, 70e3}) {
                scenes[i].solids.push_back(box({x, y, 0.0}, {x + 500.0, y + 500.0, 500.0}));
            }
        }
        GameMap map = farFloor();
        map.structures = scenes[i].solids;
        map.structure_grid = buildStructureGrid(map.structures);
        SolidSet const with{map};
        SolidSet const without{scenes[i].solids};
        ASSERT_NE(with.grid(), nullptr);
        for (double const height : {0.0, 40.0, 1500.0}) {
            for (V const v : {V{0, 90, -0.1}, V{2, 40, -5}, V{-3, 10, 4}, V{0.5, 60, 0}, V{}}) {
                for (double y = -300.0; y <= 600.0; y += 60.0) {
                    V const feet{scenes[i].x, y, height};
                    SCOPED_TRACE("scene " + std::to_string(i) + ", from " + text(feet) +
                                 ", velocity " + text(v));
                    End const a = moveIn(map, with, c, feet, v, freeHeading());
                    End const b = moveIn(map, without, c, feet, v, freeHeading());
                    EXPECT_EQ(magnitude(a.feet - b.feet), 0.0);
                    EXPECT_EQ(magnitude(a.velocity - b.velocity), 0.0);
                    EXPECT_EQ(a.lift_mm, b.lift_mm);
                    EXPECT_EQ(a.raw.impact_demand, b.raw.impact_demand);
                    EXPECT_QUANTITY_EQ(a.raw.removed_normal_speed, b.raw.removed_normal_speed);
                    ++(magnitude(a.velocity - v) > 0.0 ? touched : free);
                }
            }
        }
    }
    EXPECT_GT(touched, 0);
    EXPECT_GT(free, 0);
}

}  // namespace
}  // namespace unbound
