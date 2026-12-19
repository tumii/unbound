/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// Test contract for anatomy.hpp: the host rule, the undersuit's containment and the helmet shell,
// all as relations; no table literal.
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

// --- hasAnatomy ---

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

TEST(AnatomyHostTest, TheNeckEndNarrowsToItsShareOfTheHelmetHalfWidth) {
    for (suit::SuitType const suit : k_suit_types) {
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        std::span<BodyPart const> const core = suitCoreBody(suit);
        int necks = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind != BodyPartKind::k_neck) continue;
            ++necks;
            BodyPart expected = core[i];
            expected.end_radius = std::min(
                p.neck_radius, p.helmet_half.right * k_neck_end_numerator / k_neck_end_denominator);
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

// --- undersuitOutsideMm ---

// On a 5 mm lattice over each anatomy part's drawn part grown by 10 mm: the undersuit is its host
// and lies in the drawn part.
TEST(UndersuitOutsideMmTest, IsTheHostAndFitsTheDrawnPart) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        std::span<BodyPart const> const core = suitCoreBody(suit);
        std::span<BodyPart const> const drawn = suitBody(suit);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (!hasAnatomy(core[i].kind)) continue;
            SCOPED_TRACE(i);
            BodyPart const host = anatomyHost(suit, i);
            int outside_drawn = 0;
            int not_host = 0;
            forLattice(boundsOf(drawn[i]), 10.0, 5.0, [&](P3 const& q) {
                double const u = undersuitOutsideMm(suit, i, q[0], q[1], q[2]);
                if (u < 0.0 && outsideOf(drawn[i], q) > 0.0) ++outside_drawn;
                if (std::fabs(u - outsideOf(host, q)) > 1e-9) ++not_host;
            });
            EXPECT_EQ(outside_drawn, 0);
            EXPECT_EQ(not_host, 0);
        }
    }
}

// --- anatomyHost, undersuitOutsideMm for a gender ---

TEST(GenderAnatomyHostTest, TheMaleHostIsTheGenderlessHost) {
    for (suit::SuitType const suit : k_suit_types) {
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            EXPECT_EQ(anatomyHost(suit, Gender::k_male, i), anatomyHost(suit, i))
                << suit::name(suit) << " " << i;
        }
    }
}

TEST(GenderAnatomyHostTest, TheMaleUndersuitIsTheGenderlessUndersuit) {
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const core = suitCoreBody(suit);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (!hasAnatomy(core[i].kind)) continue;
            int differ = 0;
            forLattice(boundsOf(core[i]), 10.0, 10.0, [&](P3 const& q) {
                if (undersuitOutsideMm(suit, Gender::k_male, i, q[0], q[1], q[2]) !=
                    undersuitOutsideMm(suit, i, q[0], q[1], q[2])) {
                    ++differ;
                }
            });
            EXPECT_EQ(differ, 0) << suit::name(suit) << " " << i;
        }
    }
}

TEST(GenderAnatomyHostTest, TheFemaleHostIsTheFemaleCorePartForEveryKindButNeckAndPelvis) {
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const core = genderCoreBody(suit, Gender::k_female);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind == BodyPartKind::k_neck || core[i].kind == BodyPartKind::k_pelvis) {
                continue;
            }
            EXPECT_EQ(anatomyHost(suit, Gender::k_female, i), core[i])
                << suit::name(suit) << " " << i;
        }
    }
}

TEST(GenderAnatomyHostTest, TheFemaleNeckEndIsClampedByTheHelmetRule) {
    for (suit::SuitType const suit : k_suit_types) {
        BodyProportions const& p = genderProportions(suit, Gender::k_female);
        std::span<BodyPart const> const core = genderCoreBody(suit, Gender::k_female);
        int necks = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind != BodyPartKind::k_neck) continue;
            ++necks;
            BodyPart expected = core[i];
            expected.end_radius =
                std::min(core[i].end_radius,
                         p.helmet_half.right * k_neck_end_numerator / k_neck_end_denominator);
            BodyPart const host = anatomyHost(suit, Gender::k_female, i);
            EXPECT_EQ(host, expected) << suit::name(suit);
            EXPECT_LT(host.end_radius, p.helmet_half.right) << suit::name(suit);
        }
        EXPECT_EQ(necks, 1);
    }
}

TEST(GenderAnatomyHostTest, TheFemalePelvisBottomIsAtMostTheHipHalfWidth) {
    for (suit::SuitType const suit : k_suit_types) {
        BodyProportions const& p = genderProportions(suit, Gender::k_female);
        std::span<BodyPart const> const core = genderCoreBody(suit, Gender::k_female);
        int pelvises = 0;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (core[i].kind != BodyPartKind::k_pelvis) continue;
            ++pelvises;
            MilliMeterI32 const bottom = core[i].taper_bottom_half_right > 0 * mm
                                             ? core[i].taper_bottom_half_right
                                             : core[i].half_extents.right;
            BodyPart expected = core[i];
            expected.taper_bottom_half_right = std::min(bottom, p.hip_half_width);
            EXPECT_EQ(anatomyHost(suit, Gender::k_female, i), expected) << suit::name(suit);
        }
        EXPECT_EQ(pelvises, 1);
    }
}

TEST(GenderAnatomyHostTest, EveryFemaleHostIsContainedInItsFemaleCorePart) {
    for (suit::SuitType const suit : k_suit_types) {
        std::span<BodyPart const> const core = genderCoreBody(suit, Gender::k_female);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (!hasAnatomy(core[i].kind)) continue;
            BodyPart const host = anatomyHost(suit, Gender::k_female, i);
            int bad = 0;
            forLattice(boundsOf(core[i]), 10.0, 5.0, [&](P3 const& q) {
                if (outsideOf(host, q) <= 0.0 && outsideOf(core[i], q) > 1e-9) ++bad;
            });
            EXPECT_EQ(bad, 0) << suit::name(suit) << " part " << i;
        }
    }
}

// On a 5 mm lattice over each female drawn part grown by 10 mm: the female undersuit is its host
// and lies in the female drawn part.
TEST(GenderUndersuitOutsideMmTest, TheFemaleUndersuitIsTheHostAndFitsTheFemaleDrawnPart) {
    for (suit::SuitType const suit : k_suit_types) {
        SCOPED_TRACE(suit::name(suit));
        std::span<BodyPart const> const core = genderCoreBody(suit, Gender::k_female);
        std::span<BodyPart const> const drawn = genderBody(suit, Gender::k_female);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (!hasAnatomy(core[i].kind)) continue;
            SCOPED_TRACE(i);
            BodyPart const host = anatomyHost(suit, Gender::k_female, i);
            int outside_drawn = 0;
            int not_host = 0;
            int inside = 0;
            forLattice(boundsOf(drawn[i]), 10.0, 5.0, [&](P3 const& q) {
                double const u = undersuitOutsideMm(suit, Gender::k_female, i, q[0], q[1], q[2]);
                if (u < 0.0) ++inside;
                if (u < 0.0 && outsideOf(drawn[i], q) > 0.0) ++outside_drawn;
                if (std::fabs(u - outsideOf(host, q)) > 1e-9) ++not_host;
            });
            EXPECT_GT(inside, 0);
            EXPECT_EQ(outside_drawn, 0);
            EXPECT_EQ(not_host, 0);
        }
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
        ASSERT_EQ(optics.size(), 2 * armorLayout(suit).eyes_per_side) << suit::name(suit);
        for (std::size_t i = 0; i < optics.size(); ++i) {
            P3 const c = rfu(optics[i].center);
            double const v = helmetShellOutsideMm(suit, c[0], c[1], c[2]);
            EXPECT_GE(v, -r) << suit::name(suit) << " " << i;
            EXPECT_LE(v, r / 2.0) << suit::name(suit) << " " << i;
        }
    }
}

}  // namespace
}  // namespace unbound
