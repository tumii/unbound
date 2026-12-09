/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/arm_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/gripper.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The arm segment, ball and chamfered-block builders and the per-suit arm mesh set, against the
// formulas and relations arm_mesh.hpp documents.
namespace unbound::render3d {
namespace {

using Category = weapon::WeaponCategoryType;

constexpr double k_eps = 1e-3;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

using P3 = std::array<double, 3>;

P3 pos(EntityVertex const& v) { return {v.position[0], v.position[1], v.position[2]}; }

double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

std::set<MeshTone> tones(EntityMeshData const& mesh) {
    std::set<MeshTone> out;
    for (EntityVertex const& v : mesh.vertices) out.insert(static_cast<MeshTone>(v.tone));
    return out;
}

// Positions welded on a 1e-4 mm grid, so seams with duplicated vertices count as shared.
std::tuple<long, long, long> key(P3 const& p) {
    return {std::lround(p[0] * 1e4), std::lround(p[1] * 1e4), std::lround(p[2] * 1e4)};
}

// Closed: every directed edge (by welded position) is matched by as many reversed ones.
bool closedByPosition(EntityMeshData const& mesh) {
    std::map<std::pair<std::tuple<long, long, long>, std::tuple<long, long, long>>, int> edges;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        for (std::size_t e = 0; e < 3; ++e) {
            auto const a = key(pos(mesh.vertices[mesh.indices[t + e]]));
            auto const b = key(pos(mesh.vertices[mesh.indices[t + ((e + 1) % 3)]]));
            if (a == b) continue;
            ++edges[{a, b}];
        }
    }
    for (auto const& [edge, count] : edges) {
        auto const it = edges.find({edge.second, edge.first});
        if (it == edges.end() || it->second != count) return false;
    }
    return !edges.empty();
}

double signedVolume(EntityMeshData const& mesh) {
    double v = 0.0;
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        P3 const a = pos(mesh.vertices[mesh.indices[t]]);
        P3 const b = pos(mesh.vertices[mesh.indices[t + 1]]);
        P3 const c = pos(mesh.vertices[mesh.indices[t + 2]]);
        v += (a[0] * ((b[1] * c[2]) - (b[2] * c[1])) - a[1] * ((b[0] * c[2]) - (b[2] * c[0])) +
              a[2] * ((b[0] * c[1]) - (b[1] * c[0]))) /
             6.0;
    }
    return v;
}

bool hasVertexNear(EntityMeshData const& mesh, P3 const& q, double tol) {
    return std::any_of(mesh.vertices.begin(), mesh.vertices.end(), [&](EntityVertex const& v) {
        P3 const p = pos(v);
        return std::abs(p[0] - q[0]) <= tol && std::abs(p[1] - q[1]) <= tol &&
               std::abs(p[2] - q[2]) <= tol;
    });
}

bool sameMesh(EntityMeshData const& a, EntityMeshData const& b) {
    if (a.indices != b.indices || a.vertices.size() != b.vertices.size()) return false;
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        if (a.vertices[i].position != b.vertices[i].position ||
            a.vertices[i].normal != b.vertices[i].normal ||
            a.vertices[i].tone != b.vertices[i].tone)
            return false;
    }
    return true;
}

double jointRadius(double r) { return r * k_arm_elbow_joint_radius_scale; }

// The segment length at which `z_b - z_a == r` (the sleeve threshold).
double sleeveThreshold(double r) { return r + (2.0 * jointRadius(r)); }

constexpr double k_r = 30.0;

// --- buildArmSegmentMesh ---

TEST(ArmSegmentMeshTest, EveryVertexLiesInsideTheArmCylinderOverTheSegment) {
    double const t = sleeveThreshold(k_r);
    for (double const length : {10.0 * k_r, t + 0.05, t - 0.05}) {
        SCOPED_TRACE(length);
        EntityMeshData const mesh = buildArmSegmentMesh(length, k_r);
        ASSERT_FALSE(mesh.vertices.empty());
        for (EntityVertex const& v : mesh.vertices) {
            P3 const p = pos(v);
            EXPECT_LE(std::hypot(p[0], p[1]), k_r + k_eps);
            EXPECT_GE(p[2], -k_eps);
            EXPECT_LE(p[2], length + k_eps);
        }
    }
}

TEST(ArmSegmentMeshTest, ALongSegmentHasCoreSleeveAndLipTones) {
    EXPECT_EQ(
        tones(buildArmSegmentMesh(10.0 * k_r, k_r)),
        (std::set<MeshTone>{MeshTone::k_undersuit, MeshTone::k_primary, MeshTone::k_emissive}));
}

TEST(ArmSegmentMeshTest, ASegmentJustAboveTheSleeveThresholdHasTheSleeveAndLips) {
    EXPECT_EQ(
        tones(buildArmSegmentMesh(sleeveThreshold(k_r) + 0.05, k_r)),
        (std::set<MeshTone>{MeshTone::k_undersuit, MeshTone::k_primary, MeshTone::k_emissive}));
}

TEST(ArmSegmentMeshTest, ASegmentJustBelowTheSleeveThresholdIsTheCoreAlone) {
    EXPECT_EQ(tones(buildArmSegmentMesh(sleeveThreshold(k_r) - 0.05, k_r)),
              (std::set<MeshTone>{MeshTone::k_undersuit}));
    EXPECT_EQ(tones(buildArmSegmentMesh(jointRadius(k_r), k_r)),
              (std::set<MeshTone>{MeshTone::k_undersuit}));
}

TEST(ArmSegmentMeshTest, EmissiveVerticesLieOnlyInTheTwoLipIntervals) {
    for (double const length : {10.0 * k_r, sleeveThreshold(k_r) + 0.05}) {
        SCOPED_TRACE(length);
        double const za = jointRadius(k_r);
        double const zb = length - za;
        int emissive = 0;
        for (EntityVertex const& v : buildArmSegmentMesh(length, k_r).vertices) {
            if (static_cast<MeshTone>(v.tone) != MeshTone::k_emissive) continue;
            ++emissive;
            double const z = v.position[2];
            bool const low = z >= za - k_arm_lip_mm - k_eps && z <= za + k_eps;
            bool const high = z >= zb - k_eps && z <= zb + k_arm_lip_mm + k_eps;
            EXPECT_TRUE(low || high) << z;
        }
        EXPECT_GT(emissive, 0);
    }
}

TEST(ArmSegmentMeshTest, TheMeshIsClosedWithPositiveVolume) {
    for (double const length :
         {10.0 * k_r, sleeveThreshold(k_r) + 0.05, sleeveThreshold(k_r) - 0.05}) {
        SCOPED_TRACE(length);
        EntityMeshData const mesh = buildArmSegmentMesh(length, k_r);
        EXPECT_TRUE(closedByPosition(mesh));
        EXPECT_GT(signedVolume(mesh), 0.0);
    }
}

TEST(ArmSegmentMeshTest, TheVertexSetIsInvariantUnderAQuarterTurnAboutTheAxis) {
    double const a = std::numbers::pi / 2.0;
    for (double const length : {10.0 * k_r, sleeveThreshold(k_r) - 0.05}) {
        SCOPED_TRACE(length);
        EntityMeshData const mesh = buildArmSegmentMesh(length, k_r);
        for (EntityVertex const& v : mesh.vertices) {
            P3 const p = pos(v);
            P3 const q{(p[0] * std::cos(a)) - (p[1] * std::sin(a)),
                       (p[0] * std::sin(a)) + (p[1] * std::cos(a)), p[2]};
            ASSERT_TRUE(hasVertexNear(mesh, q, k_eps)) << p[0] << " " << p[1] << " " << p[2];
        }
    }
}

TEST(ArmSegmentMeshTest, IsDeterministic) {
    EXPECT_TRUE(sameMesh(buildArmSegmentMesh(237.5, 27.0), buildArmSegmentMesh(237.5, 27.0)));
}

// --- buildArmBallMesh ---

TEST(ArmBallMeshTest, EveryVertexLiesOnTheSphereInTheUndersuitTone) {
    for (double const radius : {12.0, 33.0}) {
        EntityMeshData const mesh = buildArmBallMesh(radius);
        ASSERT_FALSE(mesh.vertices.empty());
        for (EntityVertex const& v : mesh.vertices) {
            P3 const p = pos(v);
            EXPECT_NEAR(std::sqrt((p[0] * p[0]) + (p[1] * p[1]) + (p[2] * p[2])), radius, k_eps);
        }
        EXPECT_EQ(tones(mesh), (std::set<MeshTone>{MeshTone::k_undersuit}));
    }
}

TEST(ArmBallMeshTest, IsClosedWithPositiveVolumeAndDeterministic) {
    EntityMeshData const mesh = buildArmBallMesh(33.0);
    EXPECT_TRUE(closedByPosition(mesh));
    EXPECT_GT(signedVolume(mesh), 0.0);
    EXPECT_TRUE(sameMesh(mesh, buildArmBallMesh(33.0)));
}

// --- buildChamferedBoxMesh ---

constexpr P3 k_half{10.0, 6.0, 22.0};
constexpr double k_chamfer = 2.0;

TEST(ChamferedBoxMeshTest, HasTwentySixPlanarFaces) {
    EntityMeshData const mesh = buildChamferedBoxMesh(k_half, k_chamfer, MeshTone::k_primary);
    std::set<std::tuple<long, long, long>> normals;
    for (EntityVertex const& v : mesh.vertices) {
        normals.insert({std::lround(v.normal[0] * 1e3), std::lround(v.normal[1] * 1e3),
                        std::lround(v.normal[2] * 1e3)});
    }
    EXPECT_EQ(normals.size(), 26u);
}

TEST(ChamferedBoxMeshTest, EveryVertexLiesInsideOrOnTheBoxAndHasTheTone) {
    for (MeshTone const tone : {MeshTone::k_primary, MeshTone::k_secondary}) {
        EntityMeshData const mesh = buildChamferedBoxMesh(k_half, k_chamfer, tone);
        ASSERT_FALSE(mesh.vertices.empty());
        for (EntityVertex const& v : mesh.vertices) {
            for (std::size_t a = 0; a < 3; ++a)
                EXPECT_LE(std::abs(v.position[a]), k_half[a] + k_eps);
        }
        EXPECT_EQ(tones(mesh), (std::set<MeshTone>{tone}));
    }
}

TEST(ChamferedBoxMeshTest, FaceRectanglesSitOnTheBoxFacesInsetByTheChamfer) {
    EntityMeshData const mesh = buildChamferedBoxMesh(k_half, k_chamfer, MeshTone::k_primary);
    int on_faces = 0;
    for (EntityVertex const& v : mesh.vertices) {
        for (std::size_t u = 0; u < 3; ++u) {
            if (std::abs(std::abs(v.normal[u]) - 1.0) > 1e-6) continue;
            ++on_faces;
            EXPECT_NEAR(std::abs(v.position[u]), k_half[u], k_eps);
            for (std::size_t w = 0; w < 3; ++w) {
                if (w == u) continue;
                EXPECT_LE(std::abs(v.position[w]), k_half[w] - k_chamfer + k_eps);
            }
        }
    }
    EXPECT_GT(on_faces, 0);
}

TEST(ChamferedBoxMeshTest, IsSymmetricUnderEachAxisNegation) {
    EntityMeshData const mesh = buildChamferedBoxMesh(k_half, k_chamfer, MeshTone::k_primary);
    for (std::size_t a = 0; a < 3; ++a) {
        for (EntityVertex const& v : mesh.vertices) {
            P3 q = pos(v);
            q[a] = -q[a];
            EXPECT_TRUE(hasVertexNear(mesh, q, k_eps)) << "axis " << a;
        }
    }
}

// Closed, and its volume positive but below the full box's (the chamfers cut volume away).
TEST(ChamferedBoxMeshTest, IsClosedWithPositiveVolume) {
    EntityMeshData const mesh = buildChamferedBoxMesh(k_half, k_chamfer, MeshTone::k_primary);
    EXPECT_TRUE(closedByPosition(mesh));
    EXPECT_GT(signedVolume(mesh), 0.0);
    double const full = 8.0 * k_half[0] * k_half[1] * k_half[2];
    EXPECT_LT(signedVolume(mesh), full);
}

// --- armSegmentDrawnLengthsMm / armMeshSet ---

bool hasLargeArm(suit::SuitType suit) {
    return suitGeometry(suit).carriers.large_arm.segment_count > 0;
}

std::vector<double> dedupe(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    std::vector<double> kept;
    for (double const v : values) {
        if (kept.empty() || v - kept.back() > k_arm_mesh_match_mm) kept.push_back(v);
    }
    return kept;
}

std::vector<double> documentedLengths(suit::SuitType suit) {
    SuitGeometry const& g = suitGeometry(suit);
    std::vector<double> lengths;
    for (MilliMeterI32 const l : g.arm.segment_lengths) lengths.push_back(mmOf(l));
    std::vector<double> offsets{0.0, mmOf(utilityGripper(suit).grasp_offset)};
    if (hasLargeArm(suit)) {
        lengths.push_back(mmOf(g.carriers.large_arm.segment_length));
        offsets.push_back(mmOf(largeCarrierGripper(suit).grasp_offset));
    }
    std::vector<double> all;
    for (double const l : lengths) {
        for (double const o : offsets) {
            if (l - o > 0.0) all.push_back(l - o);
        }
    }
    return dedupe(all);
}

TEST(ArmSegmentDrawnLengthsTest, EqualsTheDocumentedSetAscendingPositiveAndApart) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        std::vector<double> const got = armSegmentDrawnLengthsMm(suit);
        std::vector<double> const want = documentedLengths(suit);
        ASSERT_EQ(got.size(), want.size());
        for (std::size_t i = 0; i < got.size(); ++i) {
            EXPECT_NEAR(got[i], want[i], 1e-9) << i;
            EXPECT_GT(got[i], 0.0);
            if (i > 0) EXPECT_GT(got[i] - got[i - 1], k_arm_mesh_match_mm);
        }
    }
}

double minOf(P3 const& h) { return std::min({h[0], h[1], h[2]}); }

bool farFromAll(P3 const& h, std::vector<P3> const& kept) {
    return std::all_of(kept.begin(), kept.end(), [&](P3 const& k) {
        return std::abs(h[0] - k[0]) > k_arm_mesh_match_mm ||
               std::abs(h[1] - k[1]) > k_arm_mesh_match_mm ||
               std::abs(h[2] - k[2]) > k_arm_mesh_match_mm;
    });
}

std::vector<double> documentedBallRadii(suit::SuitType suit) {
    double const r = mmOf(suitGeometry(suit).arm.segment_radius);
    RailClawGeometry const claw =
        railClaw(suitGeometry(suit).arm.segment_radius, k_weapon_rail_half_section);
    std::vector<double> all{jointRadius(r), mmOf(utilityGripper(suit).hub_radius),
                            mmOf(claw.hub_radius)};
    if (hasLargeArm(suit)) all.push_back(mmOf(largeCarrierGripper(suit).hub_radius));
    std::vector<double> kept;
    for (double const v : all) {
        if (std::all_of(kept.begin(), kept.end(),
                        [&](double k) { return std::abs(v - k) > k_arm_mesh_match_mm; }))
            kept.push_back(v);
    }
    return kept;
}

P3 fingerHalf(GripperGeometry const& g) {
    return {mmOf(g.half_width), mmOf(g.half_thickness), mmOf(g.segment_length) / 2.0};
}

P3 offsetHalf(FrameOffsetMm const& h) { return {mmOf(h.right), mmOf(h.up), mmOf(h.forward)}; }

std::vector<P3> documentedBlocks(suit::SuitType suit) {
    RailClawGeometry const claw =
        railClaw(suitGeometry(suit).arm.segment_radius, k_weapon_rail_half_section);
    std::vector<P3> all{fingerHalf(utilityGripper(suit))};
    if (hasLargeArm(suit)) all.push_back(fingerHalf(largeCarrierGripper(suit)));
    all.push_back(offsetHalf(claw.saddle_half));
    all.push_back(offsetHalf(claw.jaw_half));
    std::vector<P3> kept;
    for (P3 const& h : all) {
        if (farFromAll(h, kept)) kept.push_back(h);
    }
    return kept;
}

TEST(ArmMeshSetTest, OneSegmentMeshPerDrawnLengthInOrderAsItsBuilderMakesIt) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ArmMeshSet const set = armMeshSet(suit);
        std::vector<double> const lengths = armSegmentDrawnLengthsMm(suit);
        double const r = mmOf(suitGeometry(suit).arm.segment_radius);
        ASSERT_EQ(set.segments.size(), lengths.size());
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            EXPECT_EQ(set.segments[i].length_mm, lengths[i]);
            EXPECT_TRUE(sameMesh(set.segments[i].mesh, buildArmSegmentMesh(lengths[i], r))) << i;
        }
    }
}

TEST(ArmMeshSetTest, BallsAreTheDocumentedDistinctRadiiInOrder) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ArmMeshSet const set = armMeshSet(suit);
        std::vector<double> const want = documentedBallRadii(suit);
        ASSERT_EQ(set.balls.size(), want.size());
        for (std::size_t i = 0; i < want.size(); ++i) {
            EXPECT_NEAR(set.balls[i].radius_mm, want[i], 1e-9);
            EXPECT_TRUE(sameMesh(set.balls[i].mesh, buildArmBallMesh(want[i]))) << i;
        }
    }
}

TEST(ArmMeshSetTest, BlocksAreTheDocumentedDistinctHalfExtentsInOrderInThePrimaryTone) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ArmMeshSet const set = armMeshSet(suit);
        std::vector<P3> const want = documentedBlocks(suit);
        ASSERT_EQ(set.blocks.size(), want.size());
        for (std::size_t i = 0; i < want.size(); ++i) {
            for (std::size_t a = 0; a < 3; ++a)
                EXPECT_NEAR(set.blocks[i].half_mm[a], want[i][a], 1e-9);
            EXPECT_TRUE(
                sameMesh(set.blocks[i].mesh,
                         buildChamferedBoxMesh(want[i], minOf(want[i]) / 3.0, MeshTone::k_primary)))
                << i;
        }
    }
}

TEST(ArmMeshSetTest, NoArmMeshIsSecondaryAndOnlySegmentLipsAreEmissive) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(suit::name(suit));
        ArmMeshSet const set = armMeshSet(suit);
        for (ArmBallMesh const& b : set.balls) {
            EXPECT_EQ(tones(b.mesh).count(MeshTone::k_secondary), 0u);
            EXPECT_EQ(tones(b.mesh).count(MeshTone::k_emissive), 0u);
        }
        for (ArmBlockMesh const& b : set.blocks) {
            EXPECT_EQ(tones(b.mesh).count(MeshTone::k_secondary), 0u);
            EXPECT_EQ(tones(b.mesh).count(MeshTone::k_emissive), 0u);
        }
        for (ArmSegmentMesh const& s : set.segments) {
            EXPECT_EQ(tones(s.mesh).count(MeshTone::k_secondary), 0u);
        }
    }
}

TEST(ArmMeshSetTest, IsDeterministic) {
    ArmMeshSet const a = armMeshSet(suit::SuitType::k_heavy);
    ArmMeshSet const b = armMeshSet(suit::SuitType::k_heavy);
    ASSERT_EQ(a.segments.size(), b.segments.size());
    for (std::size_t i = 0; i < a.segments.size(); ++i) {
        EXPECT_TRUE(sameMesh(a.segments[i].mesh, b.segments[i].mesh));
    }
}

}  // namespace
}  // namespace unbound::render3d
