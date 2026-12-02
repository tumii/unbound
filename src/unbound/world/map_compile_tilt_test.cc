/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The tilt keys of a box or wedge: parseManifest's pitch_deg / roll_deg grammar and check order,
// the serializeManifest round trip, and bakeMap's mirror copy of a tilted structure.
namespace unbound {
namespace {

constexpr double k_rad_eps = 1e-12;
constexpr double k_deg = std::numbers::pi / 180.0;

constexpr char const* k_kind_msg =
    "structure.pitch_deg and structure.roll_deg apply only to a box or wedge";
constexpr char const* k_pitch_type_msg = "structure.pitch_deg: expected a number";
constexpr char const* k_roll_type_msg = "structure.roll_deg: expected a number";
constexpr char const* k_pitch_range_msg = "structure.pitch_deg must be in [-90, 90]";
constexpr char const* k_roll_range_msg = "structure.roll_deg must be in [-180, 180]";
constexpr char const* k_carve_msg =
    "structure.carve_terrain: not supported on a tilted box or wedge";
constexpr char const* k_cuts_msg = "structure.cuts: not supported on a tilted box";
constexpr char const* k_wedge_half_msg = "structure.half_mm must be > 0 on a tilted wedge";

// The message of the runtime_error `f` throws, or "" when it throws none.
template <typename F>
std::string errorOf(F&& f) {
    try {
        f();
    } catch (std::runtime_error const& e) {
        return e.what();
    }
    return "";
}

bool containsText(std::string const& text, std::string const& part) {
    return text.find(part) != std::string::npos;
}

// A manifest with one structure whose keys are `keys` (without braces).
std::string manifest(std::string const& keys) {
    return R"json({ "cell_size_mm": 1000,
      "layers": [ { "heightmap": "l.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "structures": [ { "center_mm": [0, 0, 0], )json" +
           keys + " } ] }";
}

std::string boxKeys(std::string const& extra) {
    return R"("kind": "box", "half_mm": [1000, 1000, 500])" + extra;
}

std::string wedgeKeys(std::string const& half, std::string const& extra) {
    return R"("kind": "wedge", "half_mm": )" + half + extra;
}

std::string num(double v) {
    std::ostringstream out;
    out.precision(17);
    out << v;
    return out.str();
}

std::string tilt(double pitch, double roll) {
    return R"(, "pitch_deg": )" + num(pitch) + R"(, "roll_deg": )" + num(roll);
}

std::string parseError(std::string const& keys) {
    return errorOf([&] { (void)parseManifest(manifest(keys)); });
}

StructurePrimitive parseOne(std::string const& keys) {
    ManifestSpec const spec = parseManifest(manifest(keys));
    EXPECT_EQ(spec.structures.size(), 1u);
    return spec.structures.at(0);
}

constexpr char const* k_one_cut =
    R"(, "cuts": [ { "center_mm": [0, 0, 0], "half_mm": [200, 200, 200] } ])";

// --- parseManifest: accepted values --------------------------------------------------------

TEST(MapCompileTiltParse, BoxAndWedgeStorePitchAndRollInRadians) {
    for (std::string const& keys :
         {boxKeys(tilt(-25.0, 40.0)), wedgeKeys("[1000, 800, 500]", tilt(-25.0, 40.0))}) {
        StructurePrimitive const s = parseOne(keys);
        EXPECT_NEAR(s.pitch_rad, -25.0 * k_deg, k_rad_eps) << keys;
        EXPECT_NEAR(s.roll_rad, 40.0 * k_deg, k_rad_eps) << keys;
    }
}

TEST(MapCompileTiltParse, AbsentKeysGiveZero) {
    for (std::string const& keys : {boxKeys(""), wedgeKeys("[1000, 800, 500]", "")}) {
        StructurePrimitive const s = parseOne(keys);
        EXPECT_EQ(s.pitch_rad, 0.0) << keys;
        EXPECT_EQ(s.roll_rad, 0.0) << keys;
    }
}

TEST(MapCompileTiltParse, RangeBoundsAreIncluded) {
    for (double const pitch : {90.0, -90.0, 90.0 - 1e-6, -(90.0 - 1e-6)}) {
        StructurePrimitive const s = parseOne(boxKeys(tilt(pitch, 0.0)));
        EXPECT_NEAR(s.pitch_rad, pitch * k_deg, k_rad_eps) << pitch;
    }
    for (double const roll : {180.0, -180.0, 180.0 - 1e-6, -(180.0 - 1e-6)}) {
        StructurePrimitive const s = parseOne(boxKeys(tilt(0.0, roll)));
        EXPECT_NEAR(s.roll_rad, roll * k_deg, k_rad_eps) << roll;
    }
}

TEST(MapCompileTiltParse, JustOutsideTheRangeFails) {
    for (double const pitch : {90.0 + 1e-6, -(90.0 + 1e-6)}) {
        EXPECT_PRED2(containsText, parseError(boxKeys(tilt(pitch, 0.0))), k_pitch_range_msg)
            << pitch;
    }
    for (double const roll : {180.0 + 1e-6, -(180.0 + 1e-6)}) {
        EXPECT_PRED2(containsText, parseError(boxKeys(tilt(0.0, roll))), k_roll_range_msg) << roll;
    }
}

// --- parseManifest: kind and type ----------------------------------------------------------

TEST(MapCompileTiltParse, EitherKeyOnAnyOtherKindFails) {
    std::vector<std::string> const kinds = {
        R"("kind": "arc", "radius_mm": 1000, "sweep_deg": 180, "length_mm": 5000)",
        R"("kind": "bend", "radius_mm": 1000, "sweep_deg": 90, "bend_radius_mm": 3000, )"
        R"("bend_deg": 90)",
        R"("kind": "frustum", "bottom_radius_mm": 1000, "top_radius_mm": 500, )"
        R"("half_height_mm": 500)",
        R"("kind": "sphere", "radius_mm": 1000)",
    };
    for (std::string const& kind : kinds) {
        ASSERT_EQ(parseError(kind), "") << kind;  // the shape itself is valid
        EXPECT_PRED2(containsText, parseError(kind + R"(, "pitch_deg": 0)"), k_kind_msg) << kind;
        EXPECT_PRED2(containsText, parseError(kind + R"(, "roll_deg": 5)"), k_kind_msg) << kind;
    }
}

TEST(MapCompileTiltParse, NonNumberFails) {
    EXPECT_PRED2(containsText, parseError(boxKeys(R"(, "pitch_deg": "10")")), k_pitch_type_msg);
    EXPECT_PRED2(containsText, parseError(boxKeys(R"(, "roll_deg": "10")")), k_roll_type_msg);
}

// --- parseManifest: tilt rules with their untilted counterparts -----------------------------

TEST(MapCompileTiltParse, CarveOnATiltedStructureFails) {
    EXPECT_PRED2(containsText, parseError(boxKeys(R"(, "pitch_deg": 10, "carve_terrain": true)")),
                 k_carve_msg);
}

TEST(MapCompileTiltParse, CarveWithZeroOrNegativeZeroTiltIsAccepted) {
    for (char const* zero : {"0", "-0.0"}) {
        std::string const keys =
            boxKeys(std::string(R"(, "pitch_deg": )") + zero + R"(, "carve_terrain": true)");
        EXPECT_EQ(parseError(keys), "") << zero;
    }
}

TEST(MapCompileTiltParse, ACutOnATiltedBoxFails) {
    EXPECT_PRED2(containsText, parseError(boxKeys(std::string(R"(, "roll_deg": 10)") + k_one_cut)),
                 k_cuts_msg);
}

TEST(MapCompileTiltParse, AnEmptyCutsArrayOnATiltedBoxIsAccepted) {
    StructurePrimitive const s = parseOne(boxKeys(R"(, "roll_deg": 10, "cuts": [])"));
    EXPECT_NEAR(s.roll_rad, 10.0 * k_deg, k_rad_eps);
}

TEST(MapCompileTiltParse, ATiltedWedgeWithAHalfExtentAtMostZeroFails) {
    for (char const* half : {"[1000, 800, 0]", "[-1, 800, 500]"}) {
        EXPECT_PRED2(containsText, parseError(wedgeKeys(half, R"(, "roll_deg": 10)")),
                     k_wedge_half_msg)
            << half;
    }
}

TEST(MapCompileTiltParse, AnUntiltedWedgeKeepsItsHalfExtentsUnchecked) {
    for (char const* half : {"[1000, 800, 0]", "[-1, 800, 500]"}) {
        EXPECT_EQ(parseError(wedgeKeys(half, R"(, "pitch_deg": 0)")), "") << half;
    }
}

// --- parseManifest: check order ------------------------------------------------------------

TEST(MapCompileTiltParse, KindIsCheckedBeforeRange) {
    EXPECT_PRED2(containsText,
                 parseError(R"("kind": "sphere", "radius_mm": 1000, "pitch_deg": 200)"),
                 k_kind_msg);
}

TEST(MapCompileTiltParse, RollTypeIsCheckedBeforePitchRange) {
    EXPECT_PRED2(containsText, parseError(boxKeys(R"(, "pitch_deg": 100, "roll_deg": "x")")),
                 k_roll_type_msg);
}

TEST(MapCompileTiltParse, RangeIsCheckedBeforeCarve) {
    EXPECT_PRED2(containsText, parseError(boxKeys(R"(, "pitch_deg": 100, "carve_terrain": true)")),
                 k_pitch_range_msg);
}

TEST(MapCompileTiltParse, CarveIsCheckedBeforeCuts) {
    EXPECT_PRED2(
        containsText,
        parseError(boxKeys(std::string(R"(, "pitch_deg": 10, "carve_terrain": true)") + k_one_cut)),
        k_carve_msg);
}

TEST(MapCompileTiltParse, CarveIsCheckedBeforeWedgeHalf) {
    EXPECT_PRED2(
        containsText,
        parseError(wedgeKeys("[1000, 800, 0]", R"(, "roll_deg": 10, "carve_terrain": true)")),
        k_carve_msg);
}

TEST(MapCompileTiltParse, AnExistingCheckWinsOverEveryTiltRule) {
    std::string const keys = R"("kind": "box", "half_mm": [1000, 1000, 0], "pitch_deg": 200)";
    std::string const error = parseError(keys);
    EXPECT_PRED2(containsText, error, "structure.half_mm must be > 0 on a box");
    EXPECT_FALSE(containsText(error, k_pitch_range_msg));
}

// --- serializeManifest ---------------------------------------------------------------------

TEST(MapCompileTiltSerialize, TiltedBoxAndWedgeRoundTrip) {
    std::vector<std::pair<double, double>> const angles = {
        {-25.0, 40.0}, {0.0, 180.0}, {90.0, -180.0}, {-90.0, 180.0}, {10.0, 0.0}};
    for (auto const [pitch, roll] : angles) {
        for (std::string const& keys :
             {boxKeys(tilt(pitch, roll)), wedgeKeys("[1000, 800, 500]", tilt(pitch, roll))}) {
            ManifestSpec const spec = parseManifest(manifest(keys));
            ManifestSpec const again = parseManifest(serializeManifest(spec));
            ASSERT_EQ(again.structures.size(), 1u) << keys;
            EXPECT_EQ(again.structures[0].kind, spec.structures[0].kind) << keys;
            EXPECT_NEAR(again.structures[0].pitch_rad, spec.structures[0].pitch_rad, k_rad_eps)
                << keys;
            EXPECT_NEAR(again.structures[0].roll_rad, spec.structures[0].roll_rad, k_rad_eps)
                << keys;
        }
    }
}

TEST(MapCompileTiltSerialize, AnUntiltedBoxWritesNeitherKey) {
    std::string const text = serializeManifest(parseManifest(manifest(boxKeys(""))));
    EXPECT_FALSE(containsText(text, "pitch_deg"));
    EXPECT_FALSE(containsText(text, "roll_deg"));
}

TEST(MapCompileTiltSerialize, ABoxWithOnlyRollWritesOnlyRoll) {
    std::string const text =
        serializeManifest(parseManifest(manifest(boxKeys(R"(, "roll_deg": 15)"))));
    EXPECT_FALSE(containsText(text, "pitch_deg"));
    EXPECT_TRUE(containsText(text, "roll_deg"));
}

// --- bakeMap: mirror --------------------------------------------------------------------------

// 21 x 21 flat samples at 1 m, mirrored east, with one tilted tapered box west of the seam.
TEST(MapCompileTiltBake, MirrorCopyNegatesRollKeepsPitchAndMirrorsContainment) {
    ManifestSpec spec;
    spec.cell_size_mm = 1000.0;
    spec.mirror = MirrorMode::k_e;
    LayerSource src;
    src.heightmap_path = "layer.png";
    src.z_zero_mm = 0.0;
    src.z_step_mm = 1.0;
    spec.layers.push_back(src);
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = -4000.0;
    s.center_y_mm = 1000.0;
    s.center_z_mm = 3000.0;
    s.half_x_mm = 2000.0;
    s.half_y_mm = 1500.0;
    s.half_z_mm = 1000.0;
    s.top_inset_neg_x_mm = 300.0;
    s.top_inset_pos_x_mm = 900.0;
    s.top_inset_neg_y_mm = 200.0;
    s.top_inset_pos_y_mm = 700.0;
    s.yaw_rad = 30.0 * k_deg;
    s.pitch_rad = -25.0 * k_deg;
    s.roll_rad = 40.0 * k_deg;
    spec.structures.push_back(s);
    spec.placements.push_back(StructurePlacement{});

    constexpr std::uint32_t k_grid = 21;
    LayerImage image;
    image.width = k_grid;
    image.height = k_grid;
    image.samples.assign(static_cast<std::size_t>(k_grid) * k_grid, 0);
    std::ostringstream warnings;
    GameMap const map = bakeMap(spec, {image}, std::nullopt, warnings);

    ASSERT_EQ(map.structures.size(), 2u);
    StructurePrimitive const& original = map.structures[0];
    StructurePrimitive const& copy = map.structures[1];
    EXPECT_NEAR(copy.pitch_rad, original.pitch_rad, k_rad_eps);
    EXPECT_NEAR(copy.roll_rad, -original.roll_rad, k_rad_eps);
    EXPECT_NEAR(copy.center_y_mm, original.center_y_mm, 1e-6);
    EXPECT_NEAR(copy.center_z_mm, original.center_z_mm, 1e-6);

    // The seam: midway between the two centres (an east mirror reflects x).
    double const seam_x = 0.5 * (original.center_x_mm + copy.center_x_mm);
    int mismatches = 0;
    int inside = 0;
    for (double x = original.center_x_mm - 3000.0; x <= original.center_x_mm + 3000.0; x += 97.0) {
        for (double y = original.center_y_mm - 3000.0; y <= original.center_y_mm + 3000.0;
             y += 113.0) {
            for (double z = original.center_z_mm - 3000.0; z <= original.center_z_mm + 3000.0;
                 z += 251.0) {
                bool const a = structureContainsPoint(original, Vec3<double>{x, y, z});
                bool const b = structureContainsPoint(copy, Vec3<double>{2.0 * seam_x - x, y, z});
                inside += a ? 1 : 0;
                mismatches += (a != b) ? 1 : 0;
            }
        }
    }
    EXPECT_GT(inside, 0);
    EXPECT_EQ(mismatches, 0);
}

}  // namespace
}  // namespace unbound
