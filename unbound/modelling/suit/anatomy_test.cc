#include "unbound/modelling/suit/anatomy.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <span>
#include <vector>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/muscle.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// Test contract for anatomy.hpp and muscle.hpp: the host rule, the muscle seat
// rule, the undersuit's containment and the helmet shell, all as relations; no table literal.
namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suit_types = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

using P3 = std::array<double, 3>;

P3 rfu(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }

double outsideOf(BodyPart const& part, P3 const& p) {
    return bodyPartOutsideMm(part, p[0], p[1], p[2]);
}

struct Bounds {
    P3 lo;
    P3 hi;
};

// The axis-aligned bounds of a part's solid (body frame, mm).
Bounds boundsOf(BodyPart const& part) {
    P3 const a = rfu(part.a);
    switch (part.shape) {
        case BodyPartShape::k_sphere: {
            double const r = mmOf(part.radius);
            return {{a[0] - r, a[1] - r, a[2] - r}, {a[0] + r, a[1] + r, a[2] + r}};
        }
        case BodyPartShape::k_ellipsoid: {
            P3 const h = rfu(part.half_extents);
            return {{a[0] - h[0], a[1] - h[1], a[2] - h[2]},
                    {a[0] + h[0], a[1] + h[1], a[2] + h[2]}};
        }
        case BodyPartShape::k_capsule: {
            P3 const b = rfu(part.b);
            double const ra = mmOf(part.radius);
            double const rb = mmOf(part.end_radius);
            Bounds out{};
            for (int k = 0; k < 3; ++k) {
                out.lo[k] = std::min(a[k] - ra, b[k] - rb);
                out.hi[k] = std::max(a[k] + ra, b[k] + rb);
            }
            return out;
        }
        case BodyPartShape::k_box: {
            P3 const h = rfu(part.half_extents);
            double const w = std::max(h[0], mmOf(part.taper_bottom_half_right));
            return {{a[0] - w, a[1] - h[1], a[2] - h[2]}, {a[0] + w, a[1] + h[1], a[2] + h[2]}};
        }
    }
    return {a, a};
}

Bounds unite(Bounds const& x, Bounds const& y) {
    Bounds out{};
    for (int k = 0; k < 3; ++k) {
        out.lo[k] = std::min(x.lo[k], y.lo[k]);
        out.hi[k] = std::max(x.hi[k], y.hi[k]);
    }
    return out;
}

// Every point of a `step` lattice over `b` grown by `grow` on every side.
void forLattice(Bounds const& b, double grow, double step,
                std::function<void(P3 const&)> const& f) {
    for (double x = b.lo[0] - grow; x <= b.hi[0] + grow; x += step) {
        for (double y = b.lo[1] - grow; y <= b.hi[1] + grow; y += step) {
            for (double z = b.lo[2] - grow; z <= b.hi[2] + grow; z += step) f({x, y, z});
        }
    }
}

bool isCentreHost(BodyPartKind kind) {
    return kind == BodyPartKind::k_chest || kind == BodyPartKind::k_abdomen ||
           kind == BodyPartKind::k_pelvis;
}

// The body axis (0 right, 1 forward, 2 up) a seat direction runs along.
int seatAxis(SeatDirection seat) {
    switch (seat) {
        case SeatDirection::k_out:
        case SeatDirection::k_in:
            return 0;
        case SeatDirection::k_front:
        case SeatDirection::k_back:
            return 1;
        case SeatDirection::k_up:
        case SeatDirection::k_down:
            break;
    }
    return 2;
}

// The proud height `h` of the documented seat rule (mm, real).
double proudHeight(suit::SuitType suit, MuscleSpec const& spec) {
    BodyPartKind const kind = spec.host;
    MilliMeterI32 const inflation = suitGeometry(suit).body_proportions.inflation;
    return static_cast<double>(spec.proud_percent) * muscleReliefPercent(suit) *
           mmOf(drawnInflation(kind, inflation)) / 10000.0;
}

// --- muscleReliefPercent, hasAnatomy ---

TEST(MuscleReliefPercentTest, TheLightIsLeanestAndTheMediumAtLeastAsStrongAsTheHeavy) {
    EXPECT_LT(muscleReliefPercent(suit::SuitType::k_light),
              muscleReliefPercent(suit::SuitType::k_heavy));
    EXPECT_LE(muscleReliefPercent(suit::SuitType::k_heavy),
              muscleReliefPercent(suit::SuitType::k_medium));
}

TEST(HasAnatomyTest, IsTrueExactlyForTheDocumentedKinds) {
    std::array<BodyPartKind, 9> const with = {
        BodyPartKind::k_neck,    BodyPartKind::k_yoke,   BodyPartKind::k_chest,
        BodyPartKind::k_abdomen, BodyPartKind::k_pelvis, BodyPartKind::k_upper_arm,
        BodyPartKind::k_forearm, BodyPartKind::k_thigh,  BodyPartKind::k_shin};
    for (auto k = toUnderlying(BodyPartKind::k_head); k <= toUnderlying(BodyPartKind::k_foot);
         ++k) {
        auto const kind = static_cast<BodyPartKind>(k);
        bool const expected = std::find(with.begin(), with.end(), kind) != with.end();
        EXPECT_EQ(hasAnatomy(kind), expected) << static_cast<int>(k);
    }
}

// --- anatomyHost ---

TEST(AnatomyHostTest, IsTheCorePartForEveryKindButNeckAndPelvis) {
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const core = suitCoreBody(suit);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind == BodyPartKind::k_neck || core[i].kind == BodyPartKind::k_pelvis) {
                continue;
            }
            EXPECT_EQ(anatomyHost(suit, i), core[i]) << suit::name(suit) << " " << i;
        }
    }
}

TEST(AnatomyHostTest, TheNeckEndNarrowsToSevenTenthsOfTheHelmetHalfWidth) {
    for (suit::SuitType const suit : k_suit_types) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        std::span<BodyPart const> const core = suitCoreBody(suit);
        int necks = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind != BodyPartKind::k_neck) continue;
            ++necks;
            BodyPart expected = core[i];
            expected.end_radius = std::min(p.neck_radius, p.helmet_half.right * 7 / 10);
            BodyPart const host = anatomyHost(suit, i);
            EXPECT_EQ(host, expected) << suit::name(suit);
            EXPECT_LT(host.end_radius, p.helmet_half.right) << suit::name(suit);
        }
        EXPECT_EQ(necks, 1);
    }
}

TEST(AnatomyHostTest, ThePelvisBottomIsAtMostTheHipHalfWidth) {
    for (suit::SuitType const suit : k_suit_types) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        std::span<BodyPart const> const core = suitCoreBody(suit);
        int pelvises = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind != BodyPartKind::k_pelvis) continue;
            ++pelvises;
            MilliMeterI32 const bottom = core[i].taper_bottom_half_right > 0 * mm
                                             ? core[i].taper_bottom_half_right
                                             : core[i].half_extents.right;
            BodyPart expected = core[i];
            expected.taper_bottom_half_right = std::min(bottom, p.hip_half_width);
            BodyPart const host = anatomyHost(suit, i);
            EXPECT_EQ(host, expected) << suit::name(suit);
            EXPECT_LE(host.taper_bottom_half_right, p.hip_half_width) << suit::name(suit);
        }
        EXPECT_EQ(pelvises, 1);
    }
}

TEST(AnatomyHostTest, EveryHostIsContainedInItsCorePart) {
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const core = suitCoreBody(suit);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (!hasAnatomy(core[i].kind)) continue;
            BodyPart const host = anatomyHost(suit, i);
            int bad = 0;
            forLattice(boundsOf(core[i]), 10.0, 5.0, [&](P3 const& q) {
                if (outsideOf(host, q) <= 0.0 && outsideOf(core[i], q) > 1e-9) ++bad;
            });
            EXPECT_EQ(bad, 0) << suit::name(suit) << " part " << i;
        }
    }
}

// --- muscleSolids ---

// The documented solid count of `specs` on a suit: one `k_center` solid for a centre-host row whose
// anchor right percent is 0, a pair otherwise.
std::size_t documentedSolidCount() {
    std::size_t n = 0;
    for (MuscleSpec const& spec : k_muscle_specs) {
        n += isCentreHost(spec.host) && spec.anchor_percent[0] == 0 ? 1 : 2;
    }
    return n;
}

TEST(MuscleSolidsTest, ThirtyOneSolidsInMuscleOrderWithTheDocumentedSides) {
    EXPECT_EQ(documentedSolidCount(), 31u);
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<MuscleSolid> const solids = muscleSolids(suit);
        ASSERT_EQ(solids.size(), 31u);
        std::size_t at = 0;
        for (MuscleSpec const& spec : k_muscle_specs) {
            SCOPED_TRACE(static_cast<int>(spec.muscle));
            ASSERT_LT(at, solids.size());
            if (isCentreHost(spec.host) && spec.anchor_percent[0] == 0) {
                EXPECT_EQ(solids[at].muscle, spec.muscle);
                EXPECT_EQ(solids[at].side, BodySide::k_center);
                ++at;
                continue;
            }
            ASSERT_LT(at + 1, solids.size());
            EXPECT_EQ(solids[at].muscle, spec.muscle);
            EXPECT_EQ(solids[at + 1].muscle, spec.muscle);
            EXPECT_EQ(solids[at].side, BodySide::k_left);
            EXPECT_EQ(solids[at + 1].side, BodySide::k_right);
            at += 2;
        }
        EXPECT_EQ(at, solids.size());
    }
}

TEST(MuscleSolidsTest, EverySolidIsAnEllipsoidOfItsHostsKindOnAHostOfThatSide) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        std::span<BodyPart const> const core = suitCoreBody(suit);
        for (MuscleSolid const& s : muscleSolids(suit)) {
            MuscleSpec const& spec = k_muscle_specs[toUnderlying(s.muscle)];
            EXPECT_EQ(s.solid.shape, BodyPartShape::k_ellipsoid);
            EXPECT_EQ(s.solid.kind, spec.host);
            ASSERT_LT(s.host_index, core.size());
            EXPECT_EQ(core[s.host_index].kind, spec.host);
            BodySide const host_side = isCentreHost(spec.host) ? BodySide::k_center : s.side;
            EXPECT_EQ(core[s.host_index].side, host_side);
        }
    }
}

TEST(MuscleSolidsTest, ALeftSolidIsItsRightTwinMirroredAndACentreSolidSitsOnTheMirrorPlane) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<MuscleSolid> const solids = muscleSolids(suit);
        for (std::size_t i = 0; i < solids.size(); ++i) {
            MuscleSolid const& s = solids[i];
            if (s.side == BodySide::k_center) {
                EXPECT_EQ(s.solid.a.right, 0 * mm) << i;
                continue;
            }
            if (s.side != BodySide::k_left) continue;
            ASSERT_LT(i + 1, solids.size());
            MuscleSolid const& twin = solids[i + 1];
            ASSERT_EQ(twin.side, BodySide::k_right) << i;
            EXPECT_EQ(s.solid.a, mirroredAcrossRight(twin.solid.a)) << i;
            EXPECT_EQ(s.solid.half_extents, twin.solid.half_extents) << i;
            EXPECT_EQ(s.solid.kind, twin.solid.kind) << i;
            EXPECT_DOUBLE_EQ(s.blend_mm, twin.blend_mm) << i;
        }
    }
}

TEST(MuscleSolidsTest, EachApexLiesOutsideItsHostByItsProudHeight) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        for (MuscleSolid const& s : muscleSolids(suit)) {
            MuscleSpec const& spec = k_muscle_specs[toUnderlying(s.muscle)];
            double const h = proudHeight(suit, spec);
            EXPECT_GT(h, 0.0);
            EXPECT_NEAR(outsideOf(anatomyHost(suit, s.host_index), s.apex), h, 1e-3)
                << "muscle " << static_cast<int>(s.muscle) << " side " << static_cast<int>(s.side);
        }
    }
}

TEST(MuscleSolidsTest, EachCentreIsInsideItsHostAndTheSeatSemiAxisExceedsTheProudHeight) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        for (MuscleSolid const& s : muscleSolids(suit)) {
            SCOPED_TRACE(static_cast<int>(s.muscle));
            MuscleSpec const& spec = k_muscle_specs[toUnderlying(s.muscle)];
            EXPECT_LT(outsideOf(anatomyHost(suit, s.host_index), rfu(s.solid.a)), 0.0);
            EXPECT_GT(rfu(s.solid.half_extents)[seatAxis(spec.seat)], proudHeight(suit, spec));
        }
    }
}

TEST(MuscleSolidsTest, TwoCallsAreEqual) {
    for (suit::SuitType const suit : k_suit_types) {
        std::vector<MuscleSolid> const first = muscleSolids(suit);
        std::vector<MuscleSolid> const second = muscleSolids(suit);
        ASSERT_EQ(first.size(), second.size());
        for (std::size_t i = 0; i < first.size(); ++i) {
            EXPECT_EQ(first[i].muscle, second[i].muscle) << i;
            EXPECT_EQ(first[i].side, second[i].side) << i;
            EXPECT_EQ(first[i].host_index, second[i].host_index) << i;
            EXPECT_EQ(first[i].solid, second[i].solid) << i;
            EXPECT_EQ(first[i].blend_mm, second[i].blend_mm) << i;
            EXPECT_EQ(first[i].apex, second[i].apex) << i;
        }
    }
}

// --- undersuitOutsideMm ---

// A3 and the blend clause on a 5 mm lattice over each anatomy part's drawn part grown by 10 mm:
// the undersuit lies in the drawn part, contains its host, and equals the host away from muscles.
TEST(UndersuitOutsideMmTest, ContainsTheHostFitsTheDrawnPartAndIsTheHostAwayFromMuscles) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        std::span<BodyPart const> const core = suitCoreBody(suit);
        std::span<BodyPart const> const drawn = suitBody(suit);
        std::vector<MuscleSolid> const solids = muscleSolids(suit);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (!hasAnatomy(core[i].kind)) continue;
            SCOPED_TRACE(i);
            BodyPart const host = anatomyHost(suit, i);
            std::vector<MuscleSolid> own;
            for (MuscleSolid const& s : solids) {
                if (s.host_index == i) own.push_back(s);
            }
            int outside_drawn = 0;
            int host_not_inside = 0;
            int far_not_host = 0;
            int far_points = 0;
            forLattice(boundsOf(drawn[i]), 10.0, 5.0, [&](P3 const& q) {
                double const u = undersuitOutsideMm(suit, i, q[0], q[1], q[2]);
                double const f = outsideOf(host, q);
                if (u < 0.0 && outsideOf(drawn[i], q) > 0.0) ++outside_drawn;
                if (f <= 0.0 && u > 0.0) ++host_not_inside;
                bool far = true;
                for (MuscleSolid const& s : own) {
                    far = far && outsideOf(s.solid, q) - f >= s.blend_mm;
                }
                if (far) {
                    ++far_points;
                    if (std::fabs(u - f) > 1e-9) ++far_not_host;
                }
            });
            EXPECT_EQ(outside_drawn, 0);
            EXPECT_EQ(host_not_inside, 0);
            EXPECT_GT(far_points, 0);
            EXPECT_EQ(far_not_host, 0);
        }
    }
}

TEST(UndersuitOutsideMmTest, EveryMuscleApexShowsOnItsPartsUndersuit) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        for (MuscleSolid const& s : muscleSolids(suit)) {
            EXPECT_LE(undersuitOutsideMm(suit, s.host_index, s.apex[0], s.apex[1], s.apex[2]), 0.5)
                << static_cast<int>(s.muscle) << " side " << static_cast<int>(s.side);
        }
    }
}

TEST(UndersuitOutsideMmTest, APartWithoutMusclesIsItsHost) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        std::span<BodyPart const> const core = suitCoreBody(suit);
        std::vector<MuscleSolid> const solids = muscleSolids(suit);
        int checked = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind != BodyPartKind::k_neck && core[i].kind != BodyPartKind::k_yoke) {
                continue;
            }
            for (MuscleSolid const& s : solids) EXPECT_NE(s.host_index, i);
            ++checked;
            BodyPart const host = anatomyHost(suit, i);
            forLattice(boundsOf(host), 20.0, 7.0, [&](P3 const& q) {
                EXPECT_NEAR(undersuitOutsideMm(suit, i, q[0], q[1], q[2]), outsideOf(host, q),
                            1e-9);
            });
        }
        EXPECT_EQ(checked, 2);
    }
}

// --- helmetShellOutsideMm, helmetEnvelopeOutsideMm ---

Bounds helmetBounds(suit::SuitType suit) {
    MilliMeterI32 const inflation = suitGeometry(suit).body_proportions.inflation;
    std::span<BodyPart const> const core = suitCoreBody(suit);
    Bounds b{};
    bool first = true;
    for (BodyPart const& part : core) {
        if (part.kind != BodyPartKind::k_head && part.kind != BodyPartKind::k_jaw) continue;
        Bounds const grown = boundsOf(inflatedPart(part, inflation));
        b = first ? grown : unite(b, grown);
        first = false;
    }
    return b;
}

TEST(HelmetShellOutsideMmTest, TheShellHoldsTheCoreHeadAndJawAndLiesInsideTheEnvelope) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<BodyPart> core_head;
        for (BodyPart const& part : suitCoreBody(suit)) {
            if (part.kind == BodyPartKind::k_head || part.kind == BodyPartKind::k_jaw) {
                core_head.push_back(part);
            }
        }
        ASSERT_EQ(core_head.size(), 2u);
        int shell_outside_envelope = 0;
        int core_outside_shell = 0;
        int inside_shell = 0;
        forLattice(helmetBounds(suit), 10.0, 5.0, [&](P3 const& q) {
            double const shell = helmetShellOutsideMm(suit, q[0], q[1], q[2]);
            double const envelope = helmetEnvelopeOutsideMm(suit, q[0], q[1], q[2]);
            if (shell <= 0.0) {
                ++inside_shell;
                if (envelope > 0.0) ++shell_outside_envelope;
            }
            for (BodyPart const& part : core_head) {
                if (outsideOf(part, q) <= 0.0 && shell > 0.0) ++core_outside_shell;
            }
        });
        EXPECT_GT(inside_shell, 0);
        EXPECT_EQ(shell_outside_envelope, 0);
        EXPECT_EQ(core_outside_shell, 0);
    }
}

TEST(HelmetShellOutsideMmTest, EveryMeshOpticIsSeatedOnTheShell) {
    double const r = mmOf(k_eye_orb_radius);
    for (suit::SuitType const suit : k_suit_types) {
        std::span<EyeOrb const> const optics = suitHelmetOptics(suit);
        ASSERT_EQ(optics.size(), armorLayout(suit).helmet_optics) << suit::name(suit);
        for (std::size_t i = 0; i < optics.size(); ++i) {
            P3 const c = rfu(optics[i].center);
            double const v = helmetShellOutsideMm(suit, c[0], c[1], c[2]);
            EXPECT_GE(v, -r) << suit::name(suit) << " " << i;
            EXPECT_LE(v, r / 2.0) << suit::name(suit) << " " << i;
        }
    }
}

/// \brief The `k_pelvis` host's documented right reference at `anchor_up` percent: its half width
///   at the anchor's height `u_A = c + anchor_up / 100 * s` on the pelvis joint span `crotch_up ..
///   abdomen_joint_up` (`c` its centre, `s` its half length), linear from the box's bottom face to
///   its top face (real arithmetic).
double pelvisRightReference(suit::SuitType suit, BodyPart const& host, double anchor_up) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    double const low = mmOf(p.crotch_up);
    double const high = mmOf(p.abdomen_joint_up);
    double const anchor_height = ((low + high) / 2.0) + (anchor_up / 100.0 * (high - low) / 2.0);
    double const top = mmOf(host.half_extents.right);
    double const bottom = mmOf(host.taper_bottom_half_right);
    double const box_bottom = mmOf(host.a.up - host.half_extents.up);
    return bottom +
           ((top - bottom) * (anchor_height - box_bottom) / (2.0 * mmOf(host.half_extents.up)));
}

// A pelvis muscle's right semi-axis and, unless it
// is seated along right, its centre's right offset scale with the pelvis's half width at the
// anchor's height, not with its top face.
TEST(MuscleSolidsTest, PelvisMusclesUseThePelvisHalfWidthAtTheirAnchorHeight) {
    int checked = 0;
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        for (MuscleSolid const& s : muscleSolids(suit)) {
            MuscleSpec const& spec = k_muscle_specs[toUnderlying(s.muscle)];
            if (spec.host != BodyPartKind::k_pelvis || s.side == BodySide::k_left) continue;
            SCOPED_TRACE(static_cast<int>(s.muscle));
            BodyPart const host = anatomyHost(suit, s.host_index);
            ASSERT_GT(host.taper_bottom_half_right, 0 * mm);
            double const w = pelvisRightReference(suit, host, spec.anchor_percent[2]);
            EXPECT_LE(w, mmOf(host.half_extents.right));
            double const semi = std::max(1.0, spec.semi_percent[0] * w / 100.0);
            EXPECT_NEAR(mmOf(s.solid.half_extents.right), semi, 0.5 + 1e-9);
            if (seatAxis(spec.seat) != 0) {
                double const anchor_right =
                    mmOf(host.a.right) + (spec.anchor_percent[0] * w / 100.0);
                EXPECT_NEAR(mmOf(s.solid.a.right), anchor_right, 0.5 + 1e-9);
            }
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// A torso host's documented joint span `[lo, hi]` (mm).
std::array<double, 2> jointSpan(suit::SuitType suit, BodyPartKind kind) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    switch (kind) {
        case BodyPartKind::k_chest:
            return {mmOf(p.chest_joint_up), mmOf(p.shoulder_up)};
        case BodyPartKind::k_abdomen:
            return {mmOf(p.abdomen_joint_up), mmOf(p.chest_joint_up)};
        default:
            break;
    }
    return {mmOf(p.crotch_up), mmOf(p.abdomen_joint_up)};
}

// A torso host box's half size at height `u`: linear from `bottom` (or `top` when 0) at its bottom
// face to `top` at its top face (real arithmetic).
double sizeAt(BodyPart const& host, MilliMeterI32 top, MilliMeterI32 bottom, double u) {
    double const t = mmOf(top);
    double const b = bottom > 0 * mm ? mmOf(bottom) : t;
    double const low = mmOf(host.a.up - host.half_extents.up);
    return b + ((t - b) * (u - low) / (2.0 * mmOf(host.half_extents.up)));
}

// Every torso muscle (chest, abdomen, pelvis host) sits on its host's joint span: a horizontally
// seated solid's centre is at the anchor height of the span, its vertical semi-axis is its percent
// of the span's half length and its vertical extent lies inside the span within 1 mm; its right
// (seated out) or forward (seated front or back) semi-axis is its percent of the host's half width
// or half depth at the anchor height.
TEST(MuscleSolidsTest, TorsoMusclesSitOnTheirJointSpanAndFollowBothTapers) {
    int checked = 0;
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        for (MuscleSolid const& s : muscleSolids(suit)) {
            MuscleSpec const& spec = k_muscle_specs[toUnderlying(s.muscle)];
            if (!isCentreHost(spec.host) || s.side == BodySide::k_left) continue;
            SCOPED_TRACE(static_cast<int>(s.muscle));
            BodyPart const host = anatomyHost(suit, s.host_index);
            auto const [lo, hi] = jointSpan(suit, spec.host);
            double const c = (lo + hi) / 2.0;
            double const half = (hi - lo) / 2.0;
            double const u_a = c + (spec.anchor_percent[2] / 100.0 * half);
            double const centre_up = mmOf(s.solid.a.up);
            double const semi_up = mmOf(s.solid.half_extents.up);
            EXPECT_NEAR(semi_up, std::max(1.0, spec.semi_percent[2] * half / 100.0), 0.5 + 1e-9);
            EXPECT_GE(centre_up - semi_up, lo - 1.0);
            EXPECT_LE(centre_up + semi_up, hi + 1.0);
            int const axis = seatAxis(spec.seat);
            if (axis != 2) EXPECT_NEAR(centre_up, u_a, 0.5 + 1e-9);
            double const w =
                sizeAt(host, host.half_extents.right, host.taper_bottom_half_right, u_a);
            double const d =
                sizeAt(host, host.half_extents.forward, host.taper_bottom_half_forward, u_a);
            if (spec.seat == SeatDirection::k_out) {
                EXPECT_NEAR(mmOf(s.solid.half_extents.right),
                            std::max(1.0, spec.semi_percent[0] * w / 100.0), 0.5 + 1e-9);
            }
            if (spec.seat == SeatDirection::k_front || spec.seat == SeatDirection::k_back) {
                EXPECT_NEAR(mmOf(s.solid.half_extents.forward),
                            std::max(1.0, spec.semi_percent[1] * d / 100.0), 0.5 + 1e-9);
            }
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

}  // namespace
}  // namespace unbound
