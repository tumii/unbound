#include "tools/mesh_stats/mesh_stats.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace {

using unbound::BodyPart;
using unbound::BodyPartKind;
using unbound::BodySide;
using unbound::mesh_stats::bodyPartKindName;
using unbound::mesh_stats::countMesh;
using unbound::mesh_stats::factionName;
using unbound::mesh_stats::MeshCount;
using unbound::mesh_stats::meshStatsTsv;
using unbound::mesh_stats::PartRow;
using unbound::mesh_stats::SuitMeshStats;
using unbound::mesh_stats::suitMeshStats;
using unbound::render::Faction;
using unbound::render3d::EntityMeshData;
using unbound::suit::SuitType;

std::vector<std::string> splitLines(std::string const& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t const end = text.find('\n', start);
        if (end == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

std::vector<std::string> splitTabs(std::string const& line) {
    std::vector<std::string> cells;
    std::stringstream stream(line);
    std::string cell;
    while (std::getline(stream, cell, '\t')) cells.push_back(cell);
    return cells;
}

MeshCount sum(MeshCount a, MeshCount b) {
    return {.triangles = a.triangles + b.triangles, .vertices = a.vertices + b.vertices};
}

constexpr std::string_view k_header =
    "faction\tsuit\tpart\tside\tbase_tris\tarmor_tris\tshell_tris\ttris\tverts";

TEST(CountMeshTest, AnEmptyMeshCountsNothing) {
    EXPECT_EQ(countMesh(EntityMeshData{}), (MeshCount{.triangles = 0, .vertices = 0}));
}

TEST(CountMeshTest, CountsIndexTriplesAndVertices) {
    EntityMeshData mesh;
    mesh.vertices.resize(5);
    mesh.indices.resize(3 * 4);
    EXPECT_EQ(countMesh(mesh), (MeshCount{.triangles = 4, .vertices = 5}));
}

TEST(NameTest, FactionNamesAreDistinctLowercaseWithoutPrefix) {
    std::set<std::string_view> seen;
    for (Faction const f : {Faction::k_merc, Faction::k_core, Faction::k_deep}) {
        std::string_view const name = factionName(f);
        EXPECT_FALSE(name.empty());
        EXPECT_FALSE(name.starts_with("k_")) << name;
        for (char const c : name) EXPECT_FALSE(c >= 'A' && c <= 'Z') << name;
        EXPECT_TRUE(seen.insert(name).second) << name;
    }
}

TEST(NameTest, BodyPartKindNamesAreDistinctLowercaseWithoutPrefix) {
    std::set<std::string_view> seen;
    for (int k = 0; k <= static_cast<int>(BodyPartKind::k_foot); ++k) {
        std::string_view const name = bodyPartKindName(static_cast<BodyPartKind>(k));
        EXPECT_FALSE(name.empty()) << k;
        EXPECT_FALSE(name.starts_with("k_")) << name;
        for (char const c : name) EXPECT_FALSE(c >= 'A' && c <= 'Z') << name;
        EXPECT_TRUE(seen.insert(name).second) << name;
    }
    EXPECT_EQ(bodyPartKindName(BodyPartKind::k_head), "head");
    EXPECT_EQ(bodyPartKindName(BodyPartKind::k_upper_arm), "upper_arm");
}

// One build shared by the suitMeshStats tests: each build takes up to seconds.
SuitMeshStats const& lightMerc() {
    static SuitMeshStats const k_stats = suitMeshStats(SuitType::k_light, Faction::k_merc);
    return k_stats;
}

TEST(SuitMeshStatsTest, RowsFollowTheBodyInIndexOrderWithTheirKindAndSide) {
    SuitMeshStats const& stats = lightMerc();
    EXPECT_EQ(stats.faction, Faction::k_merc);
    EXPECT_EQ(stats.suit, SuitType::k_light);
    ASSERT_FALSE(stats.parts.empty());
    std::span<BodyPart const> const body = unbound::suitBody(SuitType::k_light);
    std::size_t next = 0;
    for (PartRow const& row : stats.parts) {
        while (next < body.size() && (body[next].kind != row.kind || body[next].side != row.side)) {
            ++next;
        }
        ASSERT_LT(next, body.size()) << "row out of body order: " << bodyPartKindName(row.kind);
        ++next;
    }
}

TEST(SuitMeshStatsTest, EveryMercSuitHasANonEmptyHeadRow) {
    for (SuitType const suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        SuitMeshStats const stats =
            suit == SuitType::k_light ? lightMerc() : suitMeshStats(suit, Faction::k_merc);
        bool found = false;
        for (PartRow const& row : stats.parts) {
            if (row.kind != BodyPartKind::k_head) continue;
            found = true;
            EXPECT_GT(row.base.triangles + row.armor.triangles + row.shell.triangles, 0u);
        }
        EXPECT_TRUE(found) << static_cast<int>(suit);
    }
}

TEST(SuitMeshStatsTest, NoRowIsEmpty) {
    for (PartRow const& row : lightMerc().parts) {
        EXPECT_GT(row.base.triangles + row.armor.triangles + row.shell.triangles, 0u)
            << bodyPartKindName(row.kind);
    }
}

TEST(SuitMeshStatsTest, TotalIsTheRowsPlusOptics) {
    SuitMeshStats const& stats = lightMerc();
    MeshCount expected = stats.optics;
    for (PartRow const& row : stats.parts) {
        expected = sum(expected, sum(row.base, sum(row.armor, row.shell)));
    }
    EXPECT_EQ(stats.total, expected);
}

TEST(SuitMeshStatsTest, EveryLeftPartCountsAsItsRightTwin) {
    std::vector<PartRow> const& parts = lightMerc().parts;
    auto find = [&](BodyPartKind kind, BodySide side) -> std::optional<PartRow> {
        for (PartRow const& row : parts) {
            if (row.kind == kind && row.side == side) return row;
        }
        return std::nullopt;
    };
    for (PartRow const& left : parts) {
        if (left.side != BodySide::k_left) continue;
        std::optional<PartRow> const right = find(left.kind, BodySide::k_right);
        ASSERT_TRUE(right.has_value()) << bodyPartKindName(left.kind);
        EXPECT_EQ(left.base, right->base) << bodyPartKindName(left.kind);
        EXPECT_EQ(left.armor, right->armor) << bodyPartKindName(left.kind);
        EXPECT_EQ(left.shell, right->shell) << bodyPartKindName(left.kind);
    }
    for (PartRow const& right : parts) {
        if (right.side != BodySide::k_right) continue;
        EXPECT_TRUE(find(right.kind, BodySide::k_left).has_value()) << bodyPartKindName(right.kind);
    }
}

TEST(SuitMeshStatsTest, IsDeterministic) {
    SuitMeshStats const again = suitMeshStats(SuitType::k_light, Faction::k_merc);
    SuitMeshStats const& first = lightMerc();
    EXPECT_EQ(again.total, first.total);
    EXPECT_EQ(again.optics, first.optics);
    ASSERT_EQ(again.parts.size(), first.parts.size());
    for (std::size_t i = 0; i < first.parts.size(); ++i) {
        EXPECT_EQ(again.parts[i].kind, first.parts[i].kind);
        EXPECT_EQ(again.parts[i].side, first.parts[i].side);
        EXPECT_EQ(again.parts[i].base, first.parts[i].base);
        EXPECT_EQ(again.parts[i].armor, first.parts[i].armor);
        EXPECT_EQ(again.parts[i].shell, first.parts[i].shell);
    }
}

void expectSameCounts(SuitMeshStats const& a, SuitMeshStats const& b) {
    EXPECT_EQ(a.total, b.total);
    EXPECT_EQ(a.optics, b.optics);
    ASSERT_EQ(a.parts.size(), b.parts.size());
    for (std::size_t i = 0; i < a.parts.size(); ++i) {
        EXPECT_EQ(a.parts[i].base, b.parts[i].base) << i;
        EXPECT_EQ(a.parts[i].armor, b.parts[i].armor) << i;
        EXPECT_EQ(a.parts[i].shell, b.parts[i].shell) << i;
    }
}

TEST(SuitMeshStatsQualityTest, TheDefaultIsHigh) {
    expectSameCounts(lightMerc(), suitMeshStats(SuitType::k_light, Faction::k_merc,
                                                unbound::render::MeshQuality::k_high));
}

TEST(SuitMeshStatsQualityTest, UltraAddsTrianglesToCoreOnly) {
    using unbound::render::MeshQuality;
    for (Faction const f : {Faction::k_merc, Faction::k_core, Faction::k_deep}) {
        SCOPED_TRACE(factionName(f));
        SuitMeshStats const high = suitMeshStats(SuitType::k_light, f, MeshQuality::k_high);
        SuitMeshStats const ultra = suitMeshStats(SuitType::k_light, f, MeshQuality::k_ultra);
        if (f == Faction::k_core) {
            EXPECT_GT(ultra.total.triangles, high.total.triangles);
        } else {
            expectSameCounts(ultra, high);
        }
    }
}

TEST(MeshStatsTsvTest, AnEmptySpanIsTheHeaderAlone) {
    EXPECT_EQ(meshStatsTsv({}), std::string(k_header) + "\n");
}

SuitMeshStats handBuilt(Faction faction, SuitType suit) {
    SuitMeshStats stats{.faction = faction, .suit = suit, .parts = {}, .optics = {}, .total = {}};
    stats.parts.push_back(PartRow{.kind = BodyPartKind::k_head,
                                  .side = BodySide::k_center,
                                  .base = {.triangles = 10, .vertices = 7},
                                  .armor = {.triangles = 3, .vertices = 2},
                                  .shell = {.triangles = 0, .vertices = 0}});
    stats.parts.push_back(PartRow{.kind = BodyPartKind::k_thigh,
                                  .side = BodySide::k_left,
                                  .base = {.triangles = 20, .vertices = 11},
                                  .armor = {.triangles = 0, .vertices = 0},
                                  .shell = {.triangles = 5, .vertices = 4}});
    stats.optics = {.triangles = 6, .vertices = 9};
    stats.total = {.triangles = 44, .vertices = 33};
    return stats;
}

std::string line(std::initializer_list<std::string_view> cells) {
    std::string out;
    for (std::string_view const c : cells) {
        if (!out.empty()) out += '\t';
        out += c;
    }
    return out;
}

TEST(MeshStatsTsvTest, OneEntryGivesPartLinesThenOpticsThenColumnSums) {
    SuitMeshStats const stats = handBuilt(Faction::k_core, SuitType::k_heavy);
    std::string const text = meshStatsTsv(std::span<SuitMeshStats const>(&stats, 1));
    ASSERT_FALSE(text.empty());
    EXPECT_EQ(text.back(), '\n');
    std::vector<std::string> const lines = splitLines(text);
    std::string const f(factionName(Faction::k_core));
    std::string const s(unbound::suit::describe(SuitType::k_heavy).name);
    std::string const head(bodyPartKindName(BodyPartKind::k_head));
    std::string const thigh(bodyPartKindName(BodyPartKind::k_thigh));
    std::vector<std::string> const expected{
        std::string(k_header),
        line({f, s, head, "center", "10", "3", "0", "13", "9"}),
        line({f, s, thigh, "left", "20", "0", "5", "25", "15"}),
        line({f, s, "optics", "-", "6", "0", "0", "6", "9"}),
        line({f, s, "total", "-", "36", "3", "5", "44", "33"}),
    };
    EXPECT_EQ(lines, expected);
    for (std::string const& l : lines) EXPECT_EQ(splitTabs(l).size(), 9u) << l;
}

TEST(MeshStatsTsvTest, TwoEntriesGiveTheirBlocksInOrder) {
    std::vector<SuitMeshStats> const stats{handBuilt(Faction::k_merc, SuitType::k_light),
                                           handBuilt(Faction::k_deep, SuitType::k_medium)};
    std::vector<std::string> const lines = splitLines(meshStatsTsv(stats));
    ASSERT_EQ(lines.size(), 1u + 4u + 4u);
    std::string const merc(factionName(Faction::k_merc));
    std::string const deep(factionName(Faction::k_deep));
    for (std::size_t i = 1; i <= 4; ++i) EXPECT_EQ(splitTabs(lines[i])[0], merc) << lines[i];
    for (std::size_t i = 5; i <= 8; ++i) EXPECT_EQ(splitTabs(lines[i])[0], deep) << lines[i];
    EXPECT_EQ(splitTabs(lines[4])[2], "total");
    EXPECT_EQ(splitTabs(lines[8])[2], "total");
}

// Smoke: the table of a real build parses back to the build's totals.
TEST(MeshStatsSmokeTest, TheTableOfARealBuildParsesBackToItsTotals) {
    SuitMeshStats const& stats = lightMerc();
    std::vector<std::string> const lines =
        splitLines(meshStatsTsv(std::span<SuitMeshStats const>(&stats, 1)));
    ASSERT_EQ(lines.size(), 1u + stats.parts.size() + 2u);
    std::vector<std::string> const total = splitTabs(lines.back());
    ASSERT_EQ(total.size(), 9u);
    EXPECT_EQ(total[2], "total");
    EXPECT_EQ(std::stoull(total[7]), stats.total.triangles);
    EXPECT_EQ(std::stoull(total[8]), stats.total.vertices);
}

}  // namespace
