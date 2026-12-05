/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/neck_form.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// neck_form.hpp against its Doxygen, on every suit: the fillet's relations to the proportions and
// the core yoke, the head's rest-point map, the helmet's sweep and the cut form's value and bounds.
// No share, gap or millimetre position is pinned; every expected value is recomputed from the
// relations the header states.
namespace unbound::render3d {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

using V3 = std::array<double, 3>;

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

V3 rfu(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

double dot(V3 const& a, V3 const& b) { return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]); }

V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }

double dist(V3 const& a, V3 const& b) { return std::sqrt(dot(sub(a, b), sub(a, b))); }

BodyPart corePart(suit::SuitType suit, BodyPartKind kind) {
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.kind == kind && part.side != BodySide::k_left) return part;
    }
    ADD_FAILURE() << "no such part";
    return {};
}

V3 restJoint(suit::SuitType suit, Bone bone) {
    return rfu(suitSkeleton(suit).joint[toUnderlying(bone)]);
}

V3 restPoint(suit::SuitType suit, V3 const& p, double head_pitch) {
    return neckHeadRestPoint(suit, p[0], p[1], p[2], head_pitch);
}

// The posed head joint `O` of neckHeadRestPoint's Doxygen.
V3 posedHeadJoint(suit::SuitType suit, double head_pitch) {
    V3 const n = restJoint(suit, Bone::k_neck);
    double const l = restJoint(suit, Bone::k_head)[2] - n[2];
    double const np = lookNeckPitch(head_pitch);
    return {n[0], n[1] - (std::sin(np) * l), n[2] + (std::cos(np) * l)};
}

// neckHeadRestPoint's Doxygen formula, recomputed.
V3 expectedRestPoint(suit::SuitType suit, V3 const& p, double head_pitch) {
    V3 const h = restJoint(suit, Bone::k_head);
    V3 const d = sub(p, posedHeadJoint(suit, head_pitch));
    double const c = std::cos(head_pitch);
    double const s = std::sin(head_pitch);
    return {h[0] + d[0], h[1] + dot(d, {0.0, c, s}), h[2] + dot(d, {0.0, -s, c})};
}

// The body point a head point resting at `rest` moves to at `head_pitch`: the inverse of the
// Doxygen formula.
V3 carried(suit::SuitType suit, V3 const& rest, double head_pitch) {
    V3 const e = sub(rest, restJoint(suit, Bone::k_head));
    double const c = std::cos(head_pitch);
    double const s = std::sin(head_pitch);
    V3 const o = posedHeadJoint(suit, head_pitch);
    return {o[0] + e[0], o[1] + (e[1] * c) - (e[2] * s), o[2] + (e[1] * s) + (e[2] * c)};
}

// The documented pitch list of helmetSweepOutsideMm, radians.
std::vector<double> sweepPitches() {
    std::vector<double> out;
    for (int i = 0;; ++i) {
        double const deg = k_look_neck_up_limit_deg - (i * k_neck_sweep_step_deg);
        if (deg < -k_look_neck_down_limit_deg) break;
        out.push_back(deg * k_look_degree);
    }
    out.push_back(-k_look_neck_down_limit_deg * k_look_degree);
    return out;
}

double recomputedSweep(suit::SuitType suit, V3 const& p) {
    double least = std::numeric_limits<double>::infinity();
    for (double const t : sweepPitches()) {
        V3 const q = restPoint(suit, p, t);
        least = std::min(least, helmetShellOutsideMm(suit, q[0], q[1], q[2]));
    }
    return least;
}

double sweep(suit::SuitType suit, V3 const& p) {
    return helmetSweepOutsideMm(suit, p[0], p[1], p[2]);
}

double form(suit::SuitType suit, V3 const& p) { return neckFormOutsideMm(suit, p[0], p[1], p[2]); }

// The exact signed distance to the round cone (spheres at a and b joined by their tangent cone).
double roundConeMm(NeckFillet const& f, V3 const& p) {
    V3 const ba = sub(f.b, f.a);
    double const l2 = dot(ba, ba);
    double const rr = f.radius_a - f.radius_b;
    double const a2 = l2 - (rr * rr);
    double const il2 = 1.0 / l2;
    V3 const pa = sub(p, f.a);
    double const y = dot(pa, ba);
    double const z = y - l2;
    V3 const w{(pa[0] * l2) - (ba[0] * y), (pa[1] * l2) - (ba[1] * y), (pa[2] * l2) - (ba[2] * y)};
    double const x2 = dot(w, w);
    double const y2 = y * y * l2;
    double const z2 = z * z * l2;
    double const k = (rr > 0.0 ? 1.0 : (rr < 0.0 ? -1.0 : 0.0)) * rr * rr * x2;
    if ((z > 0.0 ? 1.0 : -1.0) * a2 * z2 > k) return (std::sqrt(x2 + z2) * il2) - f.radius_b;
    if ((y > 0.0 ? 1.0 : -1.0) * a2 * y2 < k) return (std::sqrt(x2 + y2) * il2) - f.radius_a;
    return ((std::sqrt(x2 * a2 * il2) + (y * rr)) * il2) - f.radius_a;
}

double coneMm(suit::SuitType suit, V3 const& p) {
    return roundConeMm(neckFillet(suit), {std::fabs(p[0]), p[1], p[2]});
}

// A lattice of spacing `step` over the form's bounds grown by `margin`.
std::vector<V3> lattice(suit::SuitType suit, double step, double margin) {
    NeckFormBounds const b = neckFormBounds(suit);
    std::vector<V3> out;
    for (double x = b.low[0] - margin; x <= b.high[0] + margin; x += step) {
        for (double y = b.low[1] - margin; y <= b.high[1] + margin; y += step) {
            for (double z = b.low[2] - margin; z <= b.high[2] + margin; z += step) {
                out.push_back({x, y, z});
            }
        }
    }
    return out;
}

// The form's value on the 4 mm lattice of its bounds (grown by 8 mm), once per suit.
struct Sample {
    V3 p;
    double value;
};

std::vector<Sample> const& formLattice(suit::SuitType suit) {
    static std::array<std::vector<Sample>, 3> cache;
    std::vector<Sample>& out = cache[static_cast<std::size_t>(suit)];
    if (out.empty()) {
        for (V3 const& p : lattice(suit, 4.0, 8.0)) out.push_back({p, form(suit, p)});
    }
    return out;
}

// --- neckFillet ---

TEST(NeckFilletTest, TheEndsAndRadiiFollowTheProportions) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        auto const& p = suitGeometry(suit).body_proportions;
        double const r = mmOf(p.neck_radius);
        double const top = mmOf(p.yoke_bottom_up) + (2.0 * mmOf(p.yoke_half.up));
        NeckFillet const f = neckFillet(suit);
        EXPECT_NEAR(f.a[0], k_neck_fillet_out_share * r, 1e-6);
        EXPECT_NEAR(f.a[1], -k_neck_fillet_back_share * r, 1e-6);
        EXPECT_NEAR(f.a[2], top - (k_neck_fillet_sink_share * r), 1e-6);
        EXPECT_NEAR(f.radius_a, k_neck_fillet_radius_share * r, 1e-6);
        EXPECT_NEAR(f.b[0], k_neck_fillet_reach_share * mmOf(p.shoulder_half_width), 1e-6);
        EXPECT_NEAR(f.b[1], mmOf(p.yoke_forward), 1e-6);
        EXPECT_NEAR(f.b[2], mmOf(p.shoulder_up), 1e-6);
        EXPECT_NEAR(f.radius_b, k_neck_fillet_end_radius_share * r, 1e-6);
    }
}

TEST(NeckFilletTest, BothEndsLieInsideTheCoreYoke) {
    for (suit::SuitType const suit : k_suits) {
        BodyPart const yoke = corePart(suit, BodyPartKind::k_yoke);
        NeckFillet const f = neckFillet(suit);
        EXPECT_LT(bodyPartOutsideMm(yoke, f.a[0], f.a[1], f.a[2]), 0.0) << static_cast<int>(suit);
        EXPECT_LT(bodyPartOutsideMm(yoke, f.b[0], f.b[1], f.b[2]), 0.0) << static_cast<int>(suit);
    }
}

TEST(NeckFilletTest, TheNeckEndIsTheWiderEnd) {
    for (suit::SuitType const suit : k_suits) {
        NeckFillet const f = neckFillet(suit);
        EXPECT_GT(f.radius_a, f.radius_b) << static_cast<int>(suit);
    }
}

TEST(NeckFilletTest, EverySizeGrowsFromTheLightToTheHeavy) {
    for (std::size_t i = 0; i + 1 < k_suits.size(); ++i) {
        NeckFillet const small = neckFillet(k_suits[i]);
        NeckFillet const large = neckFillet(k_suits[i + 1]);
        EXPECT_LT(small.radius_a, large.radius_a) << i;
        EXPECT_LT(small.radius_b, large.radius_b) << i;
        EXPECT_LT(small.a[0], large.a[0]) << i;
        EXPECT_LT(small.b[0], large.b[0]) << i;
    }
}

TEST(NeckFilletTest, AskingTwiceGivesTheSameFillet) {
    for (suit::SuitType const suit : k_suits) {
        NeckFillet const a = neckFillet(suit);
        NeckFillet const b = neckFillet(suit);
        EXPECT_EQ(a.a, b.a);
        EXPECT_EQ(a.b, b.b);
        EXPECT_EQ(a.radius_a, b.radius_a);
        EXPECT_EQ(a.radius_b, b.radius_b);
    }
}

// --- neckHeadRestPoint ---

// Points around the head and neck of `suit`.
std::vector<V3> headPoints(suit::SuitType suit) {
    V3 const h = restJoint(suit, Bone::k_head);
    std::vector<V3> out;
    for (double const dr : {-60.0, 0.0, 45.0}) {
        for (double const df : {-80.0, 0.0, 70.0}) {
            for (double const du : {-90.0, 0.0, 120.0})
                out.push_back({h[0] + dr, h[1] + df, h[2] + du});
        }
    }
    return out;
}

TEST(NeckHeadRestPointTest, AtALevelLookIsThePointItself) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : headPoints(suit)) {
            V3 const q = restPoint(suit, p, 0.0);
            for (std::size_t k = 0; k < 3; ++k) EXPECT_NEAR(q[k], p[k], 1e-6);
        }
    }
}

TEST(NeckHeadRestPointTest, FollowsTheDocumentedMapLookingUpDownAndAtBothLimits) {
    // Up (the neck stays), down (the neck pitches too), and both limits.
    std::array<double, 4> const pitches{0.4, -0.4, k_look_neck_up_limit, -k_look_neck_down_limit};
    for (suit::SuitType const suit : k_suits) {
        for (double const t : pitches) {
            SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " pitch " << t);
            for (V3 const& p : headPoints(suit)) {
                V3 const q = restPoint(suit, p, t);
                V3 const e = expectedRestPoint(suit, p, t);
                for (std::size_t k = 0; k < 3; ++k) EXPECT_NEAR(q[k], e[k], 1e-6);
            }
        }
    }
}

TEST(NeckHeadRestPointTest, TheCarriedPointMapsBackToItsRestPoint) {
    for (suit::SuitType const suit : k_suits) {
        for (double const t : {0.3, -0.6, k_look_neck_up_limit, -k_look_neck_down_limit}) {
            for (V3 const& rest : headPoints(suit)) {
                V3 const back = restPoint(suit, carried(suit, rest, t), t);
                for (std::size_t k = 0; k < 3; ++k) EXPECT_NEAR(back[k], rest[k], 1e-6);
            }
        }
    }
}

// The tie to the pose: a head-rigid point posed by the look rig (`lookPointOffset`, the sagittal
// form of `torsoSkeletonPose`) with that head pitch and its neck pitch maps back to its rest point.
TEST(NeckHeadRestPointTest, APointPosedByTheLookRigMapsBackToItsRestPoint) {
    std::array<double, 6> const pitches{k_look_neck_up_limit,   0.6, 0.15, -0.3, -0.9,
                                        -k_look_neck_down_limit};
    for (suit::SuitType const suit : k_suits) {
        V3 const h = restJoint(suit, Bone::k_head);
        for (double const t : pitches) {
            LookPose const pose{.head_pitch = t, .neck_pitch = lookNeckPitch(t)};
            for (int const df : {-80, 0, 70}) {
                for (int const du : {-90, 0, 120}) {
                    FrameOffsetMm const rest{
                        .right = static_cast<I32>(std::lround(h[0])) * mm,
                        .forward = static_cast<I32>(std::lround(h[1]) + df) * mm,
                        .up = static_cast<I32>(std::lround(h[2]) + du) * mm};
                    LookOffset const posed = lookPointOffset(suit, pose, LookCarrier::k_head, rest);
                    V3 const back = neckHeadRestPoint(suit, mmOf(rest.right),
                                                      posed.forward.numerical_value_in(mm),
                                                      posed.up.numerical_value_in(mm), t);
                    SCOPED_TRACE(::testing::Message() << static_cast<int>(suit) << " pitch " << t
                                                      << " df " << df << " du " << du);
                    EXPECT_NEAR(back[0], mmOf(rest.right), 1e-6);
                    EXPECT_NEAR(back[1], mmOf(rest.forward), 1e-6);
                    EXPECT_NEAR(back[2], mmOf(rest.up), 1e-6);
                }
            }
        }
    }
}

TEST(NeckHeadRestPointTest, PreservesTheDistanceBetweenTwoPoints) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<V3> const points = headPoints(suit);
        for (double const t : {0.7, -0.9, -k_look_neck_down_limit}) {
            for (std::size_t i = 0; i + 1 < points.size(); ++i) {
                V3 const& p = points[i];
                V3 const& q = points[points.size() - 1 - i];
                EXPECT_NEAR(dist(restPoint(suit, p, t), restPoint(suit, q, t)), dist(p, q), 1e-6);
            }
        }
    }
}

// --- helmetSweepOutsideMm ---

// A point just inside the helmet shell's underside, straight below the core head's centre.
V3 chinUnderside(suit::SuitType suit) {
    V3 p = rfu(corePart(suit, BodyPartKind::k_head).a);
    EXPECT_LT(helmetShellOutsideMm(suit, p[0], p[1], p[2]), 0.0);
    while (helmetShellOutsideMm(suit, p[0], p[1], p[2] - 0.25) < 0.0) p[2] -= 0.25;
    return p;
}

TEST(HelmetSweepOutsideMmTest, IsNeverAboveTheShellAtThePointItself) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : headPoints(suit)) {
            EXPECT_LE(sweep(suit, p), helmetShellOutsideMm(suit, p[0], p[1], p[2]) + 1e-9);
        }
    }
}

TEST(HelmetSweepOutsideMmTest, IsEvenInRight) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : headPoints(suit)) {
            EXPECT_DOUBLE_EQ(sweep(suit, p), sweep(suit, {-p[0], p[1], p[2]}));
        }
    }
}

TEST(HelmetSweepOutsideMmTest, IsTheLeastShellValueOverTheDocumentedPitches) {
    for (suit::SuitType const suit : k_suits) {
        for (V3 const& p : headPoints(suit)) {
            EXPECT_NEAR(sweep(suit, p), recomputedSweep(suit, p), 1e-6);
        }
    }
}

TEST(HelmetSweepOutsideMmTest, IsNegativeUnderTheChinAtRestAndAtTheLookDownLimit) {
    for (suit::SuitType const suit : k_suits) {
        V3 const chin = chinUnderside(suit);
        EXPECT_LT(sweep(suit, chin), 0.0) << static_cast<int>(suit);
        V3 const down = carried(suit, chin, -k_look_neck_down_limit);
        EXPECT_LT(sweep(suit, down), 0.0) << static_cast<int>(suit);
    }
}

TEST(HelmetSweepOutsideMmTest, IsPositiveFarToTheSideOfTheHead) {
    for (suit::SuitType const suit : k_suits) {
        V3 const h = restJoint(suit, Bone::k_head);
        EXPECT_GT(sweep(suit, {h[0] + 300.0, h[1], h[2]}), 0.0) << static_cast<int>(suit);
    }
}

// --- neckFormOutsideMm ---

TEST(NeckFormOutsideMmTest, IsNeverBelowTheRoundConesDistance) {
    for (suit::SuitType const suit : k_suits) {
        for (Sample const& s : formLattice(suit)) ASSERT_GE(s.value, coneMm(suit, s.p) - 1e-6);
    }
}

TEST(NeckFormOutsideMmTest, EveryPointInsideKeepsTheGapToTheHelmetsSweep) {
    for (suit::SuitType const suit : k_suits) {
        for (Sample const& s : formLattice(suit)) {
            if (s.value > 0.0) continue;
            ASSERT_GE(sweep(suit, s.p), k_neck_fillet_gap_mm - 1e-9)
                << s.p[0] << ", " << s.p[1] << ", " << s.p[2];
        }
    }
}

TEST(NeckFormOutsideMmTest, IsNegativeSomewhereOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        int inside = 0;
        for (Sample const& s : formLattice(suit)) inside += s.value < 0.0 ? 1 : 0;
        EXPECT_GT(inside, 0) << static_cast<int>(suit);
    }
}

TEST(NeckFormOutsideMmTest, IsEvenInRight) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<Sample> const& samples = formLattice(suit);
        for (std::size_t i = 0; i < samples.size(); i += 7) {
            V3 const& p = samples[i].p;
            ASSERT_DOUBLE_EQ(samples[i].value, form(suit, {-p[0], p[1], p[2]}));
        }
    }
}

TEST(NeckFormOutsideMmTest, BeyondTwiceTheBlendFromTheConeIsTheConesDistance) {
    for (suit::SuitType const suit : k_suits) {
        int far = 0;
        for (V3 const& p : lattice(suit, 10.0, 70.0)) {
            double const c = coneMm(suit, p);
            if (c < (2.0 * k_neck_fillet_blend_mm) + 1e-6) continue;
            ++far;
            ASSERT_NEAR(form(suit, p), c, 1e-6);
        }
        EXPECT_GT(far, 0) << static_cast<int>(suit);
    }
}

// --- neckFormBounds ---

TEST(NeckFormBoundsTest, HoldsEveryPointInsideTheForm) {
    for (suit::SuitType const suit : k_suits) {
        NeckFormBounds const b = neckFormBounds(suit);
        for (Sample const& s : formLattice(suit)) {
            if (s.value > 0.0) continue;
            for (std::size_t k = 0; k < 3; ++k) {
                ASSERT_GE(s.p[k], b.low[k] - 1e-9);
                ASSERT_LE(s.p[k], b.high[k] + 1e-9);
            }
        }
    }
}

TEST(NeckFormBoundsTest, AreTheConeEndsGrownByTheirRadiiJoinedWithTheMirror) {
    for (suit::SuitType const suit : k_suits) {
        NeckFillet const f = neckFillet(suit);
        NeckFormBounds const b = neckFormBounds(suit);
        double const outer = std::max(f.a[0] + f.radius_a, f.b[0] + f.radius_b);
        EXPECT_NEAR(b.high[0], outer, 1e-9);
        EXPECT_NEAR(b.low[0], -b.high[0], 1e-9);
        for (std::size_t k = 1; k < 3; ++k) {
            EXPECT_NEAR(b.low[k], std::min(f.a[k] - f.radius_a, f.b[k] - f.radius_b), 1e-9);
            EXPECT_NEAR(b.high[k], std::max(f.a[k] + f.radius_a, f.b[k] + f.radius_b), 1e-9);
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
