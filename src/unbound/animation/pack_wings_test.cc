/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/pack_wings.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                                                suit::SuitType::k_heavy};

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
double mmOf(Length v) { return v.numerical_value_in(mm); }

V vecOf(std::array<double, 3> const& a) { return {a[0], a[1], a[2]}; }

double capsuleMm(V const& p, V const& a, V const& b, double r) {
    V const ab = b - a;
    double const len2 = dot(ab, ab);
    double t = len2 > 0.0 ? dot(p - a, ab) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return magnitude(p - (a + (ab * t))) - r;
}

// A grid over `bounds` grown by `pad` on every side, `n` samples per axis.
template <class F>
void forGrid(PackBounds const& bounds, double pad, int n, F&& f) {
    for (int i = 0; i <= n; ++i) {
        for (int j = 0; j <= n; ++j) {
            for (int k = 0; k <= n; ++k) {
                auto at = [&](int axis, int s) {
                    double const lo = bounds.low[axis] - pad;
                    double const hi = bounds.high[axis] + pad;
                    return lo + ((hi - lo) * s / n);
                };
                f(V{at(0, i), at(1, j), at(2, k)});
            }
        }
    }
}

// Whether the wings' carve may bind at `p`: inside or within `slack` of a firable rest column,
// within the stow gap plus `slack` of a stow solid, or within a shoulder cavity plus `slack`.
bool carveMayBind(suit::SuitType suit, std::vector<ExhaustRay> const& rays, V const& p,
                  double slack) {
    if (exhaustCarveMm(rays, p) > -slack) return true;
    for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
        for (std::size_t s = 0; s < stow.solid_count; ++s) {
            WeaponBoxPose mirrored = stow.solids[s];
            mirrored.center.x = -mirrored.center.x;
            mirrored.right.x = -mirrored.right.x;
            mirrored.up.x = -mirrored.up.x;
            mirrored.forward.x = -mirrored.forward.x;
            for (WeaponBoxPose const& box : {stow.solids[s], mirrored}) {
                if (weaponBoxOutsideMm(box, p) < mmOf(k_stow_gap) + slack) return true;
            }
        }
    }
    for (ThrusterGeometry const& pod : suitThrusters(suit)) {
        if (pod.role != ThrusterRole::k_shoulder) continue;
        V const c{mmOf(pod.center.right), mmOf(pod.center.forward), mmOf(pod.center.up)};
        if (magnitude(p - c) < mmOf(pod.radius) + k_pack_orb_gap_mm + slack) return true;
    }
    return false;
}

// Every stow solid of `suit` together with its mirror image (`right` negated).
std::vector<WeaponBoxPose> stowSolidsBothSides(suit::SuitType suit) {
    std::vector<WeaponBoxPose> out;
    for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
        for (std::size_t s = 0; s < stow.solid_count; ++s) {
            WeaponBoxPose mirrored = stow.solids[s];
            mirrored.center.x = -mirrored.center.x;
            mirrored.right.x = -mirrored.right.x;
            mirrored.up.x = -mirrored.up.x;
            mirrored.forward.x = -mirrored.forward.x;
            out.push_back(stow.solids[s]);
            out.push_back(mirrored);
        }
    }
    return out;
}

// A unit vector perpendicular to unit `d`.
V perpendicularTo(V const& d) {
    V const a = std::abs(d.x) < 0.9 ? V{1, 0, 0} : V{0, 1, 0};
    return normalized(cross(d, a));
}

// The 26 unit directions of the cube's faces, edges and corners.
std::vector<V> cubeDirections() {
    std::vector<V> out;
    for (int i = -1; i <= 1; ++i) {
        for (int j = -1; j <= 1; ++j) {
            for (int k = -1; k <= 1; ++k) {
                if (i != 0 || j != 0 || k != 0) {
                    out.push_back(normalized(V{1.0 * i, 1.0 * j, 1.0 * k}));
                }
            }
        }
    }
    return out;
}

// --- packShellOutsideMm: the stowed guns' gap ---

TEST(PackShellOutsideTest, NoPointNearAStowSolidIsInsideTheShell) {
    double const gap = mmOf(k_stow_gap) - 1.0;
    for (suit::SuitType const suit : k_suits) {
        std::size_t checked = 0;
        for (ArmLayoutStow const& stow : armLayoutStows(suit)) {
            for (std::size_t s = 0; s < stow.solid_count; ++s) {
                WeaponBoxPose const& box = stow.solids[s];
                V const c{mmOf(box.center.x), mmOf(box.center.y), mmOf(box.center.z)};
                std::array<V, 3> const axes{box.right, box.up, box.forward};
                std::array<double, 3> const half{mmOf(box.half_extents.x), mmOf(box.half_extents.y),
                                                 mmOf(box.half_extents.z)};
                // A 9 x 9 grid on every face of the box; each grid point `q` is moved `gap` out
                // along every normal of its normal cone (the face normal inside a face, a sweep
                // between the two face normals on an edge, over the octant at a corner), so each
                // sample lies exactly `gap` from the box (its Euclidean offset surface).
                for (int axis = 0; axis < 3; ++axis) {
                    int const u = (axis + 1) % 3;
                    int const v = (axis + 2) % 3;
                    for (double const side : {-1.0, 1.0}) {
                        for (int i = 0; i <= 8; ++i) {
                            for (int j = 0; j <= 8; ++j) {
                                std::array<double, 3> local{};
                                local[axis] = side;
                                local[u] = (i / 4.0) - 1.0;
                                local[v] = (j / 4.0) - 1.0;
                                V q = c;
                                for (int k = 0; k < 3; ++k)
                                    q = q + (axes[k] * (local[k] * half[k]));
                                // Weights 0, 0.5, 1 on each extreme axis, the face axis never 0.
                                for (int wu = 0; wu <= 2; ++wu) {
                                    for (int wv = 0; wv <= 2; ++wv) {
                                        bool const eu = std::abs(local[u]) == 1.0;
                                        bool const ev = std::abs(local[v]) == 1.0;
                                        if ((!eu && wu > 0) || (!ev && wv > 0)) continue;
                                        V n = axes[axis] * side;
                                        n = n + (axes[u] * (local[u] * wu / 2.0));
                                        n = n + (axes[v] * (local[v] * wv / 2.0));
                                        V const p = q + (normalized(n) * gap);
                                        ASSERT_NEAR(weaponBoxOutsideMm(box, p), gap, 1e-6)
                                            << "the sample is on the Euclidean offset";
                                        ++checked;
                                        EXPECT_GE(packShellOutsideMm(suit, p.x, p.y, p.z), 0.0)
                                            << suit::name(suit) << " stow solid " << s << " at "
                                            << p.x << ", " << p.y << ", " << p.z;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        EXPECT_GT(checked, 0U) << suit::name(suit);
    }
}

// --- packWingsOutsideMm ---

TEST(PackWingsOutsideTest, TheElbowKneeAndFootOfEveryBracketAreInsideWhereTheCarveDoesNotBind) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        for (PackBracket const& b : packBrackets(suit)) {
            for (std::array<double, 3> const& q : {b.elbow, b.knee, b.foot}) {
                if (carveMayBind(suit, rays, vecOf(q), k_wing_carve_round_mm / 4.0)) continue;
                EXPECT_LE(packWingsOutsideMm(suit, q[0], q[1], q[2]), 0.0) << suit::name(suit);
            }
        }
    }
}

TEST(PackWingsOutsideTest, NoFirableRestFlameEntersAWing) {
    for (suit::SuitType const suit : k_suits) {
        for (ExhaustRay const& ray : suitExhaustRays(suit)) {
            for (double along = 0.0; along <= ray.length; along += 10.0) {
                V const p = ray.origin + (ray.direction * along);
                EXPECT_GE(packWingsOutsideMm(suit, p.x, p.y, p.z), ray.radius_mm - 1e-3)
                    << suit::name(suit) << " pod " << ray.pod << " along " << along;
            }
        }
    }
}

TEST(PackWingsOutsideTest, IsMirrorSymmetricExactly) {
    for (suit::SuitType const suit : k_suits) {
        forGrid(packShellBounds(suit), 10.0, 14, [&](V const& p) {
            EXPECT_EQ(packWingsOutsideMm(suit, p.x, p.y, p.z),
                      packWingsOutsideMm(suit, -p.x, p.y, p.z))
                << suit::name(suit);
        });
    }
}

TEST(PackWingsOutsideTest, AFlameRunningPastAPostStaysClearThroughItsGroove) {
    std::size_t grooved = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<PackBracket> const brackets = packBrackets(suit);
        for (ExhaustRay const& ray : suitExhaustRays(suit)) {
            for (double along = 0.0; along <= ray.length; along += 5.0) {
                V const p = ray.origin + (ray.direction * along);
                for (PackBracket const& b : brackets) {
                    double const post =
                        std::min(capsuleMm(p, vecOf(b.elbow), vecOf(b.knee), b.radius_mm),
                                 capsuleMm(p, vecOf(b.knee), vecOf(b.foot), b.radius_mm));
                    if (post >= ray.radius_mm) continue;
                    ++grooved;
                    EXPECT_GE(packWingsOutsideMm(suit, p.x, p.y, p.z), ray.radius_mm - 1e-3)
                        << suit::name(suit) << " along " << along;
                }
            }
        }
    }
    if (grooved == 0) GTEST_SKIP() << "no firable rest flame passes within reach of a post";
}

TEST(PackWingsOutsideTest, EveryPointInsideAFirableRestColumnIsOutside) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        for (ExhaustRay const& ray : rays) {
            V const side = perpendicularTo(ray.direction);
            V const other = cross(ray.direction, side);
            for (double const share : {0.01, 0.25, 0.5, 0.75, 0.99}) {
                for (double const off : {0.5, 0.9}) {
                    for (V const& w : {side, side * -1.0, other, other * -1.0}) {
                        V const p = ray.origin + (ray.direction * (share * ray.length)) +
                                    (w * (off * ray.radius_mm));
                        ASSERT_GT(exhaustCarveMm(rays, p), 0.0);
                        EXPECT_GT(packWingsOutsideMm(suit, p.x, p.y, p.z), 0.0)
                            << suit::name(suit) << " pod " << ray.pod;
                        EXPECT_GT(packShellOutsideMm(suit, p.x, p.y, p.z), 0.0)
                            << suit::name(suit) << " pod " << ray.pod;
                    }
                }
            }
        }
    }
}

TEST(PackWingsOutsideTest, EveryPointWithinTheStowGapOfAStowSolidIsOutside) {
    double const gap = mmOf(k_stow_gap) - 1.0;
    for (suit::SuitType const suit : k_suits) {
        for (WeaponBoxPose const& box : stowSolidsBothSides(suit)) {
            V const c{mmOf(box.center.x), mmOf(box.center.y), mmOf(box.center.z)};
            std::array<V, 3> const axes{box.right, box.up, box.forward};
            std::array<double, 3> const half{mmOf(box.half_extents.x), mmOf(box.half_extents.y),
                                             mmOf(box.half_extents.z)};
            std::vector<V> samples{c};
            for (int axis = 0; axis < 3; ++axis) {
                for (double const sgn : {-1.0, 1.0}) {
                    V const face = c + (axes[axis] * (sgn * half[axis]));
                    samples.push_back(face);
                    samples.push_back(face + (axes[axis] * (sgn * gap * 0.9)));
                }
            }
            for (V const& p : samples) {
                ASSERT_LT(weaponBoxOutsideMm(box, p), gap);
                EXPECT_GT(packWingsOutsideMm(suit, p.x, p.y, p.z), 0.0) << suit::name(suit);
                EXPECT_GT(packShellOutsideMm(suit, p.x, p.y, p.z), 0.0) << suit::name(suit);
            }
        }
    }
}

TEST(PackWingsOutsideTest, EveryPointInAShoulderCavityIsOutside) {
    std::size_t orbs = 0;
    for (suit::SuitType const suit : k_suits) {
        for (ThrusterGeometry const& pod : suitThrusters(suit)) {
            if (pod.role != ThrusterRole::k_shoulder) continue;
            ++orbs;
            V const c{mmOf(pod.center.right), mmOf(pod.center.forward), mmOf(pod.center.up)};
            double const reach = mmOf(pod.radius) + k_pack_orb_gap_mm;
            EXPECT_GT(packWingsOutsideMm(suit, c.x, c.y, c.z), 0.0) << suit::name(suit);
            for (V const& d : cubeDirections()) {
                for (double const share : {0.5, 0.99}) {
                    V const p = c + (d * (share * reach));
                    EXPECT_GT(packWingsOutsideMm(suit, p.x, p.y, p.z), 0.0) << suit::name(suit);
                    EXPECT_GT(packShellOutsideMm(suit, p.x, p.y, p.z), 0.0) << suit::name(suit);
                }
            }
        }
    }
    EXPECT_GT(orbs, 0U);
}

TEST(PackWingsOutsideTest, WebInteriorPointsAreInsideWhereTheCarveDoesNotBind) {
    std::size_t checked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        for (PackBracket const& b : packBrackets(suit)) {
            std::size_t const before = checked;
            V const a = vecOf(b.web[0]);
            V const e1 = vecOf(b.web[1]);
            V const e2 = vecOf(b.web[2]);
            for (int i = 0; i <= 8; ++i) {
                for (int j = 0; i + j <= 8; ++j) {
                    double const u = i / 8.0;
                    double const v = j / 8.0;
                    V const p = a + ((e1 - a) * u) + ((e2 - a) * v);
                    if (carveMayBind(suit, rays, p, k_wing_carve_round_mm / 4.0)) continue;
                    ++checked;
                    EXPECT_LE(packWingsOutsideMm(suit, p.x, p.y, p.z), 0.0)
                        << suit::name(suit) << " pod " << b.pod << " at " << u << ", " << v;
                }
            }
            EXPECT_GT(checked, before) << suit::name(suit) << " pod " << b.pod
                                       << ": the web keeps a point clear of the carve";
        }
    }
}

TEST(PackWingsOutsideTest, IsDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        forGrid(packShellBounds(suit), 0.0, 6, [&](V const& p) {
            EXPECT_EQ(packWingsOutsideMm(suit, p.x, p.y, p.z),
                      packWingsOutsideMm(suit, p.x, p.y, p.z));
            EXPECT_EQ(packShellOutsideMm(suit, p.x, p.y, p.z),
                      packShellOutsideMm(suit, p.x, p.y, p.z));
        });
    }
}

// --- packShellOutsideMm ---

TEST(PackShellOutsideTest, IsMirrorSymmetricExactly) {
    for (suit::SuitType const suit : k_suits) {
        forGrid(packShellBounds(suit), 10.0, 14, [&](V const& p) {
            EXPECT_EQ(packShellOutsideMm(suit, p.x, p.y, p.z),
                      packShellOutsideMm(suit, -p.x, p.y, p.z))
                << suit::name(suit);
        });
    }
}

// Where the carve cannot bind (clear of every column, stow gap and cavity by a rounding and a
// shell) and the carved wings lie a shell and a quarter rounding beyond the body, the shell is
// the pack body.
TEST(PackShellOutsideTest, IsThePackBodyFarFromTheWingsAndTheCarve) {
    double const t = k_pack_shell_mm;
    double const e = k_wing_carve_round_mm;
    std::size_t checked = 0;
    for (suit::SuitType const suit : k_suits) {
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        forGrid(packShellBounds(suit), 5.0, 16, [&](V const& p) {
            if (carveMayBind(suit, rays, p, e + t)) return;
            double const body = packBodyOutsideMm(suit, p.x, p.y, p.z);
            double const wings = packWingsOutsideMm(suit, p.x, p.y, p.z);
            if (wings < body + t + (e / 4.0)) return;
            ++checked;
            EXPECT_DOUBLE_EQ(packShellOutsideMm(suit, p.x, p.y, p.z), body) << suit::name(suit);
        });
    }
    EXPECT_GT(checked, 0U);
}

TEST(PackShellOutsideTest, LiesBetweenTheFilletedMinimumOfBodyAndWingsAndTheWings) {
    double const t = k_pack_shell_mm;
    for (suit::SuitType const suit : k_suits) {
        forGrid(packShellBounds(suit), 5.0, 16, [&](V const& p) {
            double const wings = packWingsOutsideMm(suit, p.x, p.y, p.z);
            double const m = std::min(packBodyOutsideMm(suit, p.x, p.y, p.z), wings);
            double const v = packShellOutsideMm(suit, p.x, p.y, p.z);
            EXPECT_LE(v, wings + 1e-9) << suit::name(suit);
            EXPECT_GE(v, m - (t / 4.0) - 1e-9) << suit::name(suit);
        });
    }
}

TEST(PackShellOutsideTest, NoFirableRestFlameEntersTheShell) {
    for (suit::SuitType const suit : k_suits) {
        for (ExhaustRay const& ray : suitExhaustRays(suit)) {
            for (double along = 0.0; along <= ray.length; along += 10.0) {
                V const p = ray.origin + (ray.direction * along);
                EXPECT_GE(packShellOutsideMm(suit, p.x, p.y, p.z), ray.radius_mm - 1e-3)
                    << suit::name(suit) << " pod " << ray.pod << " along " << along;
            }
        }
    }
}

// --- packChestHousings ---

TEST(PackChestHousingsTest, NamesTheChestWaistOrbsAndTheCowlLessChestMainsInSuitOrder) {
    std::size_t waist = 0;
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        std::vector<std::size_t> expected;
        for (std::size_t i = 0; i < pods.size(); ++i) {
            if (thrusterBone(pods[i]) != Bone::k_chest) continue;
            ThrusterRole const role = pods[i].role;
            bool const main =
                role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
                role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
            if (role == ThrusterRole::k_waist) ++waist;
            if (role == ThrusterRole::k_waist || (main && !packHasCowl(suit, i))) {
                expected.push_back(i);
            }
        }
        EXPECT_EQ(packChestHousings(suit), expected) << suit::name(suit);
    }
    EXPECT_GT(waist, 0U) << "a chest waist orb is exercised";
}

// --- packShellBounds ---

TEST(PackShellBoundsTest, NothingJustOutsideTheBoundsIsInsideAnyOfTheThreeSolids) {
    for (suit::SuitType const suit : k_suits) {
        PackBounds const b = packShellBounds(suit);
        for (int axis = 0; axis < 3; ++axis) {
            int const u = (axis + 1) % 3;
            int const v = (axis + 2) % 3;
            for (int side = 0; side < 2; ++side) {
                for (int i = 0; i <= 10; ++i) {
                    for (int j = 0; j <= 10; ++j) {
                        std::array<double, 3> q{};
                        q[axis] = side == 0 ? b.low[axis] - 0.5 : b.high[axis] + 0.5;
                        q[u] = b.low[u] + ((b.high[u] - b.low[u]) * i / 10.0);
                        q[v] = b.low[v] + ((b.high[v] - b.low[v]) * j / 10.0);
                        EXPECT_GE(packShellOutsideMm(suit, q[0], q[1], q[2]), 0.0);
                        EXPECT_GE(packBodyOutsideMm(suit, q[0], q[1], q[2]), 0.0);
                        EXPECT_GE(packWingsOutsideMm(suit, q[0], q[1], q[2]), 0.0);
                    }
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
