#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// buildSuitMeshes' quality parameter against its Doxygen: the head base follows the helmet at the
// same quality, the round parts (joint balls, smooth foot, arm sockets) are finer at k_ultra,
// every other part is the same at both.
namespace unbound::render3d {
namespace {

using render::MeshQuality;
using Meshes = std::array<SuitPartMeshes, k_body_part_max>;

render::SuitMeshStyle coreStyle() { return render::factionStyle(render::Faction::k_core).mesh; }

void expectSameMesh(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

std::size_t triangles(EntityMeshData const& m) { return m.indices.size() / 3; }

// Whether the base of a part of `kind` is a round part built at the quality (CORE style).
bool roundBase(BodyPartKind kind) {
    return kind == BodyPartKind::k_shoulder_joint || kind == BodyPartKind::k_elbow_joint ||
           kind == BodyPartKind::k_knee_joint || kind == BodyPartKind::k_hip_joint ||
           kind == BodyPartKind::k_foot || kind == BodyPartKind::k_backpack;
}

class SuitMeshQualityTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    suit::SuitType suit() const { return GetParam(); }
    std::span<BodyPart const> body() const { return suitBody(suit()); }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, SuitMeshQualityTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

// One CORE build per suit and quality.
Meshes const& coreMeshes(suit::SuitType suit, MeshQuality quality) {
    static std::array<Meshes, 3> const k_high{
        buildSuitMeshes(suit::SuitType::k_light, coreStyle(), MeshQuality::k_high),
        buildSuitMeshes(suit::SuitType::k_medium, coreStyle(), MeshQuality::k_high),
        buildSuitMeshes(suit::SuitType::k_heavy, coreStyle(), MeshQuality::k_high)};
    static std::array<Meshes, 3> const k_ultra{
        buildSuitMeshes(suit::SuitType::k_light, coreStyle(), MeshQuality::k_ultra),
        buildSuitMeshes(suit::SuitType::k_medium, coreStyle(), MeshQuality::k_ultra),
        buildSuitMeshes(suit::SuitType::k_heavy, coreStyle(), MeshQuality::k_ultra)};
    return (quality == MeshQuality::k_ultra ? k_ultra : k_high)[static_cast<std::size_t>(suit)];
}

TEST_P(SuitMeshQualityTest, TheHeadBaseIsTheHelmetShellAtTheSameQuality) {
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        EntityMeshData const shell = buildHelmetStyleMeshes(suit(), coreStyle().helmet, q).shell;
        int heads = 0;
        for (std::size_t i = 0; i < body().size(); ++i) {
            if (body()[i].kind != BodyPartKind::k_head) continue;
            ++heads;
            expectSameMesh(coreMeshes(suit(), q)[i].base, shell);
        }
        EXPECT_EQ(heads, 1);
    }
}

TEST_P(SuitMeshQualityTest, RoundBasesAreFinerAtUltraAndEveryOtherPartIsTheSame) {
    Meshes const& high = coreMeshes(suit(), MeshQuality::k_high);
    Meshes const& ultra = coreMeshes(suit(), MeshQuality::k_ultra);
    for (std::size_t i = 0; i < high.size(); ++i) {
        SCOPED_TRACE(i);
        if (i < body().size() && body()[i].kind == BodyPartKind::k_head) {
            expectSameMesh(ultra[i].armor, high[i].armor);
            expectSameMesh(ultra[i].shell, high[i].shell);
            continue;
        }
        if (i < body().size() && roundBase(body()[i].kind)) {
            EXPECT_GT(triangles(ultra[i].base), triangles(high[i].base));
        } else {
            expectSameMesh(ultra[i].base, high[i].base);
        }
        expectSameMesh(ultra[i].armor, high[i].armor);
        expectSameMesh(ultra[i].shell, high[i].shell);
    }
}

// The MERC and DEEP feet are hard-edged boots, which do not read the quality.
TEST_P(SuitMeshQualityTest, MercAndDeepFootBasesAreTheSameAtBothQualities) {
    for (render::Faction const f : {render::Faction::k_merc, render::Faction::k_deep}) {
        SCOPED_TRACE(static_cast<int>(f));
        render::SuitMeshStyle const style = render::factionStyle(f).mesh;
        Meshes const high = buildSuitMeshes(suit(), style, MeshQuality::k_high);
        Meshes const ultra = buildSuitMeshes(suit(), style, MeshQuality::k_ultra);
        int feet = 0;
        for (std::size_t i = 0; i < body().size(); ++i) {
            if (body()[i].kind != BodyPartKind::k_foot) continue;
            ++feet;
            expectSameMesh(ultra[i].base, high[i].base);
        }
        EXPECT_EQ(feet, 2);
    }
}

// The CORE smooth foot: S per ring, a multiple of 8, is loftSegments of its rings rounded up to
// a multiple of 8. A ring's largest half axis is read from its points at t = 0 and t = pi / 2
// (S a multiple of 4 puts points on both axes), about the ring's mean, its centre.
TEST_P(SuitMeshQualityTest, TheCoreFootsRingCountIsTheLoftCountRoundedUpToTheBoots) {
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        Meshes const& meshes = coreMeshes(suit(), q);
        for (std::size_t i = 0; i < body().size(); ++i) {
            if (body()[i].kind != BodyPartKind::k_foot) continue;
            EntityMeshData const& m = meshes[i].base;
            ASSERT_GT(m.vertices.size(), 2u);
            std::size_t const rings = static_cast<std::size_t>(k_loft_rings);
            std::size_t const s = (m.vertices.size() - 2) / rings;
            ASSERT_EQ((s * rings) + 2, m.vertices.size());
            EXPECT_EQ(s % 8, 0u);
            double largest = 0.0;
            for (std::size_t r = 0; r < rings; ++r) {
                std::array<double, 3> c{0, 0, 0};
                for (std::size_t j = 0; j < s; ++j) {
                    for (std::size_t k = 0; k < 3; ++k) c[k] += m.vertices[(r * s) + j].position[k];
                }
                for (double& x : c) x /= static_cast<double>(s);
                for (std::size_t const j : {std::size_t{0}, s / 4}) {
                    auto const& p = m.vertices[(r * s) + j].position;
                    largest = std::max(largest, std::hypot(p[0] - c[0], p[1] - c[1], p[2] - c[2]));
                }
            }
            int const loft = render::segmentsAround(largest, q);
            EXPECT_EQ(static_cast<int>(s), ((loft + 7) / 8) * 8) << largest;
        }
    }
}

TEST(SuitMeshQualityDefaultTest, TheDefaultQualityIsHigh) {
    Meshes const plain = buildSuitMeshes(suit::SuitType::k_light, coreStyle());
    Meshes const& high = coreMeshes(suit::SuitType::k_light, MeshQuality::k_high);
    for (std::size_t i = 0; i < plain.size(); ++i) {
        SCOPED_TRACE(i);
        expectSameMesh(plain[i].base, high[i].base);
        expectSameMesh(plain[i].armor, high[i].armor);
        expectSameMesh(plain[i].shell, high[i].shell);
    }
}

// Smoke: the CORE medium at k_high, as the client builds it: the head is a small share of the suit.
TEST(SuitMeshQualitySmokeTest, TheCoreMediumHeadIsUnderATwentiethOfTheSuit) {
    std::span<BodyPart const> const body = suitBody(suit::SuitType::k_medium);
    Meshes const& meshes = coreMeshes(suit::SuitType::k_medium, MeshQuality::k_high);
    std::size_t total = 0;
    std::size_t head = 0;
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        total +=
            triangles(meshes[i].base) + triangles(meshes[i].armor) + triangles(meshes[i].shell);
        if (i < body.size() && body[i].kind == BodyPartKind::k_head) {
            head = triangles(meshes[i].base);
        }
    }
    EXPECT_GT(head, 0u);
    EXPECT_LT(head * 20, total);
}

}  // namespace
}  // namespace unbound::render3d
