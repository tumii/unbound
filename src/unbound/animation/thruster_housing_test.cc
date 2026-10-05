#include "src/unbound/animation/thruster_housing.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <span>
#include <vector>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

Vec3<double> pointOf(FrameOffsetMm const& o) {
    return {static_cast<double>(o.right.numerical_value_in(mm)),
            static_cast<double>(o.forward.numerical_value_in(mm)),
            static_cast<double>(o.up.numerical_value_in(mm))};
}

double radiusOf(ThrusterGeometry const& pod) {
    return static_cast<double>(pod.radius.numerical_value_in(mm));
}

Vec3<double> mirrored(Vec3<double> const& p) { return {-p.x, p.y, p.z}; }

// A unit vector perpendicular to unit `n`, turned by `spin` about it.
Vec3<double> perpendicular(Vec3<double> const& n, double spin) {
    Vec3<double> const helper =
        std::fabs(n.x) < 0.9 ? Vec3<double>{1.0, 0.0, 0.0} : Vec3<double>{0.0, 1.0, 0.0};
    Vec3<double> const a = normalized(cross(n, helper));
    Vec3<double> const b = cross(n, a);
    return (a * std::cos(spin)) + (b * std::sin(spin));
}

std::vector<Vec3<double>> spreadDirections() {
    std::vector<Vec3<double>> out;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            for (int z = -1; z <= 1; ++z) {
                if (x == 0 && y == 0 && z == 0) continue;
                out.push_back(normalized(Vec3<double>{
                    static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)}));
            }
        }
    }
    return out;
}

// The documented reach of pod `k`'s component: beyond it from every centre the solid is positive.
double reachOf(ThrusterHousingComponent const& k) {
    double const bridge = k.bridge_end ? magnitude(*k.bridge_end - k.center) : 0.0;
    return ((k_housing_collar_share + k_housing_collar_depth_share + k_housing_blend_share) *
            k.radius) +
           bridge;
}

// Whether `p` lies beyond the reach of every component of `solid` but `except`.
bool clearOfOthers(ThrusterHousingSolid const& solid, std::size_t except, Vec3<double> const& p) {
    for (std::size_t k = 0; k < solid.components.size(); ++k) {
        if (k == except) continue;
        if (magnitude(p - solid.components[k].center) <= reachOf(solid.components[k])) {
            return false;
        }
    }
    return true;
}

// Whether `p` lies in the recess ball of a component of `solid` but `except`.
bool inAnotherRecess(ThrusterHousingSolid const& solid, std::size_t except, Vec3<double> const& p) {
    for (std::size_t k = 0; k < solid.components.size(); ++k) {
        if (k == except) continue;
        ThrusterHousingComponent const& c = solid.components[k];
        if (magnitude(p - c.center) < k_housing_recess_share * c.radius) return true;
    }
    return false;
}

std::vector<std::optional<Bone>> boneSets() {
    return {std::nullopt, Bone::k_chest, Bone::k_left_shin, Bone::k_right_shin};
}

// --- thrusterHousingKind ---

TEST(ThrusterHousingKindTest, EveryRoleMapsToItsDocumentedKind) {
    EXPECT_EQ(thrusterHousingKind(ThrusterRole::k_main), ThrusterHousingKind::k_embedded);
    EXPECT_EQ(thrusterHousingKind(ThrusterRole::k_boot_shin), ThrusterHousingKind::k_embedded);
    EXPECT_EQ(thrusterHousingKind(ThrusterRole::k_boot_ankle), ThrusterHousingKind::k_embedded);
    EXPECT_EQ(thrusterHousingKind(ThrusterRole::k_shoulder), ThrusterHousingKind::k_holder);
    EXPECT_EQ(thrusterHousingKind(ThrusterRole::k_shoulder_top), ThrusterHousingKind::k_holder);
    EXPECT_EQ(thrusterHousingKind(ThrusterRole::k_shoulder_flank), ThrusterHousingKind::k_holder);
}

// --- thrusterHousingSolid ---

TEST(ThrusterHousingSolidTest, HasOneComponentPerPodOfTheBoneInSuitOrder) {
    for (suit::SuitType const suit : k_suits) {
        std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
        for (std::optional<Bone> const bone : boneSets()) {
            ThrusterHousingSolid const solid = thrusterHousingSolid(suit, bone);
            std::vector<std::size_t> expected;
            for (std::size_t i = 0; i < pods.size(); ++i) {
                if (!bone || thrusterBone(pods[i]) == *bone) expected.push_back(i);
            }
            ASSERT_EQ(solid.components.size(), expected.size()) << suit::name(suit);
            for (std::size_t k = 0; k < expected.size(); ++k) {
                ThrusterHousingComponent const& c = solid.components[k];
                ThrusterGeometry const& pod = pods[expected[k]];
                EXPECT_EQ(c.pod, expected[k]);
                EXPECT_EQ(c.kind, thrusterHousingKind(pod.role));
                EXPECT_EQ(c.radius, radiusOf(pod));
                Vec3<double> const centre = pointOf(pod.center);
                EXPECT_EQ(c.center.x, centre.x);
                EXPECT_EQ(c.center.y, centre.y);
                EXPECT_EQ(c.center.z, centre.z);
                Vec3<double> const axis = thrusterIdleAxis(pod.role, pod.side);
                EXPECT_NEAR(c.axis.x, axis.x, 1e-12);
                EXPECT_NEAR(c.axis.y, axis.y, 1e-12);
                EXPECT_NEAR(c.axis.z, axis.z, 1e-12);
                if (c.kind == ThrusterHousingKind::k_holder) EXPECT_FALSE(c.bridge_end);
            }
        }
    }
}

TEST(ThrusterHousingSolidTest, NoPodOnTheBoneGivesAnEmptySolidAnInvertedBoxAndInfinity) {
    for (Bone const bone : {Bone::k_head, Bone::k_left_shin}) {
        ThrusterHousingSolid const solid = thrusterHousingSolid(
            bone == Bone::k_head ? suit::SuitType::k_heavy : suit::SuitType::k_light, bone);
        EXPECT_TRUE(solid.components.empty());
        EXPECT_GT(solid.low.x, solid.high.x);
        EXPECT_GT(solid.low.y, solid.high.y);
        EXPECT_GT(solid.low.z, solid.high.z);
        EXPECT_EQ(thrusterHousingDistance(solid, {0.0, 0.0, 1000.0}),
                  std::numeric_limits<double>::infinity());
    }
    EXPECT_EQ(thrusterHousingDistance(suit::SuitType::k_light, {0.0, 0.0, 1000.0}, Bone::k_head),
              std::numeric_limits<double>::infinity());
}

// The suit overload is the solid overload of the suit's solid.
TEST(ThrusterHousingDistanceTest, TheSuitOverloadEvaluatesTheSuitsSolid) {
    std::mt19937 rng(7);
    for (suit::SuitType const suit : k_suits) {
        for (std::optional<Bone> const bone : boneSets()) {
            ThrusterHousingSolid const solid = thrusterHousingSolid(suit, bone);
            if (solid.components.empty()) continue;
            std::uniform_real_distribution<double> x(solid.low.x, solid.high.x);
            std::uniform_real_distribution<double> y(solid.low.y, solid.high.y);
            std::uniform_real_distribution<double> z(solid.low.z, solid.high.z);
            for (int n = 0; n < 50; ++n) {
                Vec3<double> const p{x(rng), y(rng), z(rng)};
                EXPECT_EQ(thrusterHousingDistance(suit, p, bone),
                          thrusterHousingDistance(solid, p));
            }
        }
    }
}

// --- thrusterHousingDistance: the stated consequences ---

TEST(ThrusterHousingDistanceTest, EveryRecessIsOutside) {
    for (suit::SuitType const suit : k_suits) {
        for (std::optional<Bone> const bone : boneSets()) {
            ThrusterHousingSolid const solid = thrusterHousingSolid(suit, bone);
            for (ThrusterHousingComponent const& c : solid.components) {
                for (double const share : {0.0, 0.5, 1.0, k_housing_recess_share - 0.01}) {
                    for (Vec3<double> const& d : spreadDirections()) {
                        Vec3<double> const p = c.center + (d * (share * c.radius));
                        EXPECT_GT(thrusterHousingDistance(solid, p), 0.0)
                            << suit::name(suit) << " pod " << c.pod << " share " << share;
                    }
                }
            }
        }
    }
}

// In front of an embedded pod's lip plane, within the collar radius of its axis, is outside
// where no other component reaches.
TEST(ThrusterHousingDistanceTest, InFrontOfAnEmbeddedLipIsOutside) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        ThrusterHousingSolid const solid = thrusterHousingSolid(suit, std::nullopt);
        for (std::size_t k = 0; k < solid.components.size(); ++k) {
            ThrusterHousingComponent const& c = solid.components[k];
            if (c.kind != ThrusterHousingKind::k_embedded) continue;
            for (double const ahead : {0.02, 0.3, 1.0}) {
                for (double const off : {0.0, 0.8, k_housing_collar_share - 0.02}) {
                    for (double const spin : {0.0, 2.0, 4.0}) {
                        Vec3<double> const p = c.center + (c.axis * (ahead * c.radius)) +
                                               (perpendicular(c.axis, spin) * (off * c.radius));
                        if (!clearOfOthers(solid, k, p)) continue;
                        ++checked;
                        EXPECT_GT(thrusterHousingDistance(solid, p), 0.0)
                            << suit::name(suit) << " pod " << c.pod;
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The lip ring `c - 0.01 r n + 1.25 r u` is inside. The smooth union never raises a value and
// only another pod's recess could cut it, so this holds wherever no other recess is.
TEST(ThrusterHousingDistanceTest, AnEmbeddedPodsLipRingIsInside) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (std::optional<Bone> const bone : boneSets()) {
            ThrusterHousingSolid const solid = thrusterHousingSolid(suit, bone);
            for (std::size_t k = 0; k < solid.components.size(); ++k) {
                ThrusterHousingComponent const& c = solid.components[k];
                if (c.kind != ThrusterHousingKind::k_embedded) continue;
                for (double const spin : {0.0, 1.0, 2.0, 3.0, 4.0, 5.0}) {
                    Vec3<double> const p = c.center - (c.axis * (0.01 * c.radius)) +
                                           (perpendicular(c.axis, spin) * (1.25 * c.radius));
                    if (inAnotherRecess(solid, k, p)) continue;
                    ++checked;
                    EXPECT_LT(thrusterHousingDistance(solid, p), 0.0)
                        << suit::name(suit) << " pod " << c.pod << " spin " << spin;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(ThrusterHousingDistanceTest, AHolderPodsBossCentresAreInside) {
    int checked = 0;
    Vec3<double> const pivot{0.0, 1.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        ThrusterHousingSolid const solid = thrusterHousingSolid(suit, std::nullopt);
        for (std::size_t k = 0; k < solid.components.size(); ++k) {
            ThrusterHousingComponent const& c = solid.components[k];
            if (c.kind != ThrusterHousingKind::k_holder) continue;
            for (double const sign : {1.0, -1.0}) {
                Vec3<double> const boss =
                    c.center + (pivot * (sign * k_yoke_reach_share * c.radius));
                if (inAnotherRecess(solid, k, boss)) continue;
                ++checked;
                EXPECT_LT(thrusterHousingDistance(solid, boss), 0.0)
                    << suit::name(suit) << " pod " << c.pod;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(ThrusterHousingDistanceTest, BeyondEveryComponentsReachAndOutsideTheBoxIsOutside) {
    for (suit::SuitType const suit : k_suits) {
        for (std::optional<Bone> const bone : boneSets()) {
            ThrusterHousingSolid const solid = thrusterHousingSolid(suit, bone);
            for (ThrusterHousingComponent const& c : solid.components) {
                for (Vec3<double> const& d : spreadDirections()) {
                    Vec3<double> const p = c.center + (d * (reachOf(c) + 1.0));
                    if (!clearOfOthers(solid, solid.components.size(), p)) continue;
                    EXPECT_GT(thrusterHousingDistance(solid, p), 0.0)
                        << suit::name(suit) << " pod " << c.pod;
                }
            }
            if (solid.components.empty()) continue;
            for (Vec3<double> const p :
                 {solid.low - Vec3<double>{1.0, 1.0, 1.0}, solid.high + Vec3<double>{1.0, 1.0, 1.0},
                  Vec3<double>{solid.low.x - 1.0, solid.high.y, solid.low.z},
                  Vec3<double>{solid.high.x, solid.low.y, solid.high.z + 1.0}}) {
                EXPECT_GT(thrusterHousingDistance(solid, p), 0.0) << suit::name(suit);
            }
        }
    }
}

TEST(ThrusterHousingDistanceTest, IsOneLipschitzNearTheSolid) {
    std::mt19937 rng(11);
    std::uniform_real_distribution<double> step(-15.0, 15.0);
    for (suit::SuitType const suit : k_suits) {
        ThrusterHousingSolid const solid = thrusterHousingSolid(suit, std::nullopt);
        std::uniform_real_distribution<double> x(solid.low.x, solid.high.x);
        std::uniform_real_distribution<double> y(solid.low.y, solid.high.y);
        std::uniform_real_distribution<double> z(solid.low.z, solid.high.z);
        for (int n = 0; n < 2000; ++n) {
            Vec3<double> const p{x(rng), y(rng), z(rng)};
            Vec3<double> const q = p + Vec3<double>{step(rng), step(rng), step(rng)};
            double const dp = thrusterHousingDistance(solid, p);
            double const dq = thrusterHousingDistance(solid, q);
            EXPECT_LE(std::fabs(dp - dq), magnitude(p - q) + 1e-9) << suit::name(suit);
        }
    }
}

TEST(ThrusterHousingDistanceTest, IsMirrorSymmetric) {
    std::mt19937 rng(13);
    for (suit::SuitType const suit : k_suits) {
        ThrusterHousingSolid const all = thrusterHousingSolid(suit, std::nullopt);
        std::uniform_real_distribution<double> x(all.low.x, all.high.x);
        std::uniform_real_distribution<double> y(all.low.y, all.high.y);
        std::uniform_real_distribution<double> z(all.low.z, all.high.z);
        for (int n = 0; n < 500; ++n) {
            Vec3<double> const p{x(rng), y(rng), z(rng)};
            EXPECT_NEAR(thrusterHousingDistance(suit, p, std::nullopt),
                        thrusterHousingDistance(suit, mirrored(p), std::nullopt), 1e-9);
            EXPECT_NEAR(thrusterHousingDistance(suit, p, Bone::k_chest),
                        thrusterHousingDistance(suit, mirrored(p), Bone::k_chest), 1e-9);
            double const left = thrusterHousingDistance(suit, p, Bone::k_left_shin);
            double const right = thrusterHousingDistance(suit, mirrored(p), Bone::k_right_shin);
            if (std::isinf(left)) {
                EXPECT_TRUE(std::isinf(right));
            } else {
                EXPECT_NEAR(left, right, 1e-9);
            }
        }
    }
}

// Near a shin pod: outside the chest's solid, inside its own shin's on the lip ring.
TEST(ThrusterHousingDistanceTest, TheBoneFilterKeepsOnlyThatBonesPods) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        for (Bone const shin : {Bone::k_left_shin, Bone::k_right_shin}) {
            ThrusterHousingSolid const own = thrusterHousingSolid(suit, shin);
            ThrusterHousingSolid const chest = thrusterHousingSolid(suit, Bone::k_chest);
            for (std::size_t k = 0; k < own.components.size(); ++k) {
                ThrusterHousingComponent const& c = own.components[k];
                Vec3<double> const p = c.center - (c.axis * (0.01 * c.radius)) +
                                       (perpendicular(c.axis, 0.5) * (1.25 * c.radius));
                if (!clearOfOthers(chest, chest.components.size(), p)) continue;
                if (inAnotherRecess(own, k, p)) continue;
                ++checked;
                EXPECT_GT(thrusterHousingDistance(suit, p, Bone::k_chest), 0.0);
                EXPECT_LT(thrusterHousingDistance(suit, p, shin), 0.0);
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The heavy's ankle pods sit outside their mount: each has a bridge whose inner end lies inside
// a part on the pod's bone.
TEST(ThrusterHousingSolidTest, TheHeavyAnklePodsBridgeEndsInsideTheirMount) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    ThrusterHousingSolid const solid = thrusterHousingSolid(suit, std::nullopt);
    int checked = 0;
    for (ThrusterHousingComponent const& c : solid.components) {
        if (pods[c.pod].role != ThrusterRole::k_boot_ankle) continue;
        ASSERT_TRUE(c.bridge_end.has_value()) << c.pod;
        EXPECT_GT(magnitude(*c.bridge_end - c.center), 0.0);
        double inside = std::numeric_limits<double>::infinity();
        for (BodyPart const& part : suitBody(suit)) {
            if (bodyPartBones(part.kind, part.side).bone != thrusterBone(pods[c.pod])) continue;
            inside = std::min(
                inside, bodyPartOutsideMm(part, c.bridge_end->x, c.bridge_end->y, c.bridge_end->z));
        }
        EXPECT_LT(inside, 0.0) << c.pod;
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(ThrusterHousingDistanceTest, IsDeterministic) {
    for (suit::SuitType const suit : k_suits) {
        ThrusterHousingSolid const a = thrusterHousingSolid(suit, std::nullopt);
        ThrusterHousingSolid const b = thrusterHousingSolid(suit, std::nullopt);
        ASSERT_EQ(a.components.size(), b.components.size());
        Vec3<double> const p = (a.low + a.high) * 0.5;
        EXPECT_EQ(thrusterHousingDistance(a, p), thrusterHousingDistance(b, p));
    }
}

}  // namespace
}  // namespace unbound
