#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/core/units.hpp"
#include "src/fpsz/physics/layer_contact.hpp"
#include "src/fpsz/physics/movement_constraint.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/world/layer_sample.hpp"
#include "src/fpsz/world/map_data.hpp"

// Drives step() against the SHIPPED maps/cave.fpsmap rather than a hand-built
// fixture. The defects these tests cover were all invisible to synthetic
// fixtures and to direct calls on the classifier functions: they only appear
// when real input is run over the real geometry for many ticks, and the
// hand-built caves are too small and too axis-aligned to contain them.
//
// The cave (see maps/cave_source/gen_cave.py): a 400 x 400 m map on 4 m cells.
// Layer 0 is the cave floor, layer 1 the cavern ceiling, layer 2 the mountain's
// outer top (>= 40 m everywhere). Past a radius of ~184 m the ceiling has
// descended onto the floor, so out at the rim and the corners there is 40 m of
// solid rock between the floor and the top. Five shafts are punched through the
// slab, each lined with a ring of vertical wall cells.
namespace fpsz {
namespace {

constexpr char const* k_cave_path = "maps/cave.fpsmap";

// Map extent, in the units the geometry below is expressed in.
constexpr double k_half_extent_mm = 200'000.0;  // the corner is at (200 m, 200 m)
constexpr double k_central_shaft_radius_mm = 48'000.0;
// The rim wall of the central shaft: its columns sit one cell out from the last
// hole column, so the boundary the sim must not let a body cross is here.
constexpr double k_central_shaft_wall_mm = 50'000.0;

GameMap const& caveMap() {
    static GameMap const k_map = loadMap(k_cave_path);
    return k_map;
}

double mmOf(ExactLength v) { return static_cast<double>(v.numerical_value_in(mm)); }
double xMm(PlayerState const& s) { return mmOf(s.position.x); }
double yMm(PlayerState const& s) { return mmOf(s.position.y); }
double zMm(PlayerState const& s) { return mmOf(s.position.z); }

PlayerState agentAt(double x_mm, double y_mm, double z_mm) {
    PlayerState state;
    state.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                            exactLengthFromMm(std::llround(y_mm)),
                                            exactLengthFromMm(std::llround(z_mm))};
    state.prev_position = state.position;
    state.suit_type = SuitType::k_light;
    state.energy = LightSuit::energyMax();
    return state;
}

PlayerState stepAgent(PlayerState const& prev, PlayerInputState input, GameMap const& map) {
    input.timestamp = prev.timestamp;
    return step(prev, input, map, LightSuit{}, freeHeading());
}

// Jets drain, and a flight that runs the pool dry stops testing what it was
// aimed at, so the wall flights below refill it every tick.
PlayerState hoverStep(PlayerState prev, PlayerInputState input, GameMap const& map) {
    prev.energy = LightSuit::energyMax();
    return stepAgent(prev, input, map);
}

std::optional<double> layerHeightMm(GameMap const& map, std::size_t layer, double x_mm,
                                    double y_mm) {
    std::optional<LayerFace> const face = sampleLayerFace(map, layer, x_mm * mm, y_mm * mm);
    if (!face.has_value()) return std::nullopt;
    return face->height_mm.numerical_value_in(mm);
}

// How far INSIDE the mountain's rock a pose is: the rock is everything strictly
// between the cavern ceiling (layer 1) and the mountain top (layer 2), so a body
// is legally either on/above the top or at/below the ceiling, never between. 0
// wherever the column has no slab (a shaft, where both layers are holes).
double depthInsideRockMm(GameMap const& map, double x_mm, double y_mm, double z_mm) {
    std::optional<double> const ceiling = layerHeightMm(map, 1, x_mm, y_mm);
    std::optional<double> const top = layerHeightMm(map, 2, x_mm, y_mm);
    if (!ceiling.has_value() || !top.has_value()) return 0.0;
    if (z_mm >= *top || z_mm <= *ceiling) return 0.0;
    return std::min(*top - z_mm, z_mm - *ceiling);
}

std::uint16_t yawFromDegrees(double degrees) {
    return static_cast<std::uint16_t>(std::llround(degrees / 360.0 * 65536.0));
}

PlayerInputState walkingAt(std::uint16_t yaw) {
    PlayerInputState input;
    input.move_forward = true;  // free heading walks along view_yaw
    input.view_yaw = yaw;
    return input;
}

// Walks from a start on the mountain top along `yaw`. The only legitimate way
// off the top is through a shaft mouth (a column where the top layer is a hole),
// so until the body reaches one it must stay ON the surface, and after it has it
// must at least never be inside the rock. Hands back the settled state so a
// caller can pin where it ended up.
void walkTheTop(GameMap const& map, double x_mm, double y_mm, double yaw_degrees, int ticks,
                std::string const& what, PlayerState* settled) {
    std::optional<double> const start_top = layerHeightMm(map, 2, x_mm, y_mm);
    ASSERT_TRUE(start_top.has_value()) << what << ": start is not on the mountain top";
    PlayerState state = agentAt(x_mm, y_mm, *start_top);
    PlayerInputState const walk = walkingAt(yawFromDegrees(yaw_degrees));
    bool down_a_shaft = false;
    for (int t = 0; t < ticks; ++t) {
        state = stepAgent(state, walk, map);
        std::string const where = what + " at tick " + std::to_string(t) + " (" +
                                  std::to_string(xMm(state)) + ", " + std::to_string(yMm(state)) +
                                  ", " + std::to_string(zMm(state)) + ")";
        std::optional<double> const top = layerHeightMm(map, 2, xMm(state), yMm(state));
        down_a_shaft = down_a_shaft || !top.has_value();
        if (!down_a_shaft) {
            // A climb costs a few millimetres of hop; a fall through the top cost
            // a body height, and then 40 m more.
            ASSERT_GE(zMm(state), *top - 2.0) << where << ": under the mountain top";
            ASSERT_LE(zMm(state), *top + 1000.0) << where << ": flung off the mountain top";
        } else {
            double const depth = depthInsideRockMm(map, xMm(state), yMm(state), zMm(state));
            ASSERT_LE(depth, 1.0) << where << ": " << depth << " mm inside the rock";
        }
    }
    *settled = state;
}

// --- the mountain top holds the body up (fixed) ------------------------------

// The exact reproduction of the fall-through: at (150 m, 0) the mountain top is
// at 52186.6 mm, which the body's whole-millimetre z can only sit a fraction
// under. Walking WEST is walking uphill, so the destination column's top surface
// is above that z as well -- and the classification read the body as being under
// the slab, made the cavern ceiling 40 m below its support, and the head-room
// clamp then dropped it a body height into the rock. One tick was enough.
TEST(CaveMountainTop, WalkingUphillStaysOnTheSurfaceInsteadOfDroppingThroughIt) {
    GameMap const& map = caveMap();
    std::optional<double> const start_top = layerHeightMm(map, 2, 150'000.0, 0.0);
    ASSERT_TRUE(start_top.has_value());

    PlayerState state = agentAt(150'000.0, 0.0, *start_top);
    // West, up the dome. 90 ticks stops short of the +x side shaft's mouth at
    // 140 m, so the whole run stays on the top with nowhere legitimate to fall.
    PlayerInputState const walk = walkingAt(yawFromDegrees(180.0));
    for (int t = 0; t < 90; ++t) {
        state = stepAgent(state, walk, map);
        std::optional<double> const top = layerHeightMm(map, 2, xMm(state), yMm(state));
        ASSERT_TRUE(top.has_value()) << "left the mountain top at tick " << t;
        // Never under the surface (the defect dropped it a body height, then 40 m
        // to the cave floor), and never launched off it either -- climbing a
        // slope costs a few millimetres of hop, nothing more.
        ASSERT_GE(zMm(state), *top - 2.0) << "under the mountain top at tick " << t;
        ASSERT_LE(zMm(state), *top + 1000.0) << "flung off the mountain top at tick " << t;
    }
    EXPECT_LT(xMm(state), 149'000.0) << "never actually walked uphill";
    EXPECT_GT(zMm(state), *start_top) << "walked uphill without gaining height";
}

// The verification gap the earlier work left: it walked east/west/north/south,
// which reach the closed rim at ~172 m, and never a diagonal -- but the corners
// are at ~283 m, and out there the ceiling has landed on the floor, so falling
// through the top drops the body 40 m to the cave floor with solid rock over it.
TEST(CaveMountainTop, WalkingInFromACornerNeverEndsUpUnderTheRock) {
    GameMap const& map = caveMap();
    struct Corner {
        double x_mm;
        double y_mm;
        double inward_yaw_degrees;
    };
    constexpr Corner k_corners[] = {
        {k_half_extent_mm - 10'000.0, k_half_extent_mm - 10'000.0, 225.0},
        {-(k_half_extent_mm - 10'000.0), k_half_extent_mm - 10'000.0, 315.0},
        {-(k_half_extent_mm - 10'000.0), -(k_half_extent_mm - 10'000.0), 45.0},
        {k_half_extent_mm - 10'000.0, -(k_half_extent_mm - 10'000.0), 135.0},
    };
    for (Corner const& corner : k_corners) {
        std::string const what =
            "corner (" + std::to_string(corner.x_mm) + ", " + std::to_string(corner.y_mm) + ")";
        PlayerState state;
        ASSERT_NO_FATAL_FAILURE(walkTheTop(map, corner.x_mm, corner.y_mm, corner.inward_yaw_degrees,
                                           600, what, &state));
        // The inward diagonal from a corner crosses no shaft in 600 ticks, so the
        // body must still be up on the mountain, not on the cave floor under it.
        std::optional<double> const top = layerHeightMm(map, 2, xMm(state), yMm(state));
        ASSERT_TRUE(top.has_value()) << what;
        EXPECT_GE(zMm(state), *top - 2.0) << what << ": ended up under the top";
        EXPECT_GT(zMm(state), 30'000.0) << what << ": ended up down on the cave floor";
    }
}

// The whole surface, not just the rays anyone thought to try: every 22.5 degrees
// from several radii, out to and back from the rim. A body walking anywhere on
// the mountain is either on top of it or has gone down a shaft -- never inside.
TEST(CaveMountainTop, NoHeadingFromAnyRadiusEverPutsTheBodyInsideTheRock) {
    GameMap const& map = caveMap();
    for (double radius_mm : {70'000.0, 120'000.0, 170'000.0}) {
        for (int spoke = 0; spoke < 16; ++spoke) {
            double const spoke_degrees = spoke * 22.5;
            double const angle = spoke_degrees * M_PI / 180.0;
            double const x_mm = std::cos(angle) * radius_mm;
            double const y_mm = std::sin(angle) * radius_mm;
            if (!layerHeightMm(map, 2, x_mm, y_mm).has_value()) continue;  // a shaft mouth
            for (double heading : {spoke_degrees, spoke_degrees + 180.0}) {
                std::string const what =
                    "r=" + std::to_string(radius_mm) + " heading=" + std::to_string(heading);
                PlayerState settled;
                ASSERT_NO_FATAL_FAILURE(walkTheTop(map, x_mm, y_mm, heading, 300, what, &settled));
            }
        }
    }
}

// --- shaft walls: KNOWN BROKEN, pinned until the curved-wall rebuild ----------
//
// Both failures below are the same defect, and neither is fixable by adjusting
// the current per-cell plane solve -- the geometry itself is wrong (see the
// analysis in ISSUES). Walls are being rebuilt as curved geometry; the DISABLED
// tests are that rebuild's acceptance criteria, and each is paired with a pin
// asserting today's WRONG behavior so the break cannot go quiet. When the
// rebuild lands, each pin fails and must be deleted with its DISABLED_ twin
// enabled.

// The footprint the flights below use: hovering, so the body holds the altitude
// that puts it inside the wall records' vertical span.
PlayerInputState hovering() {
    PlayerInputState input;
    input.jet_modifier_held = true;
    return input;
}

PlayerState launched(double x_mm, double y_mm, double z_mm, double vx, double vy) {
    PlayerState state = agentAt(x_mm, y_mm, z_mm);
    state.velocity =
        Vec3<ExactSpeed>{static_cast<std::int64_t>(std::llround(vx)) * (mm / s),
                         static_cast<std::int64_t>(std::llround(vy)) * (mm / s), 0 * (mm / s)};
    return state;
}

// Straight out of the central shaft at 20 degrees: not at a rim cell whose face
// runs along an axis, but at the SEAM where two such runs meet and the rim
// column carries a diagonal normal. The face there is offset a full cell
// diagonal (2828 mm) from its own column, so by the time the footprint probe
// reveals that column the body is already behind the plane -- and a face is only
// solid from the side it lines, so being behind it means nothing blocks at all.
double maxRadiusLeavingTheCentralShaft(GameMap const& map, double heading_degrees, int ticks) {
    double const angle = heading_degrees * M_PI / 180.0;
    PlayerState state =
        launched(0.0, 0.0, 40'000.0, std::cos(angle) * 20'000.0, std::sin(angle) * 20'000.0);
    PlayerInputState const hover = hovering();
    double max_radius_mm = 0.0;
    for (int t = 0; t < ticks; ++t) {
        state = hoverStep(state, hover, map);
        max_radius_mm = std::max(max_radius_mm, std::hypot(xMm(state), yMm(state)));
    }
    return max_radius_mm;
}

TEST(CaveShaftWall, DISABLED_BlocksAtTheSeamWhereTwoWallSegmentsMeet) {
    GameMap const& map = caveMap();
    // Along an axis the rim already holds, so the seam is the whole difference.
    EXPECT_LE(maxRadiusLeavingTheCentralShaft(map, 0.0, 300), k_central_shaft_wall_mm);
    EXPECT_LE(maxRadiusLeavingTheCentralShaft(map, 20.0, 300), k_central_shaft_wall_mm);
    EXPECT_LE(maxRadiusLeavingTheCentralShaft(map, 200.0, 300), k_central_shaft_wall_mm);
}

// DEFECT PIN -- delete when the curved-wall rebuild lands and enable
// DISABLED_BlocksAtTheSeamWhereTwoWallSegmentsMeet above.
TEST(CaveShaftWall, DefectPinSeamsLetTheBodyOutOfTheShaft) {
    GameMap const& map = caveMap();
    EXPECT_LE(maxRadiusLeavingTheCentralShaft(map, 0.0, 300), k_central_shaft_wall_mm)
        << "an axis-aligned rim face has always held; only the seams leak";
    EXPECT_LE(maxRadiusLeavingTheCentralShaft(map, 90.0, 300), k_central_shaft_wall_mm);
    EXPECT_GT(maxRadiusLeavingTheCentralShaft(map, 20.0, 300), 55'000.0);
    EXPECT_GT(maxRadiusLeavingTheCentralShaft(map, 200.0, 300), 55'000.0);
}

// The second half of the same defect: a wall face is solid ONLY from the opening
// it lines, so a body that reaches the rock side of one passes straight through
// into the shaft. A wall cell is solid rock; it should stop a body from either
// side.
double flyIntoTheCentralShaftFromTheRock(GameMap const& map, int ticks) {
    // 60 m east of the shaft centre is inside the slab (the hole ends at 48 m and
    // its rim column is at 52 m), at an altitude between the cavern ceiling and
    // the mountain top -- i.e. in solid rock, level with the wall records.
    PlayerState state = launched(60'000.0, 0.0, 40'000.0, -20'000.0, 0.0);
    PlayerInputState const hover = hovering();
    double min_x_mm = xMm(state);
    for (int t = 0; t < ticks; ++t) {
        state = hoverStep(state, hover, map);
        min_x_mm = std::min(min_x_mm, xMm(state));
    }
    return min_x_mm;
}

TEST(CaveShaftWall, DISABLED_BlocksFromTheRockSideAsWellAsFromTheOpening) {
    GameMap const& map = caveMap();
    EXPECT_GE(flyIntoTheCentralShaftFromTheRock(map, 300), k_central_shaft_wall_mm);
}

// DEFECT PIN -- delete when the curved-wall rebuild lands and enable
// DISABLED_BlocksFromTheRockSideAsWellAsFromTheOpening above.
TEST(CaveShaftWall, DefectPinAWallIsTransparentFromTheRockSide) {
    GameMap const& map = caveMap();
    EXPECT_LT(flyIntoTheCentralShaftFromTheRock(map, 300), k_central_shaft_radius_mm)
        << "the body should not have been able to enter the shaft through its wall";
}

}  // namespace
}  // namespace fpsz
