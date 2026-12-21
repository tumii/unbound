/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/suit_mesh_upload.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <optional>

#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/seat_carry.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render {
namespace {

// The full build is expensive: every test of this binary shares this one reference.
SuitMeshUpload const& reference() {
    static SuitMeshUpload const k_upload = buildSuitMeshUpload(MeshQuality::k_high);
    return k_upload;
}

bool sameMesh(render3d::EntityMeshData const& a, render3d::EntityMeshData const& b) {
    if (a.indices != b.indices || a.vertices.size() != b.vertices.size()) return false;
    // EntityVertex is 44 bytes without padding (static_assert in entity_vertex.hpp).
    return a.vertices.empty() ||
           std::memcmp(a.vertices.data(), b.vertices.data(),
                       a.vertices.size() * sizeof(render3d::EntityVertex)) == 0;
}

bool sameClearance(ThrusterClearance const& a, ThrusterClearance const& b) {
    return a.clear == b.clear && a.pods == b.pods;
}

// Mesh `ia` of `a` equals mesh `ib` of `b`, both in range.
void expectSameMeshAt(SuitMeshUpload const& a, std::size_t ia, SuitMeshUpload const& b,
                      std::size_t ib) {
    ASSERT_LT(ia, a.meshes.size());
    ASSERT_LT(ib, b.meshes.size());
    EXPECT_TRUE(sameMesh(a.meshes[ia], b.meshes[ib])) << "index " << ia << " vs " << ib;
}

// The members the start upload promises: mannequin, hands, pod, arm, clearance, faction.
void expectStartMembersMatch(SuitMeshUpload const& start, SuitMeshTable const& s,
                             SuitMeshUpload const& full, SuitMeshTable const& f) {
    EXPECT_EQ(s.faction, f.faction);
    for (std::size_t suit = 0; suit < SuitMeshTable::k_suits; ++suit) {
        SCOPED_TRACE(testing::Message() << "suit " << suit);
        for (std::size_t i = 0; i < s.mannequin_mesh[suit].size(); ++i)
            expectSameMeshAt(start, s.mannequin_mesh[suit][i], full, f.mannequin_mesh[suit][i]);
        for (std::size_t p = 0; p < s.hand_mesh[suit].size(); ++p)
            expectSameMeshAt(start, s.hand_mesh[suit][p], full, f.hand_mesh[suit][p]);
        expectSameMeshAt(start, s.pod_mesh[suit], full, f.pod_mesh[suit]);
        for (std::size_t n = 0; n < s.clearance[suit].size(); ++n)
            EXPECT_TRUE(sameClearance(s.clearance[suit][n], f.clearance[suit][n])) << "step " << n;
        auto const& sa = s.arm[suit];
        auto const& fa = f.arm[suit];
        ASSERT_EQ(sa.segments.size(), fa.segments.size());
        for (std::size_t k = 0; k < sa.segments.size(); ++k) {
            EXPECT_EQ(sa.segments[k].first, fa.segments[k].first);
            expectSameMeshAt(start, sa.segments[k].second, full, fa.segments[k].second);
        }
        ASSERT_EQ(sa.balls.size(), fa.balls.size());
        for (std::size_t k = 0; k < sa.balls.size(); ++k) {
            EXPECT_EQ(sa.balls[k].first, fa.balls[k].first);
            expectSameMeshAt(start, sa.balls[k].second, full, fa.balls[k].second);
        }
        ASSERT_EQ(sa.blocks.size(), fa.blocks.size());
        for (std::size_t k = 0; k < sa.blocks.size(); ++k) {
            EXPECT_EQ(sa.blocks[k].first, fa.blocks[k].first);
            expectSameMeshAt(start, sa.blocks[k].second, full, fa.blocks[k].second);
        }
    }
}

void expectOptionalIndexEq(std::optional<std::size_t> const& a,
                           std::optional<std::size_t> const& b) {
    EXPECT_EQ(a.has_value(), b.has_value());
    if (a && b) EXPECT_EQ(*a, *b);
}

// Every table member equal (indices, not meshes).
void expectSameTable(SuitMeshTable const& a, SuitMeshTable const& b) {
    EXPECT_EQ(a.faction, b.faction);
    EXPECT_EQ(a.base_mesh, b.base_mesh);
    EXPECT_EQ(a.hand_mesh, b.hand_mesh);
    EXPECT_EQ(a.mannequin_mesh, b.mannequin_mesh);
    EXPECT_EQ(a.pod_mesh, b.pod_mesh);
    for (std::size_t s = 0; s < SuitMeshTable::k_suits; ++s) {
        for (std::size_t i = 0; i < a.armor_mesh[s].size(); ++i) {
            expectOptionalIndexEq(a.armor_mesh[s][i], b.armor_mesh[s][i]);
            expectOptionalIndexEq(a.shell_mesh[s][i], b.shell_mesh[s][i]);
        }
        expectOptionalIndexEq(a.optics_mesh[s], b.optics_mesh[s]);
        for (std::size_t n = 0; n < a.clearance[s].size(); ++n)
            EXPECT_TRUE(sameClearance(a.clearance[s][n], b.clearance[s][n]));
        EXPECT_EQ(a.arm[s].segments, b.arm[s].segments);
        EXPECT_EQ(a.arm[s].balls, b.arm[s].balls);
        EXPECT_EQ(a.arm[s].blocks, b.arm[s].blocks);
    }
}

TEST(EffectiveSuitModel, OnlyMeshNotReadyFallsBackToBody) {
    EXPECT_EQ(effectiveSuitModel(SuitModel::k_mesh, false), SuitModel::k_body);
    EXPECT_EQ(effectiveSuitModel(SuitModel::k_mesh, true), SuitModel::k_mesh);
    EXPECT_EQ(effectiveSuitModel(SuitModel::k_body, false), SuitModel::k_body);
    EXPECT_EQ(effectiveSuitModel(SuitModel::k_body, true), SuitModel::k_body);
    EXPECT_EQ(effectiveSuitModel(SuitModel::k_capsule, false), SuitModel::k_capsule);
    EXPECT_EQ(effectiveSuitModel(SuitModel::k_capsule, true), SuitModel::k_capsule);
}

TEST(SuitMeshBuildThreads, LeavesTwoThreadsFreeAndNeverGoesBelowOne) {
    EXPECT_EQ(suitMeshBuildThreads(0), 1u);
    EXPECT_EQ(suitMeshBuildThreads(1), 1u);
    EXPECT_EQ(suitMeshBuildThreads(2), 1u);
    EXPECT_EQ(suitMeshBuildThreads(3), 1u);
    EXPECT_EQ(suitMeshBuildThreads(4), 2u);
    EXPECT_EQ(suitMeshBuildThreads(16), 14u);
}

constexpr std::array<suit::SuitType, 3> k_suit_order = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

render3d::EntityMeshData baked(render3d::EntityMeshData mesh, suit::SuitType suit, Gender gender) {
    render3d::bakeSeatCarry(mesh, suit, gender);
    return mesh;
}

// The uploaded mesh at `index` equals `built` (pelvis meshes after the bake), both by bytes.
void expectUploaded(std::size_t index, render3d::EntityMeshData const& built, bool pelvis,
                    suit::SuitType suit, Gender gender) {
    ASSERT_LT(index, reference().meshes.size());
    render3d::EntityMeshData const want = pelvis ? baked(built, suit, gender) : built;
    EXPECT_TRUE(sameMesh(reference().meshes[index], want)) << "index " << index;
}

// Every base, armour and shell layer of `table` against `buildSuitMeshes` of its faction's style:
// the `k_pelvis` layers baked, every other layer as built. For `k_female`
// the `k_backpack` part is skipped: its indices are the male table's.
void expectLayersAsBuilt(SuitMeshTable const& table, Gender gender) {
    for (std::size_t si = 0; si < k_suit_order.size(); ++si) {
        suit::SuitType const suit = k_suit_order[si];
        SCOPED_TRACE(suit::name(suit));
        SuitMeshStyle const& style = factionStyle(table.faction).mesh;
        std::array<render3d::SuitPartMeshes, k_body_part_max> const parts =
            gender == Gender::k_female
                ? render3d::buildSuitMeshes(suit, Gender::k_female, style, MeshQuality::k_high,
                                            render3d::SuitPackBuild::k_skipped)
                : render3d::buildSuitMeshes(suit, style, MeshQuality::k_high);
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            BodyPartKind const kind = suitCoreBody(suit)[i].kind;
            if (gender == Gender::k_female && kind == BodyPartKind::k_backpack) continue;
            SCOPED_TRACE(i);
            bool const pelvis = kind == BodyPartKind::k_pelvis;
            expectUploaded(table.base_mesh[si][i], parts[i].base, pelvis, suit, gender);
            if (!parts[i].armor.vertices.empty()) {
                ASSERT_TRUE(table.armor_mesh[si][i].has_value());
                expectUploaded(*table.armor_mesh[si][i], parts[i].armor, pelvis, suit, gender);
            }
            if (!parts[i].shell.vertices.empty()) {
                ASSERT_TRUE(table.shell_mesh[si][i].has_value());
                expectUploaded(*table.shell_mesh[si][i], parts[i].shell, pelvis, suit, gender);
            }
        }
    }
}

TEST(BuildSuitMeshUpload, MaleLayersAreAsBuiltWithThePelvisBaked) {
    for (std::size_t f = 0; f < k_faction_count; ++f) {
        SCOPED_TRACE(testing::Message() << "faction " << f);
        expectLayersAsBuilt(reference().tables[f], Gender::k_male);
    }
}

TEST(BuildSuitMeshUpload, FemaleLayersAreAsBuiltWithThePelvisBaked) {
    for (std::size_t f = 0; f < k_faction_count; ++f) {
        SCOPED_TRACE(testing::Message() << "faction " << f);
        expectLayersAsBuilt(reference().female_tables[f], Gender::k_female);
    }
}

TEST(BuildSuitMeshUpload, MannequinsAreAsBuiltWithThePelvisBaked) {
    for (std::size_t si = 0; si < k_suit_order.size(); ++si) {
        suit::SuitType const suit = k_suit_order[si];
        SCOPED_TRACE(suit::name(suit));
        for (Gender const gender : {Gender::k_male, Gender::k_female}) {
            SCOPED_TRACE(genderName(gender));
            std::array<render3d::EntityMeshData, k_body_part_max> const built =
                gender == Gender::k_female ? render3d::buildMannequinMeshes(suit, Gender::k_female)
                                           : render3d::buildMannequinMeshes(suit);
            SuitMeshTable const& table =
                gender == Gender::k_female ? reference().female_tables[0] : reference().tables[0];
            for (std::size_t i = 0; i < k_body_part_max; ++i) {
                SCOPED_TRACE(i);
                bool const pelvis = suitCoreBody(suit)[i].kind == BodyPartKind::k_pelvis;
                expectUploaded(table.mannequin_mesh[si][i], built[i], pelvis, suit, gender);
            }
        }
    }
}

TEST(BuildSuitMeshUpload, TheBakeWeightsSomePelvisVerticesOfEveryBody) {
    for (std::size_t si = 0; si < k_suit_order.size(); ++si) {
        SCOPED_TRACE(suit::name(k_suit_order[si]));
        for (SuitMeshTable const* table : {&reference().tables[0], &reference().female_tables[0]}) {
            for (std::size_t i = 0; i < k_body_part_max; ++i) {
                if (suitCoreBody(k_suit_order[si])[i].kind != BodyPartKind::k_pelvis) continue;
                for (std::size_t const index :
                     {table->base_mesh[si][i], table->mannequin_mesh[si][i]}) {
                    std::size_t weighted = 0;
                    for (render3d::EntityVertex const& v : reference().meshes[index].vertices)
                        if (render3d::blendWeightOf(v.tone) > 0.0) ++weighted;
                    EXPECT_GT(weighted, 0u) << "index " << index;
                }
            }
        }
    }
}

TEST(BuildStartSuitMeshUpload, PromisedMembersNameTheFullUploadsMeshes) {
    SuitMeshUpload const start = buildStartSuitMeshUpload(MeshQuality::k_high);
    SuitMeshUpload const& full = reference();
    for (std::size_t f = 0; f < k_faction_count; ++f) {
        SCOPED_TRACE(testing::Message() << "faction " << f);
        {
            SCOPED_TRACE("tables");
            expectStartMembersMatch(start, start.tables[f], full, full.tables[f]);
        }
        {
            SCOPED_TRACE("female_tables");
            expectStartMembersMatch(start, start.female_tables[f], full, full.female_tables[f]);
        }
        expectSameMeshAt(start, start.flag_mesh[f], full, full.flag_mesh[f]);
    }
}

TEST(BuildStartSuitMeshUpload, HasFewerMeshesThanTheFullUpload) {
    EXPECT_LT(buildStartSuitMeshUpload(MeshQuality::k_high).meshes.size(),
              reference().meshes.size());
}

TEST(SuitMeshBuilder, TakeEqualsTheReferenceBuildAndClearsReady) {
    SuitMeshBuilder builder(MeshQuality::k_high, 3);
    builder.wait();
    ASSERT_TRUE(builder.ready());
    SuitMeshUpload const built = builder.take();
    EXPECT_FALSE(builder.ready());

    SuitMeshUpload const& ref = reference();
    ASSERT_EQ(built.meshes.size(), ref.meshes.size());
    for (std::size_t i = 0; i < ref.meshes.size(); ++i)
        EXPECT_TRUE(sameMesh(built.meshes[i], ref.meshes[i])) << "mesh " << i;
    for (std::size_t f = 0; f < k_faction_count; ++f) {
        SCOPED_TRACE(testing::Message() << "faction " << f);
        expectSameTable(built.tables[f], ref.tables[f]);
        expectSameTable(built.female_tables[f], ref.female_tables[f]);
    }
    EXPECT_EQ(built.flag_mesh, ref.flag_mesh);
}

TEST(SuitMeshBuilder, DestroyingRightAfterConstructionReturns) {
    {
        SuitMeshBuilder builder(MeshQuality::k_high, 2);
    }
    SUCCEED();
}

}  // namespace
}  // namespace unbound::render
