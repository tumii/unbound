/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/touched_solids.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/physics/first_hit.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// touchedSolids, slideAlong and sweepPastTouched on hand-built boxes and pipes: what a point, a
// sphere or an upright capsule counts as touched, which way it may still go, and where it meets the
// next solid.
namespace unbound {
namespace {

using V = Vec3<double>;
using Solids = std::vector<StructurePrimitive>;

constexpr V k_up{0.0, 0.0, 1.0};
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::array k_radii{0.0, 40.0, 70.0, 150.0};
// The start is judged 0.01 mm behind itself, so a lift is exact to that.
constexpr double k_judged_mm = 0.02;

StructurePrimitive box(V centre, V half, double roll = 0.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = centre.x;
    s.center_y_mm = centre.y;
    s.center_z_mm = centre.z;
    s.half_x_mm = half.x;
    s.half_y_mm = half.y;
    s.half_z_mm = half.z;
    s.roll_rad = roll;
    return s;
}

// A slab whose top is at z = `top`, from x = `from` to x = `to`.
StructurePrimitive slab(double from, double to, double top) {
    return box({(from + to) / 2.0, 0.0, top - 500.0}, {(to - from) / 2.0, 5000.0, 500.0});
}

constexpr double k_ride = 6000.0;

// The lower half of a pipe about the y axis, from y = `from` to y = `to`.
StructurePrimitive pipe(double from, double to, double ride = k_ride) {
    StructurePrimitive s;
    s.kind = StructureKind::k_arc;
    s.center_y_mm = (from + to) / 2.0;
    s.length_mm = to - from;
    s.radius_mm = ride;
    s.sweep_start_rad = -std::numbers::pi / 2.0;
    s.sweep_rad = std::numbers::pi;
    return s;
}

MovingBody sphere(V at, V motion, double radius) {
    return {.bottom_mm = at, .motion_mm = motion, .radius_mm = radius};
}

void expectNear(V got, V want, double tolerance) {
    EXPECT_LE(magnitude(got - want), tolerance)
        << "got (" << got.x << ", " << got.y << ", " << got.z << "), want (" << want.x << ", "
        << want.y << ", " << want.z << ")";
}

// `body` swept along what touchedSolids left of its motion.
SweepEnd sweep(SolidSet const& solids, MovingBody body, TouchedSolids const& touched,
               double rise_mm = 0.0) {
    body.motion_mm = touched.motion_mm;
    return sweepPastTouched(solids, body, touched, rise_mm);
}

bool touches(TouchedSolids const& t, std::size_t index) {
    return std::find(t.indices.begin(), t.indices.end(), index) != t.indices.end();
}

}  // namespace

// --- nothing touched -----------------------------------------------------------------------------

TEST(TouchedSolidsTest, FarFromEverySolidNothingIsTouchedAndTheMotionIsUnchanged) {
    Solids const solids{slab(-5000.0, 5000.0, 0.0), box({3000.0, 0.0, 1000.0}, {100, 5000, 1000})};
    for (double const radius : k_radii) {
        SCOPED_TRACE(radius);
        V const motion{700.0, 20.0, -30.0};
        TouchedSolids const t =
            touchedSolids(solids, sphere({0.0, 0.0, radius + 500.0}, motion, radius), std::nullopt);
        EXPECT_TRUE(t.indices.empty());
        EXPECT_TRUE(t.slides.empty());
        expectNear(t.motion_mm, motion, 0.0);
        expectNear(t.lift_mm, {}, 0.0);
    }
}

TEST(SweepPastTouchedTest, WithNothingTouchedTheSweepIsTheFirstSolidHitAlongTheMotion) {
    Solids const solids{slab(-5000.0, 5000.0, 0.0), box({3000.0, 0.0, 1000.0}, {100, 5000, 1000}),
                        pipe(-9000.0, 9000.0, 9000.0)};
    int hits = 0;
    int misses = 0;
    for (double const radius : k_radii) {
        for (V const motion : {V{700, 20, -30}, V{4000, 300, 0}, V{100, 50, -4000}, V{-300, 0, 50},
                               V{0, 0, 0}, V{9000, 0, 3000}}) {
            SCOPED_TRACE(::testing::Message() << "radius " << radius << ", motion " << motion.x
                                              << ", " << motion.y << ", " << motion.z);
            MovingBody const body = sphere({0.0, 0.0, radius + 500.0}, motion, radius);
            std::optional<SolidHit> const want = firstSolidHit(solids, body);
            for (TouchedSolids const& t :
                 {touchedSolids(solids, body, std::nullopt), TouchedSolids{}}) {
                SweepEnd const end = sweepPastTouched(solids, body, t, 0.0);
                EXPECT_FALSE(end.set_back);
                ASSERT_EQ(end.hit.has_value(), want.has_value());
                expectNear(end.bottom_mm, body.bottom_mm + motion * (want ? want->hit.t : 1.0),
                           1e-9);
                if (!want) continue;
                EXPECT_EQ(end.hit->solid_index, want->solid_index);
                EXPECT_EQ(end.hit->hit.t, want->hit.t);
                expectNear(end.hit->hit.normal, want->hit.normal, 0.0);
            }
            ++(want ? hits : misses);
        }
    }
    EXPECT_GT(hits, 0);
    EXPECT_GT(misses, 0);
}

TEST(SweepPastTouchedTest, ARaisedEndClearsALowSolidButDoesNotRaiseTheBody) {
    Solids const solids{box({400.0, 0.0, 0.0}, {50.0, 1000.0, 20.0})};
    V const motion{500.0, 0.0, 0.0};
    MovingBody const body = sphere({0.0, 0.0, 70.0}, motion, 70.0);
    ASSERT_TRUE(sweepPastTouched(solids, body, {}, 0.0).hit.has_value());
    SweepEnd const raised = sweepPastTouched(solids, body, {}, 60.0);
    EXPECT_FALSE(raised.hit.has_value());
    expectNear(raised.bottom_mm, body.bottom_mm + motion, 1e-9);
}

// --- one face ------------------------------------------------------------------------------------

TEST(TouchedSolidsTest, MovingIntoAFaceLeavesTheMotionAlongItAndOneMillimetreOfClearance) {
    struct Face {
        char const* name;
        V normal;
        V along;
    };
    StructurePrimitive const cube = box({}, {1000.0, 1000.0, 1000.0});
    for (Face const& f :
         {Face{"floor", k_up, {1, 0, 0}}, Face{"ceiling", {0, 0, -1}, {0, 1, 0}},
          Face{"wall", {-1, 0, 0}, {0, 0.6, 0.8}}, Face{"other wall", {0, 1, 0}, {0, 0, -1}}}) {
        for (double const radius : k_radii) {
            // On, inside and just above the face.
            for (double const height : {0.0, -0.4, -0.9, 0.6}) {
                SCOPED_TRACE(::testing::Message()
                             << f.name << ", radius " << radius << ", " << height << " mm off");
                Solids const solids{box({9000, 0, 0}, {100, 100, 100}), cube};
                V const start = f.normal * (1000.0 + radius + height);
                TouchedSolids const t = touchedSolids(
                    solids, sphere(start, f.along * 300.0 - f.normal * 40.0, radius), std::nullopt);
                ASSERT_EQ(t.indices, std::vector<std::size_t>{1});
                ASSERT_EQ(t.slides.size(), 1u);
                EXPECT_EQ(t.slides[0].solid_index, 1u);
                expectNear(t.slides[0].normal, f.normal, 1e-6);
                expectNear(t.motion_mm, f.along * 300.0, 1e-6);
                expectNear(t.lift_mm, f.normal * (k_sweep_clearance_mm - height), k_judged_mm);
            }
        }
    }
}

TEST(TouchedSolidsTest, AFaceTheMotionLeavesIsTouchedButIsNoSlide) {
    Solids const solids{slab(-5000.0, 5000.0, 0.0)};
    for (double const radius : k_radii) {
        for (V const motion : {V{300, 0, 0}, V{300, 0, 2}, V{300, 0, 60}, V{0, 0, 200}}) {
            SCOPED_TRACE(::testing::Message() << "radius " << radius << ", up " << motion.z);
            TouchedSolids const t =
                touchedSolids(solids, sphere({0.0, 0.0, radius}, motion, radius), std::nullopt);
            EXPECT_TRUE(touches(t, 0));
            EXPECT_TRUE(t.slides.empty());
            expectNear(t.motion_mm, motion, 0.0);
            expectNear(t.lift_mm, k_up * k_sweep_clearance_mm, k_judged_mm);
        }
    }
}

TEST(TouchedSolidsTest, LeavingTheFloorTheWallAheadIsStillFound) {
    // Within reach, but beyond a lifted body's.
    constexpr double k_gap = 1.0;
    for (double const radius : {40.0, 70.0, 150.0}) {
        SCOPED_TRACE(radius);
        Solids const solids{slab(-5000.0, 5000.0, 0.0),
                            box({500.0, 0.0, 2000.0}, {500.0, 5000.0, 3000.0})};
        V const motion{300.0, 0.0, 40.0};
        TouchedSolids const t = touchedSolids(
            solids, sphere({-radius - k_gap, 0.0, radius}, motion, radius), std::nullopt);
        ASSERT_EQ(t.slides.size(), 1u);
        EXPECT_EQ(t.slides[0].solid_index, 1u);
        expectNear(t.motion_mm, {0.0, 0.0, motion.z}, 1e-6);
    }
}

TEST(TouchedSolidsTest, FromTheGroundTheBodyIsLiftedStraightUpToTheClearance) {
    Solids const solids{slab(8000.0, 9000.0, 0.0)};
    for (double const radius : k_radii) {
        for (V const motion : {V{300, 0, 0}, V{300, 40, -30}, V{0, 0, 0}}) {
            for (double const gap : {-2.0, -0.5, 0.0, 0.4, 1.0, 1.5, 2.0}) {
                SCOPED_TRACE(::testing::Message() << "radius " << radius << ", gap " << gap);
                TouchedSolids const t =
                    touchedSolids(solids, sphere({0.0, 0.0, radius + gap}, motion, radius), gap);
                expectNear(t.lift_mm, k_up * std::max(0.0, k_sweep_clearance_mm - gap), 1e-9);
                expectNear(t.motion_mm, motion, 0.0);
                EXPECT_TRUE(t.indices.empty());
            }
        }
    }
}

TEST(TouchedSolidsTest, EveryTouchedSolidAddsToTheLiftSlideOrNot) {
    Solids const solids{slab(-5000.0, 5000.0, 0.0),
                        box({500.0, 0.0, 2000.0}, {500.0, 5000.0, 3000.0})};
    V const lift{-k_sweep_clearance_mm, 0.0, k_sweep_clearance_mm};
    for (double const radius : {40.0, 70.0, 150.0}) {
        SCOPED_TRACE(radius);
        V const seat{-radius, 0.0, radius};
        // Off both faces.
        TouchedSolids const off =
            touchedSolids(solids, sphere(seat, {-200.0, 0.0, 200.0}, radius), std::nullopt);
        EXPECT_TRUE(touches(off, 0) && touches(off, 1));
        EXPECT_TRUE(off.slides.empty());
        expectNear(off.lift_mm, lift, k_judged_mm);
        // Barely off the floor into the wall.
        TouchedSolids const into =
            touchedSolids(solids, sphere(seat, {200.0, 100.0, 1.0}, radius), std::nullopt);
        EXPECT_TRUE(touches(into, 0) && touches(into, 1));
        ASSERT_EQ(into.slides.size(), 1u);
        EXPECT_EQ(into.slides[0].solid_index, 1u);
        expectNear(into.lift_mm, lift, k_judged_mm);
        expectNear(into.motion_mm, {0.0, 100.0, 1.0}, 1e-6);
    }
}

TEST(TouchedSolidsTest, ACentreInsideASolidIsLiftedOffTheFaceItLeavesThrough) {
    // The centre is nearer to the top than to the side.
    constexpr double k_under_top = 1.1;
    Solids const solids{box({-1000.0, 0.0, -1000.0}, {1000.0, 1000.0, 1000.0})};
    for (double const radius : k_radii) {
        for (double const depth : {1.2, 1.5, 1.9}) {
            SCOPED_TRACE(::testing::Message() << "radius " << radius << ", " << depth << " deep");
            V const at{-depth, 0.0, -k_under_top};
            V const sideways{400.0, 30.0, 0.0};
            TouchedSolids const side =
                touchedSolids(solids, sphere(at, sideways, radius), std::nullopt);
            EXPECT_TRUE(touches(side, 0));
            EXPECT_TRUE(side.slides.empty());
            expectNear(side.motion_mm, sideways, 0.0);
            expectNear(side.lift_mm, {depth + radius + k_sweep_clearance_mm, 0.0, 0.0},
                       k_judged_mm);
            V const upward{0.0, 30.0, 400.0};
            TouchedSolids const top =
                touchedSolids(solids, sphere(at, upward, radius), std::nullopt);
            EXPECT_TRUE(top.slides.empty());
            expectNear(top.motion_mm, upward, 0.0);
            expectNear(top.lift_mm, k_up * (k_under_top + radius + k_sweep_clearance_mm),
                       k_judged_mm);
        }
    }
}

// --- two and three faces -------------------------------------------------------------------------

TEST(TouchedSolidsTest, InAGrooveTheMotionRunsAlongTheCrease) {
    // Two faces leaning 45 degrees either way from their common line, the x axis.
    double const lean = 45.0 * k_deg;
    V const left{0.0, std::sin(lean), std::cos(lean)};
    V const right{0.0, -std::sin(lean), std::cos(lean)};
    Solids const solids{box(left * -400.0, {5000.0, 2000.0, 400.0}, -lean),
                        box(right * -400.0, {5000.0, 2000.0, 400.0}, lean)};
    for (double const radius : {40.0, 70.0, 150.0}) {
        for (double const sideways : {0.0, 20.0, -20.0}) {
            SCOPED_TRACE(::testing::Message() << "radius " << radius << ", sideways " << sideways);
            V const seat = k_up * (radius / std::cos(lean));
            TouchedSolids const t =
                touchedSolids(solids, sphere(seat, {300.0, sideways, -60.0}, radius), std::nullopt);
            ASSERT_EQ(t.slides.size(), 2u);
            expectNear(t.motion_mm, {300.0, 0.0, 0.0}, 1e-6);
            V const lifted = seat + t.lift_mm;
            EXPECT_NEAR(dot(lifted, left) - radius, k_sweep_clearance_mm, k_judged_mm);
            EXPECT_NEAR(dot(lifted, right) - radius, k_sweep_clearance_mm, k_judged_mm);
        }
    }
}

TEST(TouchedSolidsTest, IntoACornerOfThreeFacesNoMotionIsLeft) {
    Solids const solids{box({0.0, 0.0, -500.0}, {5000.0, 5000.0, 500.0}),
                        box({500.0, 0.0, 2000.0}, {500.0, 5000.0, 2500.0}),
                        box({0.0, 500.0, 2000.0}, {5000.0, 500.0, 2500.0})};
    for (double const radius : {40.0, 70.0, 150.0}) {
        for (V const motion : {V{120, 130, -90}, V{20, 200, -20}, V{200, 20, -20}}) {
            SCOPED_TRACE(::testing::Message() << "radius " << radius << ", motion x " << motion.x);
            V const seat{-radius, -radius, radius};
            MovingBody const body = sphere(seat, motion, radius);
            TouchedSolids const t = touchedSolids(solids, body, std::nullopt);
            EXPECT_EQ(t.slides.size(), 3u);
            expectNear(t.motion_mm, {}, 1e-6);
            SweepEnd const end = sweep(solids, body, t);
            EXPECT_FALSE(end.hit.has_value());
            expectNear(end.bottom_mm, seat, 1e-6);
        }
    }
}

// --- joints --------------------------------------------------------------------------------------

TEST(SweepPastTouchedTest, AFlushSecondBoxIsNotHitAndAHigherOneIs) {
    constexpr double k_step = 50.0;
    V const motion{400.0, 0.0, -1.0};
    for (bool const first_first : {true, false}) {
        std::size_t const second = first_first ? 1 : 0;
        for (double const radius : k_radii) {
            for (double const inside : {0.0, 0.5, 0.9}) {
                for (double before = 0.0; before <= 390.0; before += 13.0) {
                    SCOPED_TRACE(::testing::Message()
                                 << "radius " << radius << ", " << inside << " mm inside, "
                                 << before << " mm before the joint, second is " << second);
                    MovingBody const body = sphere({-before, 0.0, radius - inside}, motion, radius);
                    Solids flush{slab(-5000.0, 0.0, 0.0), slab(0.0, 5000.0, 0.0)};
                    if (!first_first) std::swap(flush[0], flush[1]);
                    TouchedSolids const t = touchedSolids(flush, body, std::nullopt);
                    expectNear(t.motion_mm, {motion.x, 0.0, 0.0}, 1e-6);
                    SweepEnd const over = sweep(flush, body, t);
                    EXPECT_FALSE(over.hit.has_value());
                    expectNear(over.bottom_mm, body.bottom_mm + t.motion_mm, 1e-6);

                    // It must not start at the step.
                    if (before < radius + 5.0) continue;
                    Solids stepped = flush;
                    stepped[second].center_z_mm += k_step;
                    SweepEnd const met =
                        sweep(stepped, body, touchedSolids(stepped, body, std::nullopt));
                    ASSERT_TRUE(met.hit.has_value());
                    EXPECT_EQ(met.hit->solid_index, second);
                    EXPECT_LT(met.hit->hit.normal.x, 0.0);
                    EXPECT_LE(met.bottom_mm.x, 0.0);
                    EXPECT_GE(met.bottom_mm.x, -radius - 1.0);
                }
            }
        }
    }
}

TEST(SweepPastTouchedTest, ABodyThatLeavesAFacePassesTheJointToAFlushBox) {
    Solids const solids{slab(-5000.0, 0.0, 0.0), slab(0.0, 5000.0, 0.0)};
    for (double const radius : {40.0, 70.0, 150.0}) {
        for (double const slope : {0.03, 0.06, 0.1, 0.14}) {
            for (double const length : {50.0, 200.0, 400.0}) {
                for (double before = 0.0; before <= 40.0; before += 1.0) {
                    SCOPED_TRACE(::testing::Message()
                                 << "radius " << radius << ", slope " << slope << ", " << length
                                 << " mm, " << before << " mm before the joint");
                    V const motion = V{1.0, 0.0, slope} * length;
                    MovingBody const body = sphere({-before, 0.0, radius}, motion, radius);
                    TouchedSolids const t = touchedSolids(solids, body, std::nullopt);
                    EXPECT_TRUE(touches(t, 0));
                    EXPECT_TRUE(t.slides.empty());
                    expectNear(t.motion_mm, motion, 0.0);
                    SweepEnd const end = sweep(solids, body, t);
                    EXPECT_FALSE(end.hit.has_value());
                    expectNear(end.bottom_mm, body.bottom_mm + motion, 1e-6);
                }
            }
        }
    }
}

TEST(TouchedSolidsTest, FromTheGroundTheEdgeOfAFlushSlabIsNoSlide) {
    Solids const solids{slab(0.0, 5000.0, 0.0)};
    V const motion{200.0, 0.0, 0.0};
    for (double const radius : {40.0, 70.0, 150.0}) {
        for (double const gap : {-0.5, 0.0, 0.5, 1.5}) {
            for (double before = 1.0; before <= 40.0; before += 1.0) {
                SCOPED_TRACE(::testing::Message() << "radius " << radius << ", gap " << gap << ", "
                                                  << before << " mm before the slab");
                MovingBody const body = sphere({-before, 0.0, radius + gap}, motion, radius);
                TouchedSolids const t = touchedSolids(solids, body, gap);
                expectNear(t.motion_mm, motion, 0.0);
                EXPECT_FALSE(sweep(solids, body, t).hit.has_value());
            }
        }
    }
}

// --- pipes ---------------------------------------------------------------------------------------

namespace {

struct PipeStart {
    double radius;
    double heading;
    double before;
};

// Starts on the bottom of a pipe before its end at y = 0, at headings up to 45 degrees to it.
std::vector<PipeStart> pipeStarts() {
    std::vector<PipeStart> out;
    for (double const radius : k_radii) {
        for (double const heading : {0.0, 20.0 * k_deg, 45.0 * k_deg, -45.0 * k_deg}) {
            for (double before = 200.0; before <= 440.0; before += 20.0) {
                out.push_back({radius, heading, before});
            }
        }
    }
    return out;
}

constexpr double k_pipe_motion = 694.0;

MovingBody inPipe(PipeStart const& s) {
    return sphere({0.0, -s.before, -(k_ride - s.radius)},
                  V{std::sin(s.heading), std::cos(s.heading), 0.0} * k_pipe_motion, s.radius);
}

double fromAxis(V p) { return std::hypot(p.x, p.z); }

}  // namespace

TEST(SweepPastTouchedTest, InsideAPipeTheBodyFollowsTheWallIntoAFlushNextPipe) {
    int set_backs = 0;
    for (bool const first_first : {true, false}) {
        Solids solids{pipe(-5000.0, 0.0), pipe(0.0, 5000.0)};
        if (!first_first) std::swap(solids[0], solids[1]);
        for (PipeStart const& s : pipeStarts()) {
            SCOPED_TRACE(::testing::Message()
                         << "radius " << s.radius << ", heading " << s.heading / k_deg << ", "
                         << s.before << " mm before the joint, order " << first_first);
            MovingBody const body = inPipe(s);
            TouchedSolids const t = touchedSolids(solids, body, std::nullopt);
            SweepEnd const end = sweep(solids, body, t);
            EXPECT_GT(end.bottom_mm.y, 0.0) << "it got into the next pipe";
            if (end.set_back) ++set_backs;
            if (end.hit) {
                // The next pipe's wall, which curves into the straight path, not its end face.
                V const in = normalized(V{-end.hit->hit.point_mm.x, 0, -end.hit->hit.point_mm.z});
                expectNear(end.hit->hit.normal, in, 1e-3);
            } else if (!end.set_back) {
                expectNear(end.bottom_mm, body.bottom_mm + t.motion_mm, 1e-6);
            }
        }
    }
    EXPECT_GT(set_backs, 0) << "setup: some paths cut into the wall before the joint";
}

TEST(SweepPastTouchedTest, InsideAPipeTheEndFaceOfANarrowerNextPipeIsMet) {
    constexpr double k_step = 50.0;
    Solids const solids{pipe(-5000.0, 0.0), pipe(0.0, 5000.0, k_ride - k_step)};
    for (PipeStart const& s : pipeStarts()) {
        SCOPED_TRACE(::testing::Message()
                     << "radius " << s.radius << ", heading " << s.heading / k_deg << ", "
                     << s.before << " mm before the joint");
        MovingBody const body = inPipe(s);
        SweepEnd const end = sweep(solids, body, touchedSolids(solids, body, std::nullopt));
        ASSERT_TRUE(end.hit.has_value());
        EXPECT_EQ(end.hit->solid_index, 1u);
        EXPECT_LT(end.hit->hit.normal.y, 0.0);
        EXPECT_LE(end.bottom_mm.y, k_judged_mm);
        // Clear of the end face's inner edge, up to the lift the position is given without.
        double const over = std::max(0.0, k_ride - k_step - fromAxis(end.bottom_mm));
        EXPECT_GE(std::hypot(end.bottom_mm.y, over), s.radius - 2.0 * k_sweep_clearance_mm);
    }
}

TEST(SweepPastTouchedTest, InsideAPipeTheBodyPassesASmallGapToTheNextPipe) {
    for (double const gap : {0.01, 0.1, 0.2}) {
        for (bool const first_first : {true, false}) {
            Solids solids{pipe(-5000.0, 0.0), pipe(gap, 5000.0)};
            if (!first_first) std::swap(solids[0], solids[1]);
            for (PipeStart const& s : pipeStarts()) {
                SCOPED_TRACE(::testing::Message()
                             << gap << " mm gap, radius " << s.radius << ", heading "
                             << s.heading / k_deg << ", " << s.before
                             << " mm before the joint, order " << first_first);
                MovingBody const body = inPipe(s);
                SweepEnd const end = sweep(solids, body, touchedSolids(solids, body, std::nullopt));
                EXPECT_GT(end.bottom_mm.y, gap);
                // The next pipe's wall may be met, its end face not.
                if (end.hit) EXPECT_NEAR(end.hit->hit.normal.y, 0.0, 1e-3);
            }
        }
    }
}

TEST(SweepPastTouchedTest, TheMotionIsTheBodysAndTheTouchedOneIsNotRead) {
    Solids const solids{pipe(-5000.0, 0.0), pipe(0.0, 5000.0, k_ride - 50.0)};
    int set_backs = 0;
    for (Solids const& set : {solids, Solids{pipe(-5000.0, 0.0), pipe(0.0, 5000.0)}}) {
        for (PipeStart const& s : pipeStarts()) {
            SCOPED_TRACE(::testing::Message() << "radius " << s.radius << ", heading "
                                              << s.heading / k_deg << ", before " << s.before);
            MovingBody body = inPipe(s);
            TouchedSolids const t = touchedSolids(set, body, std::nullopt);
            TouchedSolids other = t;
            other.motion_mm = {-77.0, 88.0, 99.0};
            other.slides = {{1, k_up}};
            // The whole motion, and one cut short of the joint.
            for (double const part : {1.0, 0.05}) {
                body.motion_mm = t.motion_mm * part;
                SweepEnd const want = sweepPastTouched(set, body, t, 0.0);
                SweepEnd const got = sweepPastTouched(set, body, other, 0.0);
                expectNear(got.bottom_mm, want.bottom_mm, 0.0);
                EXPECT_EQ(got.set_back, want.set_back);
                EXPECT_EQ(got.hit.has_value(), want.hit.has_value());
                set_backs += want.set_back ? 1 : 0;
                if (part == 1.0) continue;
                EXPECT_FALSE(got.hit.has_value());
                expectNear(got.bottom_mm, body.bottom_mm + body.motion_mm, 1e-6);
            }
        }
    }
    EXPECT_GT(set_backs, 0);
}

// Where a shockwave part stands that a narrower pipe's end face turned back.
TEST(TouchedSolidsTest, APointLeavingAPipesEndFaceIsLiftedOffThatFace) {
    Solids const solids{pipe(0.0, 5000.0, k_ride - 50.0)};
    V const motion{240.0, -650.0, 0.0};
    TouchedSolids const t =
        touchedSolids(solids, sphere({0.0, 0.0, -k_ride}, motion, 0.0), std::nullopt);
    EXPECT_TRUE(touches(t, 0));
    EXPECT_TRUE(t.slides.empty());
    expectNear(t.motion_mm, motion, 0.0);
    expectNear(t.lift_mm, {0.0, -k_sweep_clearance_mm, 0.0}, k_judged_mm);
}

// --- slideAlong ----------------------------------------------------------------------------------

namespace {

std::vector<SolidSlide> faces(std::vector<V> const& normals) {
    std::vector<SolidSlide> out;
    for (std::size_t i = 0; i < normals.size(); ++i) out.push_back({i, normalized(normals[i])});
    return out;
}

}  // namespace

TEST(SlideAlongTest, WithNoFaceOrNoneInTheWayTheMotionIsUnchanged) {
    V const motion{300.0, -20.0, 40.0};
    expectNear(slideAlong(motion, {}), motion, 0.0);
    expectNear(slideAlong(motion, faces({k_up, {1.0, 0.0, 0.0}, {0.0, -1.0, 0.0}})), motion, 0.0);
}

TEST(SlideAlongTest, OneFaceTakesThePartIntoIt) {
    expectNear(slideAlong({300.0, 20.0, -40.0}, faces({k_up})), {300.0, 20.0, 0.0}, 1e-9);
    V const n = normalized(V{-1.0, 0.0, 1.0});
    V const motion{300.0, 20.0, 0.0};
    V const left = slideAlong(motion, faces({n}));
    expectNear(left, motion - n * dot(motion, n), 1e-9);
}

TEST(SlideAlongTest, BetweenTwoOpposedFacesTheMotionRunsAlongBoth) {
    for (double const into : {40.0, -40.0}) {
        expectNear(slideAlong({300.0, into, 7.0}, faces({{0, 1, 0}, {0, -1, 0}})),
                   {300.0, 0.0, 7.0}, 1e-9);
    }
}

TEST(SlideAlongTest, WhereOneFaceLeadsIntoTheOtherItRunsAlongTheirCrease) {
    // A groove along x.
    for (double const sideways : {0.0, 20.0, -20.0}) {
        expectNear(slideAlong({300.0, sideways, -60.0}, faces({{0, 1, 1}, {0, -1, 1}})),
                   {300.0, 0.0, 0.0}, 1e-9);
    }
    // A ceiling that comes down to a floor, met head-on and at a slant.
    std::vector<SolidSlide> const gap = faces({k_up, {-0.3, 0.0, -1.0}});
    expectNear(slideAlong({300.0, 0.0, 0.0}, gap), {}, 1e-9);
    expectNear(slideAlong({300.0, 50.0, 0.0}, gap), {0.0, 50.0, 0.0}, 1e-9);
}

TEST(SlideAlongTest, InAClosedCornerNothingIsLeft) {
    expectNear(slideAlong({120.0, 130.0, -90.0}, faces({{-1, 0, 0}, {0, -1, 0}, k_up})), {}, 0.0);
}

TEST(SlideAlongTest, AMotionParallelToAFaceWithinRoundingIsUnchanged) {
    V const motion{300.0, 20.0, -0.5 * k_touch_noise_mm};
    expectNear(slideAlong(motion, faces({k_up})), motion, 0.0);
}

TEST(SlideAlongTest, TheResultLeadsIntoNoFaceAndIsNoLongerThanTheMotion) {
    std::vector<std::vector<V>> const sets{
        {{0.86, 0, 0.5}, {-0.86, 0, 0.5}},
        {{1, 0.2, 0.1}, {-1, 0.3, 0.1}, k_up},
        {{-1, 0, 0}, {-0.9, 0.1, 0.2}, {0, -1, 0.4}, {0.1, 0.1, 1}}};
    for (std::vector<V> const& normals : sets) {
        std::vector<SolidSlide> const set = faces(normals);
        for (double turn = 0.0; turn < 360.0; turn += 15.0) {
            for (double const rise : {-400.0, -5.0, 0.0, 200.0}) {
                V const motion{300.0 * std::cos(turn * k_deg), 300.0 * std::sin(turn * k_deg),
                               rise};
                V const left = slideAlong(motion, set);
                for (SolidSlide const& f : set) EXPECT_GE(dot(left, f.normal), -1e-5);
                EXPECT_LE(magnitude(left), magnitude(motion) + 1e-9);
            }
        }
    }
}

// --- an upright capsule --------------------------------------------------------------------------

namespace {

constexpr double k_body_radius = 300.0;
constexpr double k_body_axis = 1200.0;

MovingBody capsule(V bottom, V motion, double radius = k_body_radius) {
    return {.bottom_mm = bottom, .motion_mm = motion, .radius_mm = radius, .axis_mm = k_body_axis};
}

V pointMm(SolidSlide const& f) {
    using mp_units::si::unit_symbols::mm;
    return {f.point.x.numerical_value_in(mm), f.point.y.numerical_value_in(mm),
            f.point.z.numerical_value_in(mm)};
}

bool lists(std::vector<SolidSlide> const& list, std::size_t index) {
    return std::any_of(list.begin(), list.end(),
                       [index](SolidSlide const& f) { return f.solid_index == index; });
}

}  // namespace

TEST(TouchedSolidsTest, ACapsuleTouchesWithItsSideItsHeadOrItsFoot) {
    struct Part {
        char const* name;
        StructurePrimitive solid;
        V normal;
        V point;  // on the solid
    };
    double const r = k_body_radius;
    // The axis runs from the origin up. The wall reaches neither end of it.
    for (Part const& part : {Part{"side",
                                  box({r + 100.0, 0.0, k_body_axis / 2.0}, {100.0, 1000.0, 200.0}),
                                  {-1.0, 0.0, 0.0},
                                  {r, 0.0, k_body_axis / 2.0}},
                             Part{"head",
                                  box({0.0, 0.0, k_body_axis + r + 100.0}, {1000.0, 1000.0, 100.0}),
                                  {0.0, 0.0, -1.0},
                                  {0.0, 0.0, k_body_axis + r}},
                             Part{"foot",
                                  box({0.0, 0.0, -r - 100.0}, {1000.0, 1000.0, 100.0}),
                                  k_up,
                                  {0.0, 0.0, -r}}}) {
        SCOPED_TRACE(part.name);
        Solids const solids{box({9000.0, 0.0, 0.0}, {100.0, 100.0, 100.0}), part.solid};
        V const along = V{part.normal.z, 0.0, part.normal.x} * 200.0 + V{0.0, 100.0, 0.0};
        struct Way {
            char const* name;
            V motion;
            bool into;
        };
        for (Way const& way : {Way{"into", along - part.normal * 50.0, true},
                               Way{"away", along + part.normal * 50.0, false}}) {
            SCOPED_TRACE(way.name);
            TouchedSolids const t = touchedSolids(solids, capsule({}, way.motion), std::nullopt);
            ASSERT_EQ(t.indices, std::vector<std::size_t>{1});
            ASSERT_EQ(t.slides.size(), way.into ? 1u : 0u);
            ASSERT_EQ(t.rests.size(), way.into ? 0u : 1u);
            SolidSlide const& f = way.into ? t.slides[0] : t.rests[0];
            EXPECT_EQ(f.solid_index, 1u);
            expectNear(f.normal, part.normal, 1e-6);
            // On the touched face, over the body's outline.
            EXPECT_NEAR(dot(pointMm(f) - part.point, part.normal), 0.0, 1e-3);
            EXPECT_LE(std::abs(pointMm(f).z - part.point.z), 200.0 + 1e-3);
            expectNear(t.motion_mm, way.into ? along : way.motion, 1e-6);
        }
    }
}

TEST(TouchedSolidsTest, EveryTouchedFaceIsASlideOrARestNeverBoth) {
    // A floor, a wall ahead and one beside a body that stands in the corner of the three.
    double const r = k_body_radius;
    Solids const solids{box({0.0, 0.0, -r - 500.0}, {5000.0, 5000.0, 500.0}),
                        box({r + 500.0, 0.0, 2000.0}, {500.0, 5000.0, 5000.0}),
                        box({0.0, r + 500.0, 2000.0}, {5000.0, 500.0, 5000.0})};
    std::vector<V> const normals{k_up, {-1.0, 0.0, 0.0}, {0.0, -1.0, 0.0}};
    for (double const x : {-200.0, 200.0}) {
        for (double const y : {-200.0, 200.0}) {
            for (double const z : {-80.0, 80.0}) {
                V const motion{x, y, z};
                SCOPED_TRACE(::testing::Message() << x << ", " << y << ", " << z);
                TouchedSolids const t = touchedSolids(solids, capsule({}, motion), std::nullopt);
                for (std::size_t i = 0; i < solids.size(); ++i) {
                    bool const into = dot(motion, normals[i]) < 0.0;
                    EXPECT_EQ(lists(t.slides, i), into) << "solid " << i;
                    if (touches(t, i)) EXPECT_EQ(lists(t.rests, i), !into) << "solid " << i;
                }
                EXPECT_TRUE(touches(t, 0));
            }
        }
    }
    // Along the floor and the wall beside it: each counts once, one way or the other.
    TouchedSolids const along =
        touchedSolids(solids, capsule({}, {-200.0, 0.0, 0.0}), std::nullopt);
    for (std::size_t const i : {std::size_t{0}, std::size_t{2}}) {
        EXPECT_NE(lists(along.slides, i), lists(along.rests, i)) << "solid " << i;
    }
    expectNear(along.motion_mm, {-200.0, 0.0, 0.0}, 1e-6);
}

TEST(TouchedSolidsTest, ACentreOnASurfaceHasNoReliableFace) {
    Solids const solids{slab(-5000.0, 5000.0, 0.0)};
    // Its axis starts on the slab's top.
    TouchedSolids const t =
        touchedSolids(solids, capsule({}, {0.0, 0.0, 0.0}, 100.0), std::nullopt);
    EXPECT_TRUE(touches(t, 0));
    EXPECT_FALSE(lists(t.slides, 0));
    EXPECT_FALSE(lists(t.rests, 0));
}

TEST(SweepPastTouchedTest, ACapsuleFollowsAPipesWallPastTheJointAndMeetsANarrowerOne) {
    int set_backs = 0;
    Solids const flush{pipe(-5000.0, 0.0), pipe(0.0, 5000.0)};
    Solids const stepped{pipe(-5000.0, 0.0), pipe(0.0, 5000.0, k_ride - 50.0)};
    for (double const heading : {0.0, 20.0, 45.0, -45.0}) {
        for (double before = 350.0; before <= 500.0; before += 10.0) {
            SCOPED_TRACE(::testing::Message()
                         << "heading " << heading << ", " << before << " mm before the joint");
            V const motion = V{std::sin(heading * k_deg), std::cos(heading * k_deg), 0.0} * 1000.0;
            MovingBody const body = capsule({0.0, -before, -(k_ride - k_body_radius)}, motion);
            SweepEnd const on = sweep(flush, body, touchedSolids(flush, body, std::nullopt));
            EXPECT_GT(on.bottom_mm.y, 0.0) << "it got into the next pipe";
            if (on.set_back) ++set_backs;
            if (on.hit) EXPECT_NEAR(on.hit->hit.normal.y, 0.0, 1e-3) << "a wall, no end face";
            SweepEnd const met = sweep(stepped, body, touchedSolids(stepped, body, std::nullopt));
            ASSERT_TRUE(met.hit.has_value());
            EXPECT_EQ(met.hit->solid_index, 1u);
            EXPECT_LT(met.hit->hit.normal.y, 0.0);
            EXPECT_LE(met.bottom_mm.y, k_judged_mm);
        }
    }
    EXPECT_GT(set_backs, 0) << "setup: some paths cut into the wall before the joint";
}

// --- the structure grid --------------------------------------------------------------------------

TEST(TouchedSolidsTest, WithAndWithoutAStructureGridTheResultIsTheSame) {
    Solids const boxes{slab(-5000.0, 0.0, 0.0), slab(0.0, 5000.0, 0.0),
                       box({300.0, 0.0, 2000.0}, {100.0, 5000.0, 2500.0})};
    Solids const pipes{pipe(-5000.0, 0.0), pipe(0.0, 5000.0), pipe(5000.0, 9000.0, k_ride - 50.0)};
    std::vector<MovingBody> on_boxes;
    for (double const radius : k_radii) {
        for (V const motion : {V{400, 0, 40}, V{400, 30, -10}, V{100, 0, 0}, V{0, 0, 0}}) {
            for (double x = -400.0; x <= 200.0; x += 25.0) {
                on_boxes.push_back(sphere({x, 0.0, radius}, motion, radius));
                on_boxes.push_back(on_boxes.back());
                on_boxes.back().axis_mm = k_body_axis;
            }
        }
    }
    std::vector<MovingBody> in_pipes;
    for (PipeStart const& s : pipeStarts()) {
        in_pipes.push_back(inPipe(s));
        in_pipes.push_back(in_pipes.back());
        in_pipes.back().bottom_mm.y += 5000.0;
    }
    int hits = 0;
    int slides = 0;
    auto const compare = [&](Solids solids, std::vector<MovingBody> const& bodies) {
        // Far solids that spread the grid over many cells.
        for (double const x : {-60'000.0, 60'000.0}) {
            for (double const y : {-60'000.0, 60'000.0}) {
                solids.push_back(box({x, y, 0.0}, {500.0, 500.0, 500.0}));
            }
        }
        GameMap map;
        map.structures = solids;
        map.structure_grid = buildStructureGrid(map.structures);
        SolidSet const with{map};
        SolidSet const without{solids};
        ASSERT_NE(with.grid(), nullptr);
        ASSERT_EQ(without.grid(), nullptr);
        for (std::size_t i = 0; i < bodies.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << "body " << i);
            TouchedSolids const a = touchedSolids(with, bodies[i], std::nullopt);
            TouchedSolids const b = touchedSolids(without, bodies[i], std::nullopt);
            EXPECT_EQ(a.indices, b.indices);
            ASSERT_EQ(a.slides.size(), b.slides.size());
            for (std::size_t k = 0; k < a.slides.size(); ++k) {
                EXPECT_EQ(a.slides[k].solid_index, b.slides[k].solid_index);
                expectNear(a.slides[k].normal, b.slides[k].normal, 0.0);
            }
            ASSERT_EQ(a.rests.size(), b.rests.size());
            for (std::size_t k = 0; k < a.rests.size(); ++k) {
                EXPECT_EQ(a.rests[k].solid_index, b.rests[k].solid_index);
                expectNear(a.rests[k].normal, b.rests[k].normal, 0.0);
                expectNear(pointMm(a.rests[k]), pointMm(b.rests[k]), 0.0);
            }
            expectNear(a.motion_mm, b.motion_mm, 0.0);
            expectNear(a.lift_mm, b.lift_mm, 0.0);
            SweepEnd const end_a = sweep(with, bodies[i], a, 5.0);
            SweepEnd const end_b = sweep(without, bodies[i], b, 5.0);
            expectNear(end_a.bottom_mm, end_b.bottom_mm, 0.0);
            EXPECT_EQ(end_a.set_back, end_b.set_back);
            ASSERT_EQ(end_a.hit.has_value(), end_b.hit.has_value());
            slides += static_cast<int>(a.slides.size());
            if (!end_a.hit) continue;
            ++hits;
            EXPECT_EQ(end_a.hit->solid_index, end_b.hit->solid_index);
            EXPECT_EQ(end_a.hit->hit.t, end_b.hit->hit.t);
            expectNear(end_a.hit->hit.normal, end_b.hit->hit.normal, 0.0);
        }
    };
    compare(boxes, on_boxes);
    compare(pipes, in_pipes);
    EXPECT_GT(hits, 0);
    EXPECT_GT(slides, 0);
}

}  // namespace unbound
