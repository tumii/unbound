/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/first_hit.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// firstHit against a march of the body along its path with capsuleStructureOverlap, over random and
// near-grazing paths past every solid kind.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using V = Vec3<double>;

constexpr double k_pi = std::numbers::pi;
constexpr V k_up{0.0, 0.0, 1.0};

struct Shape {
    std::string name;
    StructurePrimitive solid;
    double extent;  ///< Half the side of the box about the centre the paths start in, mm.
};

StructurePrimitive placed(StructureKind kind) {
    StructurePrimitive s;
    s.kind = kind;
    s.center_x_mm = 700.0;
    s.center_y_mm = -300.0;
    s.center_z_mm = 1100.0;
    s.yaw_rad = 0.7;
    return s;
}

StructurePrimitive block(StructureKind kind, double hx, double hy, double hz, double pitch = 0.0,
                         double roll = 0.0) {
    StructurePrimitive s = placed(kind);
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    s.pitch_rad = pitch;
    s.roll_rad = roll;
    return s;
}

StructurePrimitive pipe(double start, double sweep, bool concave, ArcEdge edge, double slope) {
    StructurePrimitive s = placed(StructureKind::k_arc);
    s.radius_mm = 900.0;
    s.thickness_mm = 150.0;
    s.sweep_start_rad = start;
    s.sweep_rad = sweep;
    s.length_mm = 1600.0;
    s.arc_concave = concave;
    s.arc_edge = edge;
    s.slope = slope;
    return s;
}

/// \brief `section` revolved: a corner, or a bowl when `bend_radius` is 0.
StructurePrimitive revolved(StructurePrimitive section, double bend_radius, double bend) {
    section.kind = StructureKind::k_bend;
    section.length_mm = 0.0;
    section.slope = 0.0;
    section.bend_radius_mm = bend_radius;
    section.bend_rad = bend;
    return section;
}

/// \brief A quarter-section bowl on the u side of its axis, revolved by `bend`.
StructurePrimitive bowl(ArcEdge edge, double bend) {
    return revolved(pipe(0.0, k_pi / 2.0, true, edge, 0.0), 0.0, bend);
}

std::vector<Shape> shapes() {
    ArcEdge const cut = ArcEdge::k_straight;
    ArcEdge const lip = ArcEdge::k_rounded;
    std::vector<Shape> out;
    out.push_back({"box", block(StructureKind::k_box, 600, 400, 500), 1500});
    out.push_back({"thin box", block(StructureKind::k_box, 800, 800, 0.5), 1500});
    out.push_back({"tilted box", block(StructureKind::k_box, 600, 400, 500, 0.5, -0.8), 1500});
    StructurePrimitive tapered = block(StructureKind::k_box, 600, 500, 700);
    tapered.top_inset_neg_x_mm = 200.0;
    tapered.top_inset_pos_y_mm = -150.0;
    out.push_back({"tapered box", tapered, 1500});
    out.push_back({"wedge", block(StructureKind::k_wedge, 700, 400, 350), 1500});
    out.push_back({"tilted wedge", block(StructureKind::k_wedge, 700, 400, 350, -0.6, 1.9), 1500});
    StructurePrimitive cone = placed(StructureKind::k_frustum);
    cone.radius_mm = 700.0;
    cone.half_z_mm = 600.0;
    out.push_back({"cone", cone, 1500});
    StructurePrimitive cup = cone;
    cup.radius_mm = 300.0;
    cup.top_radius_mm = 650.0;
    out.push_back({"widening frustum", cup, 1500});
    StructurePrimitive ball = placed(StructureKind::k_sphere);
    ball.radius_mm = 600.0;
    out.push_back({"sphere", ball, 1500});
    StructurePrimitive rock = placed(StructureKind::k_capsule);
    rock.radius_mm = 250.0;
    rock.half_z_mm = 600.0;
    out.push_back({"upright capsule", rock, 1500});
    rock.pitch_rad = 0.9;
    out.push_back({"leaning capsule", rock, 1500});

    out.push_back({"cut half pipe", pipe(-k_pi / 2.0, k_pi, true, cut, 0.0), 1700});
    out.push_back({"lipped half pipe", pipe(-1.2, k_pi, true, lip, 0.0), 1700});
    out.push_back({"convex quarter", pipe(0.5, k_pi / 2.0, false, cut, 0.0), 1700});
    out.push_back({"sloped cut pipe", pipe(-1.2, k_pi, true, cut, 1.0 / 3.0), 1700});
    out.push_back({"sloped lipped pipe", pipe(0.3, 1.5 * k_pi, true, lip, -0.3), 1700});
    out.push_back({"closed pipe", pipe(0.0, 2.0 * k_pi, true, cut, 0.0), 1700});
    out.push_back({"sloped closed pipe", pipe(0.0, 2.0 * k_pi, true, cut, 0.3), 1700});

    out.push_back({"cut corner", revolved(pipe(-1.2, k_pi, true, cut, 0), 1300, k_pi / 2.0), 2600});
    out.push_back({"lipped corner", revolved(pipe(0.4, k_pi, false, lip, 0), 1300, 2.0), 2600});
    out.push_back({"closed ring", revolved(pipe(0, 2 * k_pi, true, cut, 0), 1300, 2 * k_pi), 2600});
    out.push_back({"cut bowl", bowl(cut, k_pi / 2.0), 1500});
    out.push_back({"lipped bowl", bowl(lip, k_pi), 1500});
    out.push_back({"wide bowl", bowl(cut, 1.5 * k_pi), 1500});
    out.push_back({"full bowl", bowl(lip, 2.0 * k_pi), 1500});
    out.push_back({"-u bowl", revolved(pipe(-k_pi / 2.0, k_pi / 2.0, true, cut, 0), 0, 2.2), 1500});
    out.push_back({"open bowl", revolved(pipe(0.3, 1.0, true, lip, 0), 0, 2.2), 1500});
    return out;
}

struct Overlap {
    bool hit = false;
    V normal;
    double penetration_mm = 0.0;
};
Overlap overlapAt(StructurePrimitive const& s, V const& bottom, double axis, double radius) {
    Overlap o;
    Length penetration{};
    o.hit = capsuleStructureOverlap(bottom * mm, (bottom + k_up * axis) * mm, radius * mm, s,
                                    &o.normal, &penetration, nullptr);
    o.penetration_mm = penetration.numerical_value_in(mm);
    return o;
}

/// \brief The travel in mm at which the body first overlaps `s`, walked in steps of at most
///   `step_mm`; nullopt when no step does.
std::optional<double> marchedTravel(StructurePrimitive const& s, MovingBody const& b,
                                    double step_mm) {
    double const length = magnitude(b.motion_mm);
    int const steps = std::max(1, static_cast<int>(std::ceil(length / step_mm)));
    for (int k = 0; k <= steps; ++k) {
        double const t = static_cast<double>(k) / steps;
        if (overlapAt(s, b.bottom_mm + b.motion_mm * t, b.axis_mm, b.radius_mm).hit) {
            return t * length;
        }
    }
    return std::nullopt;
}

std::string describe(MovingBody const& b) {
    std::string out;
    for (double v : {b.bottom_mm.x, b.bottom_mm.y, b.bottom_mm.z, b.motion_mm.x, b.motion_mm.y,
                     b.motion_mm.z, b.radius_mm, b.axis_mm}) {
        std::array<char, 40> text{};
        std::snprintf(text.data(), text.size(), "%.17g ", v);
        out += text.data();
    }
    return "bottom, motion, radius, axis: " + out;
}

/// \brief Checks firstHit against the march; returns whether the march found a contact.
bool agreesWithTheMarch(StructurePrimitive const& s, MovingBody const& b, double step_mm) {
    SCOPED_TRACE(describe(b));
    double const length = magnitude(b.motion_mm);
    std::optional<FirstHit> const hit = firstHit(s, b);
    std::optional<double> const marched = marchedTravel(s, b, step_mm);
    if (marched) {
        EXPECT_TRUE(hit.has_value()) << "the march meets it after " << *marched << " mm";
        if (hit) EXPECT_LE(hit->t * length, *marched + 0.01);
    }
    if (hit) {
        EXPECT_GE(hit->t, 0.0);
        EXPECT_LE(hit->t, 1.0);
        EXPECT_NEAR(magnitude(hit->normal), 1.0, 1e-9);
        V const pose = b.bottom_mm + b.motion_mm * hit->t;
        EXPECT_TRUE(overlapAt(s, pose, b.axis_mm, b.radius_mm + k_first_hit_tolerance_mm).hit);
        Overlap const own = overlapAt(s, pose, b.axis_mm, b.radius_mm);
        if (own.hit && hit->t > 0.0) {
            EXPECT_LE(own.penetration_mm, k_first_hit_tolerance_mm + 1e-9);
        }
        if (hit->t > 0.0) {
            // The contact is as far from the axis as the body's radius.
            double const z = std::clamp(hit->point_mm.z, pose.z, pose.z + b.axis_mm);
            double const gap = magnitude(V{pose.x, pose.y, z} - hit->point_mm);
            EXPECT_NEAR(gap, b.radius_mm, 1e-3);
        }
    }
    return marched.has_value();
}

using Rng = std::mt19937_64;

double uniform(Rng& rng, double lo, double hi) {
    // Built from the raw bits: std::uniform_real_distribution differs between standard libraries.
    return lo + (hi - lo) * static_cast<double>(rng() >> 11U) * 0x1.0p-53;
}

V randomDirection(Rng& rng) {
    for (;;) {
        V const v{uniform(rng, -1, 1), uniform(rng, -1, 1), uniform(rng, -1, 1)};
        double const m = magnitude(v);
        if (m > 0.1 && m <= 1.0) return v / m;
    }
}

V rounded(V const& v) { return {std::round(v.x), std::round(v.y), std::round(v.z)}; }

struct Size {
    double radius;
    double axis;
};
constexpr std::array<Size, 4> k_sizes = {{{0.0, 0.0}, {7.5, 0.0}, {120.0, 0.0}, {400.0, 1000.0}}};

V randomPose(Rng& rng, Shape const& shape, double axis) {
    StructurePrimitive const& s = shape.solid;
    double const e = shape.extent;
    return V{s.center_x_mm + uniform(rng, -e, e), s.center_y_mm + uniform(rng, -e, e),
             s.center_z_mm + uniform(rng, -e, e) - axis / 2.0};
}

/// \brief A path that passes the solid within about a millimetre, nearly along its surface; a
///   random one when the drawn pose lies on the solid.
MovingBody grazingPath(Rng& rng, Shape const& shape, Size const& size) {
    constexpr double k_far_mm = 1e5;
    V const pose = randomPose(rng, shape, size.axis);
    V const direction = randomDirection(rng);
    MovingBody b{.bottom_mm = pose,
                 .motion_mm = direction * uniform(rng, 200, 2000),
                 .radius_mm = size.radius,
                 .axis_mm = size.axis};
    Overlap const far = overlapAt(shape.solid, pose, size.axis, k_far_mm);
    double const gap = k_far_mm - far.penetration_mm - size.radius;
    if (!far.hit || gap < 1.0) return b;
    V const graze = pose - far.normal * (gap - uniform(rng, -1, 1));
    V const tangent = normalized(direction - far.normal * dot(direction, far.normal));
    b.motion_mm = (tangent + far.normal * uniform(rng, -0.02, 0.02)) * uniform(rng, 200, 2000);
    b.bottom_mm = graze - b.motion_mm * uniform(rng, 0.2, 0.8);
    return b;
}

MovingBody randomPath(Rng& rng, Shape const& shape, Size const& size) {
    return {.bottom_mm = randomPose(rng, shape, size.axis),
            .motion_mm = randomDirection(rng) * uniform(rng, 100, 3000),
            .radius_mm = size.radius,
            .axis_mm = size.axis};
}

constexpr int k_paths_per_size = 36;

template <typename MakePath>
void expectEveryShapeAgrees(std::uint64_t seed, MakePath const& make_path) {
    Rng rng(seed);
    for (Shape const& shape : shapes()) {
        SCOPED_TRACE(shape.name);
        int contacts = 0;
        for (Size const& size : k_sizes) {
            for (int n = 0; n < k_paths_per_size; ++n) {
                MovingBody b = make_path(rng, shape, size);
                if (n % 2 == 0) {
                    b.bottom_mm = rounded(b.bottom_mm);
                    b.motion_mm = rounded(b.motion_mm);
                }
                contacts += agreesWithTheMarch(shape.solid, b, 0.5) ? 1 : 0;
            }
        }
        EXPECT_GT(contacts, k_paths_per_size / 9) << "the paths seldom meet the solid";
        if (::testing::Test::HasFailure()) return;
    }
}

}  // namespace

TEST(FirstHitMarchTest, OnRandomPathsNoContactIsMissedOrLate) {
    expectEveryShapeAgrees(1, randomPath);
}

TEST(FirstHitMarchTest, OnNearGrazingPathsNoContactIsMissedOrLate) {
    expectEveryShapeAgrees(2, grazingPath);
}

TEST(FirstHitMarchTest, BesideAnOpenBowlsAxisEdgeNoContactIsMissedOrLate) {
    // Paths that pass the bend axis within the body's reach, at the wall's height, on the side
    // away from the section.
    StructurePrimitive const b = bowl(ArcEdge::k_straight, k_pi / 2.0);
    double const wall_mid = b.radius_mm + b.thickness_mm / 2.0;
    Rng rng(3);
    int contacts = 0;
    for (int n = 0; n < 160; ++n) {
        double const radius = n % 2 == 0 ? 7.5 : 120.0;
        double const angle = b.yaw_rad + uniform(rng, k_pi, 1.5 * k_pi);
        double const past = uniform(rng, 0.0, 1.1) * radius;
        V const near_axis{b.center_x_mm + past * std::cos(angle),
                          b.center_y_mm + past * std::sin(angle),
                          b.center_z_mm - wall_mid + uniform(rng, -1.2, 1.2) * b.thickness_mm};
        V const motion = V{-std::sin(angle), std::cos(angle), uniform(rng, -0.3, 0.3)} * 400.0;
        MovingBody const body{.bottom_mm = near_axis - motion * uniform(rng, 0.4, 0.9),
                              .motion_mm = motion,
                              .radius_mm = radius};
        contacts += agreesWithTheMarch(b, body, 0.05) ? 1 : 0;
    }
    EXPECT_GT(contacts, 40);
}

}  // namespace unbound
