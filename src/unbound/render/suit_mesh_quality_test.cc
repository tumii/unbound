/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <utility>
#include <vector>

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

// The shipped suits whose boots the heel orbs carve: their foot base is the carved boot on every
// style, so the loft clauses (points per ring, ring points, caps, the faceted boot's one quality)
// do not apply to it and the tests of those clauses return at once for them.
bool bootIsCarved(suit::SuitType suit) { return suit != suit::SuitType::k_light; }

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

// The MERC foot is a hard-edged boot, which does not read the quality.
TEST_P(SuitMeshQualityTest, TheMercFootBaseIsTheSameAtBothQualities) {
    if (bootIsCarved(GetParam())) return;
    for (render::Faction const f : {render::Faction::k_merc}) {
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
    if (bootIsCarved(GetParam())) return;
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

// The k_foot base of `f`'s style at `q`, one per foot, right first.
std::array<EntityMeshData, 2> feetOf(suit::SuitType suit, render::Faction f, MeshQuality q) {
    Meshes const meshes = buildSuitMeshes(suit, render::factionStyle(f).mesh, q);
    std::span<BodyPart const> const body = suitBody(suit);
    std::array<EntityMeshData, 2> out{};
    for (std::size_t i = 0; i < body.size(); ++i) {
        if (body[i].kind != BodyPartKind::k_foot) continue;
        out[body[i].side == BodySide::k_left ? 1 : 0] = meshes[i].base;
    }
    return out;
}

// Every geometric edge of `m` (an edge between two positions) is shared by exactly two triangles.
void expectClosedByPosition(EntityMeshData const& m) {
    using Key = std::array<float, 3>;
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            Key const a = m.vertices[m.indices[t + k]].position;
            Key const b = m.vertices[m.indices[t + ((k + 1) % 3)]].position;
            ++edges[{std::min(a, b), std::max(a, b)}];
        }
    }
    ASSERT_FALSE(edges.empty());
    for (auto const& entry : edges) EXPECT_EQ(entry.second, 2);
}

// DEEP's foot is CORE's loft with two capped ends: `rings * S + 2 S + 2` vertices, its wall (the
// first `rings * S`) CORE's ring vertices in order, more vertices than MERC's faceted boot.
TEST_P(SuitMeshQualityTest, TheDeepFootWallIsTheCoreLoftAndFinerThanTheMercBoot) {
    if (bootIsCarved(GetParam())) return;
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        SCOPED_TRACE(static_cast<int>(q));
        auto const deep = feetOf(suit(), render::Faction::k_deep, q);
        auto const core = feetOf(suit(), render::Faction::k_core, q);
        auto const merc = feetOf(suit(), render::Faction::k_merc, q);
        for (std::size_t s = 0; s < 2; ++s) {
            SCOPED_TRACE(s);
            auto const rings = static_cast<std::size_t>(k_loft_rings);
            std::size_t const per_ring = (core[s].vertices.size() - 2) / rings;
            ASSERT_EQ((rings * per_ring) + 2, core[s].vertices.size());
            ASSERT_EQ(deep[s].vertices.size(), (rings * per_ring) + (2 * per_ring) + 2);
            EXPECT_GT(deep[s].vertices.size(), merc[s].vertices.size());
            for (std::size_t i = 0; i < rings * per_ring; ++i) {
                EXPECT_EQ(deep[s].vertices[i].position, core[s].vertices[i].position) << i;
            }
        }
    }
}

// DEEP's foot reads the quality: never coarser at k_ultra, its points per ring a multiple of 8.
TEST_P(SuitMeshQualityTest, TheDeepFootIsNeverCoarserAtUltra) {
    if (bootIsCarved(GetParam())) return;
    std::size_t const rings = static_cast<std::size_t>(k_loft_rings);
    auto const high = feetOf(suit(), render::Faction::k_deep, MeshQuality::k_high);
    auto const ultra = feetOf(suit(), render::Faction::k_deep, MeshQuality::k_ultra);
    for (std::size_t s = 0; s < 2; ++s) {
        ASSERT_GT(high[s].vertices.size(), 2u);
        ASSERT_GT(ultra[s].vertices.size(), 2u);
        std::size_t const sh = (high[s].vertices.size() - 2) / (rings + 2);
        std::size_t const su = (ultra[s].vertices.size() - 2) / (rings + 2);
        ASSERT_EQ(((rings + 2) * sh) + 2, high[s].vertices.size());
        ASSERT_EQ(((rings + 2) * su) + 2, ultra[s].vertices.size());
        EXPECT_EQ(sh % 8, 0u);
        EXPECT_EQ(su % 8, 0u);
        EXPECT_GE(su, sh);
    }
}

// Every DEEP and MERC foot vertex at every quality is k_primary (CORE's foot wears the skin's
// tones, so its tone is not checked here); every faction's left foot is the right mirrored in x.
TEST_P(SuitMeshQualityTest, EveryFootIsPrimaryAndTheLeftMirrorsTheRight) {
    for (render::Faction const f :
         {render::Faction::k_core, render::Faction::k_deep, render::Faction::k_merc}) {
        for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
            SCOPED_TRACE(static_cast<int>(f) * 10 + static_cast<int>(q));
            auto const feet = feetOf(suit(), f, q);
            if (f != render::Faction::k_core) {
                for (EntityMeshData const& m : feet) {
                    ASSERT_FALSE(m.vertices.empty());
                    for (EntityVertex const& v : m.vertices) {
                        EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_primary));
                    }
                }
            }
            ASSERT_EQ(feet[0].vertices.size(), feet[1].vertices.size());
            for (std::size_t i = 0; i < feet[0].vertices.size(); ++i) {
                EXPECT_FLOAT_EQ(feet[1].vertices[i].position[0], -feet[0].vertices[i].position[0]);
                EXPECT_FLOAT_EQ(feet[1].vertices[i].position[1], feet[0].vertices[i].position[1]);
                EXPECT_FLOAT_EQ(feet[1].vertices[i].position[2], feet[0].vertices[i].position[2]);
            }
        }
    }
}

using P3 = std::array<float, 3>;

// The wall rings of DEEP's capped foot base (`S` points each, ring-major, read from its
// `rings * S + 2 S + 2` vertices) and their centres (ring means).
struct FootRings {
    std::size_t s = 0;
    std::vector<std::vector<P3>> rings;
    std::vector<P3> centres;
};

FootRings ringsOf(EntityMeshData const& m) {
    FootRings out;
    std::size_t const rings = static_cast<std::size_t>(k_loft_rings);
    out.s = (m.vertices.size() - 2) / (rings + 2);
    for (std::size_t r = 0; r < rings; ++r) {
        std::vector<P3> ring;
        P3 c{0, 0, 0};
        for (std::size_t j = 0; j < out.s; ++j) {
            P3 const p = m.vertices[(r * out.s) + j].position;
            ring.push_back(p);
            for (std::size_t k = 0; k < 3; ++k) c[k] += p[k] / static_cast<float>(out.s);
        }
        out.rings.push_back(ring);
        out.centres.push_back(c);
    }
    return out;
}

bool near(P3 const& a, P3 const& b, double tol) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]) <= tol;
}

constexpr double k_tol = 1e-3;

// DEEP's smooth foot: every ring vertex lies on its ring's axis-aligned ellipse (one along
// value, half axes read at t = 0 and pi / 2), and the two cap centres are the rear and front
// ring centres.
TEST_P(SuitMeshQualityTest, TheDeepFootRingsAreEllipsesCappedAtTheirCentres) {
    if (bootIsCarved(GetParam())) return;
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        for (EntityMeshData const& m : feetOf(suit(), render::Faction::k_deep, q)) {
            ASSERT_GT(m.vertices.size(), 2u);
            FootRings const f = ringsOf(m);
            ASSERT_EQ(f.s % 4, 0u);
            for (std::size_t r = 0; r < f.rings.size(); ++r) {
                SCOPED_TRACE(r);
                P3 const& c = f.centres[r];
                double a = 0.0;
                double b = 0.0;
                for (std::size_t const j : {std::size_t{0}, f.s / 4}) {
                    a = std::max(a, std::abs(double{f.rings[r][j][0]} - c[0]));
                    b = std::max(b, std::abs(double{f.rings[r][j][1]} - c[1]));
                }
                ASSERT_GT(a, 0.0);
                ASSERT_GT(b, 0.0);
                for (P3 const& p : f.rings[r]) {
                    EXPECT_NEAR(p[2], c[2], k_tol);
                    double const u = (p[0] - c[0]) / a;
                    double const v = (p[1] - c[1]) / b;
                    EXPECT_NEAR((u * u) + (v * v), 1.0, 1e-3);
                }
            }
            std::size_t const n = f.rings.size() * f.s;
            ASSERT_EQ(m.vertices.size(), n + (2 * f.s) + 2);
            // The first ring's centre follows its cap copy, the last ring's centre ends the mesh.
            EXPECT_TRUE(near(m.vertices[n + f.s].position, f.centres.front(), k_tol));
            EXPECT_TRUE(near(m.vertices[n + (2 * f.s) + 1].position, f.centres.back(), k_tol));
        }
    }
}

// DEEP's heel and toe are flat discs: every vertex of a cap (ring copy and centre) carries one
// normal, the unit normal of its end ring's plane pointing away from the tube.
TEST_P(SuitMeshQualityTest, TheDeepFootCapsAreFlatOutwardDiscs) {
    if (bootIsCarved(GetParam())) return;
    using D3 = std::array<double, 3>;
    auto const sub = [](P3 const& a, P3 const& b) -> D3 {
        return {double{a[0]} - b[0], double{a[1]} - b[1], double{a[2]} - b[2]};
    };
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        for (EntityMeshData const& m : feetOf(suit(), render::Faction::k_deep, q)) {
            FootRings const f = ringsOf(m);
            ASSERT_GE(f.rings.size(), 2u);
            ASSERT_EQ(f.s % 4, 0u);
            std::size_t const n = f.rings.size() * f.s;
            ASSERT_EQ(m.vertices.size(), n + (2 * f.s) + 2);
            // The unit normal of ring `r`'s plane, signed away from ring `inner`.
            auto const outward = [&](std::size_t r, std::size_t inner) {
                D3 const u = sub(f.rings[r][0], f.centres[r]);
                D3 const v = sub(f.rings[r][f.s / 4], f.centres[r]);
                D3 c{(u[1] * v[2]) - (u[2] * v[1]), (u[2] * v[0]) - (u[0] * v[2]),
                     (u[0] * v[1]) - (u[1] * v[0])};
                double const l = std::hypot(c[0], c[1], c[2]);
                for (double& x : c) x /= l;
                D3 const away = sub(f.centres[r], f.centres[inner]);
                if ((c[0] * away[0]) + (c[1] * away[1]) + (c[2] * away[2]) < 0.0) {
                    for (double& x : c) x = -x;
                }
                return c;
            };
            auto const expect_cap = [&](std::size_t first, std::size_t last, D3 const& expected) {
                for (std::size_t i = first; i <= last; ++i) {
                    P3 const& nv = m.vertices[i].normal;
                    EXPECT_NEAR(nv[0], expected[0], 1e-4) << i;
                    EXPECT_NEAR(nv[1], expected[1], 1e-4) << i;
                    EXPECT_NEAR(nv[2], expected[2], 1e-4) << i;
                }
            };
            std::size_t const last = f.rings.size() - 1;
            expect_cap(n, n + f.s, outward(0, 1));
            expect_cap(n + f.s + 1, n + (2 * f.s) + 1, outward(last, last - 1));
        }
    }
}

// DEEP's lowest vertices lie on the bottom face as CORE's do: the caps reach no lower than the
// wall CORE shares, so the lowest height is CORE's.
TEST_P(SuitMeshQualityTest, TheDeepFootsLowestVerticesAreOnCoresSole) {
    if (bootIsCarved(GetParam())) return;
    auto const lowest = [](EntityMeshData const& m) {
        float y = m.vertices.front().position[1];
        for (EntityVertex const& v : m.vertices) y = std::min(y, v.position[1]);
        return y;
    };
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        auto const deep = feetOf(suit(), render::Faction::k_deep, q);
        auto const core = feetOf(suit(), render::Faction::k_core, q);
        for (std::size_t s = 0; s < 2; ++s) {
            ASSERT_FALSE(deep[s].vertices.empty());
            ASSERT_FALSE(core[s].vertices.empty());
            EXPECT_NEAR(lowest(deep[s]), lowest(core[s]), k_tol);
        }
    }
}

// MERC's faceted boot: every vertex lies on a ring point or a cap centre of the smooth base
// (DEEP's, the k_foot clause's), at either quality of that base.
TEST_P(SuitMeshQualityTest, EveryMercBootVertexIsARingPointOrCapCentreOfTheSmoothBase) {
    if (bootIsCarved(GetParam())) return;
    auto const merc = feetOf(suit(), render::Faction::k_merc, MeshQuality::k_high);
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        auto const deep = feetOf(suit(), render::Faction::k_deep, q);
        for (std::size_t s = 0; s < 2; ++s) {
            SCOPED_TRACE(s);
            ASSERT_FALSE(merc[s].vertices.empty());
            for (EntityVertex const& v : merc[s].vertices) {
                bool found = false;
                for (EntityVertex const& w : deep[s].vertices) {
                    if (near(v.position, w.position, k_tol)) {
                        found = true;
                        break;
                    }
                }
                EXPECT_TRUE(found) << v.position[0] << " " << v.position[1] << " " << v.position[2];
            }
        }
    }
}

// Smoke: DEEP on each suit, as the client builds it, has a closed foot base.
TEST_P(SuitMeshQualityTest, SmokeTheDeepFootBaseIsClosed) {
    for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
        for (EntityMeshData const& m : feetOf(suit(), render::Faction::k_deep, q)) {
            expectClosedByPosition(m);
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

TEST_P(SuitMeshQualityTest, EveryFactionBuildsANonEmptyPackBaseAtBothQualities) {
    for (render::Faction const f :
         {render::Faction::k_merc, render::Faction::k_core, render::Faction::k_deep}) {
        for (MeshQuality const q : {MeshQuality::k_high, MeshQuality::k_ultra}) {
            Meshes const meshes = buildSuitMeshes(suit(), render::factionStyle(f).mesh, q);
            int packs = 0;
            for (std::size_t i = 0; i < body().size(); ++i) {
                if (body()[i].kind != BodyPartKind::k_backpack) continue;
                ++packs;
                EXPECT_FALSE(meshes[i].base.vertices.empty()) << static_cast<int>(f);
            }
            EXPECT_EQ(packs, 1);
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
