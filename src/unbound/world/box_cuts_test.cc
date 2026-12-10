/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_reflect.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/structure/structure_style.hpp"

// Box cuts through their public contract: expandBoxCuts tiles exactly "host minus cuts" with
// valid boxes in the documented order and grid phase, the manifest parses and serializes "cuts",
// the bake expands, mirrors and rejects them with the documented messages, and the render-only
// grid offset survives flipLocalY and the .map.ubd round trip. Every expectation is a relation to
// the host and its cuts, never a tuned number.
namespace unbound {
namespace {

constexpr std::size_t k_index = 3;

StructurePrimitive host(double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive standardHost() { return host(2000.0, 1500.0, 1000.0); }

BoxCut cut(double cx, double cy, double cz, double hx, double hy, double hz) {
    return BoxCut{{cx, cy, cz}, {hx, hy, hz}};
}

// Host-local (x, y in the yaw frame, z) relative to the host centre, to world.
Vec3<double> toWorld(StructurePrimitive const& h, double x, double y, double z) {
    double const c = std::cos(h.yaw_rad);
    double const s = std::sin(h.yaw_rad);
    return {h.center_x_mm + c * x - s * y, h.center_y_mm + s * x + c * y, h.center_z_mm + z};
}

bool inCut(BoxCut const& c, double x, double y, double z) {
    return std::abs(x - c.center_mm[0]) <= c.half_mm[0] &&
           std::abs(y - c.center_mm[1]) <= c.half_mm[1] &&
           std::abs(z - c.center_mm[2]) <= c.half_mm[2];
}

bool expectedSolid(StructurePrimitive const& h, std::vector<BoxCut> const& cuts, double x, double y,
                   double z) {
    if (!structureContainsPoint(h, toWorld(h, x, y, z))) return false;
    for (BoxCut const& c : cuts) {
        if (inCut(c, x, y, z)) return false;
    }
    return true;
}

int piecesContaining(std::vector<StructurePrimitive> const& pieces, Vec3<double> const& p) {
    int n = 0;
    for (StructurePrimitive const& piece : pieces) n += structureContainsPoint(piece, p) ? 1 : 0;
    return n;
}

constexpr std::array<std::array<double, 3>, 7> k_probe = {
    {{0, 0, 0}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};

// Acceptance 1 over a sampled grid around the host: the pieces' union is "inside host and not in
// any cut" wherever that answer is the same within 1 mm on every axis (surface excepted), and no
// sampled point lies strictly inside (with its 1 mm neighbourhood) two pieces.
void expectTiles(StructurePrimitive const& h, std::vector<BoxCut> const& cuts,
                 std::vector<StructurePrimitive> const& pieces) {
    double const rx = h.half_x_mm + 400.0;
    double const ry = h.half_y_mm + 400.0;
    double const rz = h.half_z_mm + 300.0;
    int checked_solid = 0;
    int checked_air = 0;
    int mismatches = 0;
    int overlaps = 0;
    for (double x = -rx; x <= rx; x += 97.3) {
        for (double y = -ry; y <= ry; y += 89.1) {
            for (double z = -rz; z <= rz; z += 83.7) {
                bool const want = expectedSolid(h, cuts, x, y, z);
                bool stable = true;
                int strictly_inside = static_cast<int>(pieces.size());
                std::vector<bool> inside_all(pieces.size(), true);
                for (auto const& d : k_probe) {
                    double const px = x + d[0], py = y + d[1], pz = z + d[2];
                    stable = stable && expectedSolid(h, cuts, px, py, pz) == want;
                    for (std::size_t i = 0; i < pieces.size(); ++i) {
                        if (inside_all[i] &&
                            !structureContainsPoint(pieces[i], toWorld(h, px, py, pz))) {
                            inside_all[i] = false;
                            --strictly_inside;
                        }
                    }
                }
                if (strictly_inside > 1 && ++overlaps <= 3) {
                    ADD_FAILURE() << "two pieces overlap at local (" << x << ", " << y << ", " << z
                                  << ")";
                }
                if (!stable) continue;
                (want ? checked_solid : checked_air) += 1;
                bool const got = piecesContaining(pieces, toWorld(h, x, y, z)) > 0;
                if (got != want && ++mismatches <= 3) {
                    ADD_FAILURE() << "local (" << x << ", " << y << ", " << z << "): expected "
                                  << (want ? "solid" : "air");
                }
            }
        }
    }
    EXPECT_EQ(mismatches, 0);
    EXPECT_EQ(overlaps, 0);
    EXPECT_GT(checked_solid, 0);
    EXPECT_GT(checked_air, 0);
}

void expectValidBoxesLikeTheHost(StructurePrimitive const& h,
                                 std::vector<StructurePrimitive> const& pieces) {
    for (StructurePrimitive const& p : pieces) {
        EXPECT_EQ(p.kind, StructureKind::k_box);
        EXPECT_TRUE(boxShapeValid(p));
        EXPECT_DOUBLE_EQ(p.yaw_rad, h.yaw_rad);
        EXPECT_EQ(p.style, h.style);
    }
}

std::string errorOf(StructurePrimitive const& h, std::vector<BoxCut> const& cuts) {
    try {
        static_cast<void>(expandBoxCuts(h, cuts, k_index));
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

void expectError(StructurePrimitive const& h, std::vector<BoxCut> const& cuts,
                 std::string const& message) {
    std::string const what = errorOf(h, cuts);
    ASSERT_FALSE(what.empty()) << "expected a rejection containing: " << message;
    EXPECT_NE(what.find("map_compile: "), std::string::npos) << what;
    EXPECT_NE(what.find(message), std::string::npos) << what;
}

// --- expandBoxCuts: equivalence classes --------------------------------------

TEST(ExpandBoxCutsTest, NoCutsReturnsTheHostUnchanged) {
    StructurePrimitive h = standardHost();
    h.center_x_mm = 500.0;
    h.yaw_rad = 0.4;
    h.top_inset_neg_x_mm = 100.0;
    h.grid_offset_y_mm = 7.0;
    std::vector<StructurePrimitive> const pieces = expandBoxCuts(h, {}, k_index);
    ASSERT_EQ(pieces.size(), 1u);
    EXPECT_DOUBLE_EQ(pieces[0].center_x_mm, h.center_x_mm);
    EXPECT_DOUBLE_EQ(pieces[0].yaw_rad, h.yaw_rad);
    EXPECT_DOUBLE_EQ(pieces[0].half_x_mm, h.half_x_mm);
    EXPECT_DOUBLE_EQ(pieces[0].top_inset_neg_x_mm, h.top_inset_neg_x_mm);
    EXPECT_DOUBLE_EQ(pieces[0].grid_offset_y_mm, h.grid_offset_y_mm);
}

TEST(ExpandBoxCutsTest, ACavityFullyInsideLeavesTwentySixPieces) {
    StructurePrimitive const h = standardHost();
    std::vector<BoxCut> const cuts = {cut(200.0, -100.0, 50.0, 600.0, 500.0, 400.0)};
    std::vector<StructurePrimitive> const pieces = expandBoxCuts(h, cuts, k_index);
    EXPECT_EQ(pieces.size(), 26u);
    expectValidBoxesLikeTheHost(h, pieces);
    expectTiles(h, cuts, pieces);
}

TEST(ExpandBoxCutsTest, AThroughTunnelAlongOneAxisLeavesEightPieces) {
    StructurePrimitive const h = standardHost();
    std::vector<BoxCut> const cuts = {cut(0.0, 0.0, 100.0, 500.0, 3000.0, 400.0)};
    std::vector<StructurePrimitive> const pieces = expandBoxCuts(h, cuts, k_index);
    EXPECT_EQ(pieces.size(), 8u);
    expectValidBoxesLikeTheHost(h, pieces);
    expectTiles(h, cuts, pieces);
}

TEST(ExpandBoxCutsTest, ASlotThroughTwoAxesTiles) {
    StructurePrimitive const h = standardHost();
    std::vector<BoxCut> const cuts = {cut(300.0, 0.0, 0.0, 400.0, 3000.0, 3000.0)};
    std::vector<StructurePrimitive> const pieces = expandBoxCuts(h, cuts, k_index);
    expectValidBoxesLikeTheHost(h, pieces);
    expectTiles(h, cuts, pieces);
}

TEST(ExpandBoxCutsTest, ACutOverlappingACornerTiles) {
    StructurePrimitive const h = standardHost();
    std::vector<BoxCut> const cuts = {cut(2000.0, 1500.0, 1000.0, 700.0, 600.0, 500.0)};
    std::vector<StructurePrimitive> const pieces = expandBoxCuts(h, cuts, k_index);
    expectValidBoxesLikeTheHost(h, pieces);
    expectTiles(h, cuts, pieces);
}

TEST(ExpandBoxCutsTest, TwoCutsInSequenceTile) {
    StructurePrimitive const h = standardHost();
    std::vector<BoxCut> const cuts = {cut(0.0, 0.0, -300.0, 500.0, 3000.0, 300.0),
                                      cut(0.0, 0.0, 500.0, 3000.0, 400.0, 250.0)};
    std::vector<StructurePrimitive> const pieces = expandBoxCuts(h, cuts, k_index);
    expectValidBoxesLikeTheHost(h, pieces);
    expectTiles(h, cuts, pieces);
}

TEST(ExpandBoxCutsTest, AYawedHostTilesInItsOwnFrame) {
    StructurePrimitive h = standardHost();
    h.center_x_mm = 12000.0;
    h.center_y_mm = -4000.0;
    h.center_z_mm = 2500.0;
    h.yaw_rad = 0.7;
    std::vector<BoxCut> const cuts = {cut(-300.0, 0.0, 0.0, 500.0, 3000.0, 400.0)};
    std::vector<StructurePrimitive> const pieces = expandBoxCuts(h, cuts, k_index);
    EXPECT_EQ(pieces.size(), 8u);
    expectValidBoxesLikeTheHost(h, pieces);
    expectTiles(h, cuts, pieces);
}

TEST(ExpandBoxCutsTest, ATaperedHostWithATunnelInsideItsSlopesTiles) {
    StructurePrimitive h = standardHost();
    h.top_inset_neg_x_mm = 200.0;
    h.top_inset_pos_x_mm = 300.0;
    h.top_inset_neg_y_mm = 150.0;
    h.top_inset_pos_y_mm = 100.0;
    std::vector<BoxCut> const cuts = {cut(0.0, 0.0, 0.0, 600.0, 3000.0, 400.0)};
    std::vector<StructurePrimitive> const pieces = expandBoxCuts(h, cuts, k_index);
    expectValidBoxesLikeTheHost(h, pieces);
    expectTiles(h, cuts, pieces);
}

TEST(ExpandBoxCutsTest, PiecesCarryTheHostsStyle) {
    StructurePrimitive h = standardHost();
    h.style.fill_color = {0.1f, 0.2f, 0.3f, 1.0f};
    h.style.outline_color = {1.0f, 0.0f, 0.0f, 1.0f};
    std::vector<StructurePrimitive> const pieces =
        expandBoxCuts(h, {cut(0.0, 0.0, 0.0, 500.0, 3000.0, 400.0)}, k_index);
    expectValidBoxesLikeTheHost(h, pieces);
}

// --- expandBoxCuts: order and grid phase -------------------------------------

TEST(ExpandBoxCutsTest, PiecesComeByBandBottomUpThenXThenY) {
    StructurePrimitive const h = standardHost();
    std::vector<StructurePrimitive> const pieces =
        expandBoxCuts(h, {cut(200.0, -100.0, 50.0, 600.0, 500.0, 400.0)}, k_index);
    ASSERT_GE(pieces.size(), 2u);
    auto const key = [](StructurePrimitive const& p) {
        return std::tuple{p.center_z_mm - p.half_z_mm, p.center_x_mm - p.half_x_mm,
                          p.center_y_mm - p.half_y_mm};
    };
    for (std::size_t i = 1; i < pieces.size(); ++i) {
        EXPECT_LT(key(pieces[i - 1]), key(pieces[i])) << "piece " << i;
    }
}

TEST(ExpandBoxCutsTest, ASecondCutReplacesEachPieceItSplitsInPlaceWithItsSubPieces) {
    StructurePrimitive const h = standardHost();
    BoxCut const first = cut(0.0, 0.0, 0.0, 500.0, 3000.0, 400.0);
    BoxCut const second = cut(-1200.0, 0.0, 500.0, 300.0, 3000.0, 200.0);
    std::vector<StructurePrimitive> const once = expandBoxCuts(h, {first}, k_index);
    std::vector<StructurePrimitive> const twice = expandBoxCuts(h, {first, second}, k_index);

    auto const overlaps_second = [&](StructurePrimitive const& p) {
        double const lx = p.center_x_mm - h.center_x_mm;
        double const ly = p.center_y_mm - h.center_y_mm;
        double const lz = p.center_z_mm - h.center_z_mm;
        return std::abs(lx - second.center_mm[0]) < p.half_x_mm + second.half_mm[0] &&
               std::abs(ly - second.center_mm[1]) < p.half_y_mm + second.half_mm[1] &&
               std::abs(lz - second.center_mm[2]) < p.half_z_mm + second.half_mm[2];
    };
    std::vector<StructurePrimitive> expected;
    std::size_t split = 0;
    for (StructurePrimitive const& p : once) {
        if (!overlaps_second(p)) {
            expected.push_back(p);
            continue;
        }
        ++split;
        BoxCut const in_piece = cut(second.center_mm[0] - (p.center_x_mm - h.center_x_mm),
                                    second.center_mm[1] - (p.center_y_mm - h.center_y_mm),
                                    second.center_mm[2] - (p.center_z_mm - h.center_z_mm),
                                    second.half_mm[0], second.half_mm[1], second.half_mm[2]);
        std::vector<StructurePrimitive> const sub = expandBoxCuts(p, {in_piece}, k_index);
        expected.insert(expected.end(), sub.begin(), sub.end());
    }
    ASSERT_GT(split, 0u);
    ASSERT_LT(split, once.size());
    ASSERT_EQ(twice.size(), expected.size());
    for (std::size_t i = 0; i < twice.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_NEAR(twice[i].center_x_mm, expected[i].center_x_mm, 1e-6);
        EXPECT_NEAR(twice[i].center_y_mm, expected[i].center_y_mm, 1e-6);
        EXPECT_NEAR(twice[i].center_z_mm, expected[i].center_z_mm, 1e-6);
        EXPECT_NEAR(twice[i].half_x_mm, expected[i].half_x_mm, 1e-6);
        EXPECT_NEAR(twice[i].half_y_mm, expected[i].half_y_mm, 1e-6);
        EXPECT_NEAR(twice[i].half_z_mm, expected[i].half_z_mm, 1e-6);
    }
    expectTiles(h, {first, second}, twice);
}

TEST(ExpandBoxCutsTest, GridOffsetIsThePiecesLocalCentreFromTheHostsPlusTheHostsOwn) {
    StructurePrimitive h = standardHost();
    h.center_x_mm = 3000.0;
    h.center_y_mm = 1000.0;
    h.center_z_mm = 4000.0;
    h.yaw_rad = -0.6;
    h.grid_offset_x_mm = 11.0;
    h.grid_offset_y_mm = -23.0;
    h.grid_offset_z_mm = 37.0;
    std::vector<StructurePrimitive> const pieces =
        expandBoxCuts(h, {cut(100.0, 0.0, 0.0, 500.0, 3000.0, 400.0)}, k_index);
    double const c = std::cos(h.yaw_rad);
    double const s = std::sin(h.yaw_rad);
    for (StructurePrimitive const& p : pieces) {
        double const dx = p.center_x_mm - h.center_x_mm;
        double const dy = p.center_y_mm - h.center_y_mm;
        EXPECT_NEAR(p.grid_offset_x_mm, c * dx + s * dy + h.grid_offset_x_mm, 1e-6);
        EXPECT_NEAR(p.grid_offset_y_mm, -s * dx + c * dy + h.grid_offset_y_mm, 1e-6);
        EXPECT_NEAR(p.grid_offset_z_mm, p.center_z_mm - h.center_z_mm + h.grid_offset_z_mm, 1e-6);
    }
}

// --- expandBoxCuts: errors -----------------------------------------------------

TEST(ExpandBoxCutsTest, ACutTouchingTheHostOnlyOnAFaceMisses) {
    StructurePrimitive const h = standardHost();
    expectError(h, {cut(2500.0, 0.0, 0.0, 500.0, 500.0, 500.0)},
                "structure 3 cut 0 misses its host");
}

TEST(ExpandBoxCutsTest, ACutFarFromTheHostMisses) {
    StructurePrimitive const h = standardHost();
    expectError(h, {cut(0.0, 0.0, 9000.0, 500.0, 500.0, 500.0)},
                "structure 3 cut 0 misses its host");
}

TEST(ExpandBoxCutsTest, TheMissMessageNamesTheCutsOwnIndex) {
    StructurePrimitive const h = standardHost();
    expectError(h,
                {cut(0.0, 0.0, 0.0, 500.0, 3000.0, 400.0), cut(0.0, 0.0, 0.0, 400.0, 400.0, 300.0)},
                "structure 3 cut 1 misses its host");
}

TEST(ExpandBoxCutsTest, ACutCoveringTheHostCutsItAwayEntirely) {
    StructurePrimitive const h = standardHost();
    expectError(h, {cut(0.0, 0.0, 0.0, 2500.0, 2000.0, 1500.0)},
                "structure 3 is cut away entirely");
}

TEST(ExpandBoxCutsTest, APlaneCrossingTheSlopedSideFailsNamingThePlane) {
    StructurePrimitive h = standardHost();
    h.top_inset_neg_x_mm = 400.0;
    std::string const what = errorOf(h, {cut(-2500.0, 0.0, 0.0, 700.0, 3000.0, 3000.0)});
    ASSERT_FALSE(what.empty());
    EXPECT_NE(what.find("map_compile: "), std::string::npos) << what;
    EXPECT_NE(what.find("structure 3 cut 0: plane x = -1800"), std::string::npos) << what;
    EXPECT_NE(what.find("crosses the host's sloped side between z = -1000"), std::string::npos)
        << what;
}

TEST(ExpandBoxCutsTest, APlaneTouchingTheSlopedSideAtOneBandEndCountsAsCrossing) {
    StructurePrimitive h = standardHost();
    h.top_inset_pos_y_mm = 400.0;
    std::string const what = errorOf(h, {cut(0.0, 1500.0, 0.0, 3000.0, 400.0, 3000.0)});
    EXPECT_NE(what.find("structure 3 cut 0: plane y = 1100"), std::string::npos) << what;
}

// --- flipLocalY and the .map.ubd round trip of the grid offset --------------------

TEST(GridOffsetTest, FlipLocalYNegatesOnlyTheYOffset) {
    for (StructureKind kind : {StructureKind::k_box, StructureKind::k_wedge}) {
        StructurePrimitive s = standardHost();
        s.kind = kind;
        s.grid_offset_x_mm = 5.0;
        s.grid_offset_y_mm = -8.0;
        s.grid_offset_z_mm = 13.0;
        StructurePrimitive const f = flipLocalY(s);
        EXPECT_DOUBLE_EQ(f.grid_offset_x_mm, 5.0);
        EXPECT_DOUBLE_EQ(f.grid_offset_y_mm, 8.0);
        EXPECT_DOUBLE_EQ(f.grid_offset_z_mm, 13.0);
        EXPECT_DOUBLE_EQ(f.center_x_mm, s.center_x_mm);
        EXPECT_DOUBLE_EQ(f.yaw_rad, s.yaw_rad);
    }
}

std::string tempPath(char const* name) {
    char const* d = std::getenv("TEST_TMPDIR");
    return std::string(d != nullptr ? d : ".") + "/" + name;
}

ManifestSpec flatSpec() {
    ManifestSpec spec;
    spec.cell_size_mm = 1000.0;
    LayerSource src;
    src.heightmap_path = "layer.png";
    spec.layers.push_back(src);
    return spec;
}

LayerImage flatImage() {
    LayerImage image;
    image.width = 2;
    image.height = 2;
    image.samples = {10, 10, 10, 10};
    return image;
}

// --- manifest and bake ---------------------------------------------------------

std::string manifestWith(std::string const& structures, char const* mirror = "none") {
    return std::string(R"json({ "cell_size_mm": 1000, "mirror": ")json") + mirror +
           R"json(", "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
           "structures": [ )json" +
           structures + " ] }";
}

constexpr char const* k_tunnelled_box = R"json({ "kind": "box", "center_mm": [2500, 1800, 3000],
    "half_mm": [2000, 1500, 1000],
    "cuts": [ { "center_mm": [0, 0, 100], "half_mm": [500, 3000, 400] } ] })json";

void expectParseError(std::string const& text, std::string const& message) {
    try {
        static_cast<void>(parseManifest(text));
        ADD_FAILURE() << "expected a rejection containing: " << message;
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(message), std::string::npos) << e.what();
    }
}

void expectBakeError(ManifestSpec const& spec, std::string const& message) {
    try {
        static_cast<void>(bakeMap(spec, {flatImage()}));
        ADD_FAILURE() << "expected a rejection containing: " << message;
    } catch (std::runtime_error const& e) {
        EXPECT_NE(std::string(e.what()).find(message), std::string::npos) << e.what();
    }
}

TEST(MapCompileCutsTest, ParsesCutsInOrderIntoThePlacement) {
    ManifestSpec const spec = parseManifest(manifestWith(R"json({ "kind": "box",
        "center_mm": [0, 0, 0], "half_mm": [2000, 1500, 1000],
        "cuts": [ { "center_mm": [1, 2, 3], "half_mm": [4, 5, 6] },
                  { "center_mm": [-7, -8, -9], "half_mm": [10, 11, 12] } ] })json"));
    ASSERT_EQ(spec.placements.size(), 1u);
    std::vector<BoxCut> const& cuts = spec.placements[0].cuts;
    ASSERT_EQ(cuts.size(), 2u);
    EXPECT_EQ(cuts[0].center_mm, (std::array<double, 3>{1.0, 2.0, 3.0}));
    EXPECT_EQ(cuts[0].half_mm, (std::array<double, 3>{4.0, 5.0, 6.0}));
    EXPECT_EQ(cuts[1].center_mm, (std::array<double, 3>{-7.0, -8.0, -9.0}));
    EXPECT_EQ(cuts[1].half_mm, (std::array<double, 3>{10.0, 11.0, 12.0}));
}

TEST(MapCompileCutsTest, RejectsEachInvalidCutsKeyWithItsMessage) {
    expectParseError(manifestWith(R"json({ "kind": "wedge", "center_mm": [0, 0, 0],
        "half_mm": [2000, 1500, 1000],
        "cuts": [ { "center_mm": [0, 0, 0], "half_mm": [1, 1, 1] } ] })json"),
                     "structure.cuts: only a box can be cut");
    expectParseError(manifestWith(R"json({ "kind": "box", "center_mm": [0, 0, 0],
        "half_mm": [2000, 1500, 1000], "cuts": 5 })json"),
                     "structure.cuts must be an array");
    for (char const* half : {"[0, 1, 1]", "[1, -1, 1]", "[1, 1, 0]"}) {
        expectParseError(manifestWith(std::string(R"json({ "kind": "box", "center_mm": [0, 0, 0],
            "half_mm": [2000, 1500, 1000],
            "cuts": [ { "center_mm": [0, 0, 0], "half_mm": )json") +
                                      half + " } ] }"),
                         "structure.cuts.half_mm must be > 0");
    }
}

TEST(MapCompileCutsTest, SerializeRoundTripsTheCutsAndOmitsAnEmptyList) {
    ManifestSpec const spec = parseManifest(manifestWith(std::string(k_tunnelled_box) +
                                                         R"json(, { "kind": "box",
        "center_mm": [9000, 0, 0], "half_mm": [1000, 1000, 1000] })json"));
    std::string const json = serializeManifest(spec);
    ManifestSpec const back = parseManifest(json);
    ASSERT_EQ(back.placements.size(), 2u);
    ASSERT_EQ(back.placements[0].cuts.size(), spec.placements[0].cuts.size());
    EXPECT_EQ(back.placements[0].cuts[0].center_mm, spec.placements[0].cuts[0].center_mm);
    EXPECT_EQ(back.placements[0].cuts[0].half_mm, spec.placements[0].cuts[0].half_mm);
    EXPECT_TRUE(back.placements[1].cuts.empty());
    ManifestSpec const plain = parseManifest(manifestWith(R"json({ "kind": "box",
        "center_mm": [9000, 0, 0], "half_mm": [1000, 1000, 1000] })json"));
    EXPECT_EQ(serializeManifest(plain).find("\"cuts\""), std::string::npos);
}

TEST(MapCompileCutsTest, ABoxWithATunnelBakesToItsEightPieces) {
    GameMap const map = bakeMap(parseManifest(manifestWith(k_tunnelled_box)), {flatImage()});
    EXPECT_EQ(map.structures.size(), 8u);
}

TEST(MapCompileCutsTest, CutsOnAHandBuiltWedgePlacementFailTheBake) {
    ManifestSpec spec = flatSpec();
    StructurePrimitive w = standardHost();
    w.kind = StructureKind::k_wedge;
    spec.structures.push_back(w);
    StructurePlacement placement;
    placement.cuts = {cut(0.0, 0.0, 0.0, 500.0, 500.0, 500.0)};
    spec.placements.push_back(placement);
    expectBakeError(spec, "structure.cuts: only a box can be cut");
}

TEST(MapCompileCutsTest, BakeErrorsNameTheAuthoredStructureIndex) {
    ManifestSpec spec = flatSpec();
    StructurePrimitive plain = standardHost();
    plain.center_x_mm = 9000.0;
    spec.structures.push_back(plain);
    spec.placements.push_back({});
    StructurePrimitive cut_host = standardHost();
    spec.structures.push_back(cut_host);
    StructurePlacement placement;
    placement.cuts = {cut(0.0, 0.0, 9000.0, 500.0, 500.0, 500.0)};
    spec.placements.push_back(placement);
    expectBakeError(spec, "map_compile: structure 1 cut 0 misses its host");
}

TEST(MapCompileCutsTest, ANorthEastMirrorYieldsFourTimesThePieces) {
    GameMap const plain = bakeMap(parseManifest(manifestWith(k_tunnelled_box)), {flatImage()});
    GameMap const mirrored =
        bakeMap(parseManifest(manifestWith(k_tunnelled_box, "ne")), {flatImage()});
    EXPECT_EQ(mirrored.structures.size(), 4u * plain.structures.size());
}

TEST(MapCompileCutsTest, AnEastMirrorCopyOfEachPieceFollowsItAndNegatesItsYGridOffset) {
    GameMap const map = bakeMap(parseManifest(manifestWith(k_tunnelled_box, "e")), {flatImage()});
    ASSERT_EQ(map.structures.size(), 16u);
    for (std::size_t i = 0; i < map.structures.size(); i += 2) {
        StructurePrimitive const& piece = map.structures[i];
        StructurePrimitive const& copy = map.structures[i + 1];
        EXPECT_DOUBLE_EQ(copy.center_y_mm, piece.center_y_mm) << i;
        EXPECT_DOUBLE_EQ(copy.center_z_mm, piece.center_z_mm) << i;
        EXPECT_DOUBLE_EQ(copy.grid_offset_x_mm, piece.grid_offset_x_mm) << i;
        EXPECT_DOUBLE_EQ(copy.grid_offset_y_mm, -piece.grid_offset_y_mm) << i;
        EXPECT_DOUBLE_EQ(copy.grid_offset_z_mm, piece.grid_offset_z_mm) << i;
    }
}

TEST(MapCompileCutsTest, AnUncutBoxKeepsItsHandSetGridOffsetThroughTheBake) {
    ManifestSpec spec = flatSpec();
    StructurePrimitive s = standardHost();
    s.center_z_mm = 3000.0;
    s.grid_offset_x_mm = 250.0;
    s.grid_offset_y_mm = -125.5;
    s.grid_offset_z_mm = 40.0;
    spec.structures.push_back(s);
    spec.placements.push_back({});
    GameMap const map = bakeMap(spec, {flatImage()});
    ASSERT_EQ(map.structures.size(), 1u);
    EXPECT_DOUBLE_EQ(map.structures[0].grid_offset_x_mm, s.grid_offset_x_mm);
    EXPECT_DOUBLE_EQ(map.structures[0].grid_offset_y_mm, s.grid_offset_y_mm);
    EXPECT_DOUBLE_EQ(map.structures[0].grid_offset_z_mm, s.grid_offset_z_mm);
}

TEST(MapCompileCutsTest, PieceGridOffsetsSurviveTheUbdmapRoundTrip) {
    GameMap const map = bakeMap(parseManifest(manifestWith(k_tunnelled_box)), {flatImage()});
    bool any_offset = false;
    for (StructurePrimitive const& s : map.structures) {
        any_offset = any_offset || s.grid_offset_x_mm != 0.0 || s.grid_offset_z_mm != 0.0;
    }
    ASSERT_TRUE(any_offset) << "test setup: the tunnel's pieces sit off the host centre";
    std::string const path = tempPath("grid_offset.map.ubd");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    ASSERT_EQ(loaded.structures.size(), map.structures.size());
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        EXPECT_DOUBLE_EQ(loaded.structures[i].grid_offset_x_mm, map.structures[i].grid_offset_x_mm);
        EXPECT_DOUBLE_EQ(loaded.structures[i].grid_offset_y_mm, map.structures[i].grid_offset_y_mm);
        EXPECT_DOUBLE_EQ(loaded.structures[i].grid_offset_z_mm, map.structures[i].grid_offset_z_mm);
    }
}

TEST(MapCompileCutsTest, ExportWritesTheBakedPiecesWithoutACutsKey) {
    GameMap const map = bakeMap(parseManifest(manifestWith(k_tunnelled_box)), {flatImage()});
    std::string const dir = tempPath("");
    exportMap(map, dir, "cut_export");
    std::ifstream in(dir + "/cut_export.json");
    ASSERT_TRUE(in.good());
    std::stringstream text;
    text << in.rdbuf();
    EXPECT_EQ(text.str().find("\"cuts\""), std::string::npos);
    EXPECT_EQ(parseManifest(text.str()).structures.size(), map.structures.size());
}

TEST(MapCompileCutsTest, ExportedPiecesKeepTheirGridOffsetsThroughAReBake) {
    GameMap const map = bakeMap(parseManifest(manifestWith(k_tunnelled_box)), {flatImage()});
    std::string const dir = tempPath("grid_export");
    exportMap(map, dir, "grid_export");
    std::ifstream in(dir + "/grid_export.json");
    ASSERT_TRUE(in.good());
    std::stringstream text;
    text << in.rdbuf();
    GameMap const rebaked = bakeMap(parseManifest(text.str()), {flatImage()});
    ASSERT_EQ(rebaked.structures.size(), map.structures.size());
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        EXPECT_DOUBLE_EQ(rebaked.structures[i].grid_offset_x_mm, map.structures[i].grid_offset_x_mm)
            << i;
        EXPECT_DOUBLE_EQ(rebaked.structures[i].grid_offset_y_mm, map.structures[i].grid_offset_y_mm)
            << i;
        EXPECT_DOUBLE_EQ(rebaked.structures[i].grid_offset_z_mm, map.structures[i].grid_offset_z_mm)
            << i;
    }
}

TEST(MapCompileGridOffsetTest, ParsesTheKeyOnEveryKindAndDefaultsToZero) {
    for (char const* shape :
         {R"("kind": "box", "half_mm": [1000, 1000, 1000])",
          R"("kind": "sphere", "radius_mm": 800)",
          R"("kind": "arc", "radius_mm": 2000, "length_mm": 4000, "sweep_deg": 90)"}) {
        SCOPED_TRACE(shape);
        std::string const body = std::string(R"({ "center_mm": [0, 0, 3000], )") + shape;
        ManifestSpec const with =
            parseManifest(manifestWith(body + R"(, "grid_offset_mm": [250, -125.5, 40] })"));
        ASSERT_EQ(with.structures.size(), 1u);
        EXPECT_DOUBLE_EQ(with.structures[0].grid_offset_x_mm, 250.0);
        EXPECT_DOUBLE_EQ(with.structures[0].grid_offset_y_mm, -125.5);
        EXPECT_DOUBLE_EQ(with.structures[0].grid_offset_z_mm, 40.0);
        ManifestSpec const without = parseManifest(manifestWith(body + " }"));
        EXPECT_EQ(without.structures[0].grid_offset_x_mm, 0.0);
        EXPECT_EQ(without.structures[0].grid_offset_y_mm, 0.0);
        EXPECT_EQ(without.structures[0].grid_offset_z_mm, 0.0);
    }
}

TEST(MapCompileGridOffsetTest, RejectsAnythingButThreeNumbers) {
    for (char const* value : {"[1, 2]", "[1, 2, 3, 4]", R"([1, "a", 3])", "5"}) {
        expectParseError(manifestWith(std::string(R"({ "kind": "box", "center_mm": [0, 0, 0],
                "half_mm": [1000, 1000, 1000], "grid_offset_mm": )") +
                                      value + " }"),
                         "structure.grid_offset_mm");
    }
}

TEST(MapCompileGridOffsetTest, SerializeWritesANonZeroOffsetAndRoundTripsIt) {
    ManifestSpec spec = parseManifest(manifestWith(k_tunnelled_box));
    EXPECT_EQ(serializeManifest(spec).find("grid_offset_mm"), std::string::npos);
    spec.structures[0].grid_offset_y_mm = 333.25;
    ManifestSpec const back = parseManifest(serializeManifest(spec));
    EXPECT_DOUBLE_EQ(back.structures[0].grid_offset_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(back.structures[0].grid_offset_y_mm, 333.25);
    EXPECT_DOUBLE_EQ(back.structures[0].grid_offset_z_mm, 0.0);
}

}  // namespace
}  // namespace unbound
