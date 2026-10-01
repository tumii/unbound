#include "src/unbound/render/ski_dish.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/ski_dish_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"

// skiDishPose / skiDishSliceProfile (render/ski_dish.hpp \detail): every class of the pose's
// \detail, stated as relations to the suit radius and the owning tuning constants.
namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_tol = 1e-9;

double suitRadiusMm(suit::SuitType t) {
    return static_cast<double>(suit::describe(t).radius.numerical_value_in(mm));
}

PlayerState skier(suit::SuitType suit_type, Vec3<double> ski_axis, std::int64_t z_mm = 0) {
    PlayerState s;
    s.suit_type = suit_type;
    s.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, z_mm * mm};
    s.body.skiing = true;
    s.body.ski_axis = ski_axis;
    return s;
}

double len(Vec3d const& v) { return std::sqrt(dot(v, v)); }

void expectUnitAndPerpendicular(SkiDishPose const& p) {
    EXPECT_NEAR(len(p.up), 1.0, 1e-9);
    EXPECT_NEAR(len(p.long_axis), 1.0, 1e-9);
    EXPECT_NEAR(dot(p.up, p.long_axis), 0.0, 1e-9);
}

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

TEST(SkiDishPoseTest, NotSkiingHasNoDish) {
    GameMap const map = flatFloor();
    PlayerState s = skier(suit::SuitType::k_medium, Vec3<double>{1.0, 0.0, 0.0});
    s.body.skiing = false;
    EXPECT_FALSE(skiDishPose(s, map).has_value());
}

TEST(SkiDishPoseTest, OmniSkiIsARoundDishOfTheOmniScaleTimesTheSuitRadius) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        std::optional<SkiDishPose> const p = skiDishPose(skier(t, Vec3<double>{}), map);
        ASSERT_TRUE(p.has_value());
        double const r = suitRadiusMm(t);
        EXPECT_NEAR(p->long_radius_mm, k_ski_dish_omni_radius_scale * r, k_tol);
        EXPECT_NEAR(p->short_radius_mm, p->long_radius_mm, k_tol);
        EXPECT_NEAR(p->height_mm, k_ski_dish_height_mm, k_tol);
        expectUnitAndPerpendicular(*p);
    }
}

TEST(SkiDishPoseTest, DirectionalSkiIsAnEllipseAlongTheProjectedAxis) {
    GameMap const map = flatFloor();
    double const s2 = std::sqrt(0.5);
    for (suit::SuitType const t : k_suits) {
        // A ski axis with an up component: the long axis is its projection into the dish plane.
        std::optional<SkiDishPose> const p = skiDishPose(skier(t, Vec3<double>{s2, 0.0, s2}), map);
        ASSERT_TRUE(p.has_value());
        double const r = suitRadiusMm(t);
        EXPECT_NEAR(p->long_radius_mm, k_ski_dish_long_radius_scale * r, k_tol);
        EXPECT_NEAR(p->short_radius_mm, k_ski_dish_short_radius_scale * r, k_tol);
        EXPECT_GT(p->long_radius_mm, p->short_radius_mm);
        EXPECT_NEAR(p->long_axis.x, 1.0, 1e-9);
        EXPECT_NEAR(p->long_axis.y, 0.0, 1e-9);
        EXPECT_NEAR(p->long_axis.z, 0.0, 1e-9);
        expectUnitAndPerpendicular(*p);
    }
}

// Feet above flat ground: the lowest point already clears it, so no lift.
TEST(SkiDishPoseTest, TheBottomIsTheFeetWhenTheDishAlreadyClearsTheGround) {
    GameMap const map = flatFloor();
    std::optional<SkiDishPose> const p =
        skiDishPose(skier(suit::SuitType::k_light, Vec3<double>{0.0, 1.0, 0.0}, 120), map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(p->bottom_mm.x, 0.0, k_tol);
    EXPECT_NEAR(p->bottom_mm.y, 0.0, k_tol);
    EXPECT_NEAR(p->bottom_mm.z, 120.0, k_tol);
}

TEST(SkiDishPoseTest, ASkiAxisParallelToUpIsTreatedAsOmni) {
    GameMap const map = flatFloor();
    std::optional<SkiDishPose> const p =
        skiDishPose(skier(suit::SuitType::k_heavy, Vec3<double>{0.0, 0.0, 1.0}), map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(p->long_radius_mm,
                k_ski_dish_omni_radius_scale * suitRadiusMm(suit::SuitType::k_heavy), k_tol);
    EXPECT_NEAR(p->short_radius_mm, p->long_radius_mm, k_tol);
    expectUnitAndPerpendicular(*p);
}

TEST(SkiDishPoseTest, UpIsTheAttachNormalWhenSupportedByAFace) {
    GameMap const map = flatFloor();
    for (bool const wall : {false, true}) {
        PlayerState s = skier(suit::SuitType::k_medium, Vec3<double>{0.0, 0.0, 1.0}, 1500);
        s.body.structure_supported = !wall;
        s.body.wall_supported = wall;
        s.body.attach_normal = Vec3<double>{2.0, 0.0, 0.0};  // not unit: up is its normalization
        std::optional<SkiDishPose> const p = skiDishPose(s, map);
        ASSERT_TRUE(p.has_value());
        EXPECT_NEAR(p->up.x, 1.0, 1e-9);
        EXPECT_NEAR(p->up.y, 0.0, 1e-9);
        EXPECT_NEAR(p->up.z, 0.0, 1e-9);
        // The ski axis (world up) now lies in the dish plane: directional, long along +z.
        EXPECT_NEAR(p->long_axis.z, 1.0, 1e-9);
        EXPECT_GT(p->long_radius_mm, p->short_radius_mm);
    }
}

// tiltedSlabWithSolidGapWall's layer 0 is a plane sloped along x with its analytic normal baked.
TEST(SkiDishPoseTest, UpIsTheGroundNormalWhenTheFeetAreWithinToleranceOfASlope) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    GroundSample const g = sampleGround(map, 0.0 * mm, 0.0 * mm);
    Vec3d const n = normalized(Vec3d{g.normal_x, g.normal_y, g.normal_z});
    ASSERT_GT(std::abs(n.x), 0.01) << "fixture should be sloped";
    auto const ground_z =
        static_cast<std::int64_t>(std::lround(g.height_mm.numerical_value_in(mm)));
    auto const tol = static_cast<std::int64_t>(k_ski_dish_ground_tolerance_mm);
    for (std::int64_t const above : {std::int64_t{0}, tol / 2, tol}) {
        std::optional<SkiDishPose> const p =
            skiDishPose(skier(suit::SuitType::k_light, Vec3<double>{}, ground_z + above), map);
        ASSERT_TRUE(p.has_value());
        EXPECT_NEAR(p->up.x, n.x, 1e-6) << "above " << above;
        EXPECT_NEAR(p->up.y, n.y, 1e-6) << "above " << above;
        EXPECT_NEAR(p->up.z, n.z, 1e-6) << "above " << above;
        expectUnitAndPerpendicular(*p);
    }
}

TEST(SkiDishPoseTest, UpIsWorldUpWhenTheFeetAreBeyondToleranceAboveTheGround) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    GroundSample const g = sampleGround(map, 0.0 * mm, 0.0 * mm);
    auto const ground_z =
        static_cast<std::int64_t>(std::lround(g.height_mm.numerical_value_in(mm)));
    auto const tol = static_cast<std::int64_t>(k_ski_dish_ground_tolerance_mm);
    std::optional<SkiDishPose> const p =
        skiDishPose(skier(suit::SuitType::k_light, Vec3<double>{}, ground_z + tol + 1000), map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(p->up.x, 0.0, 1e-9);
    EXPECT_NEAR(p->up.y, 0.0, 1e-9);
    EXPECT_NEAR(p->up.z, 1.0, 1e-9);
}

// -- Terrain lift ------------------------------------------------------------

// A 9x9, 2000 mm grid whose layer 0 is a V trough along y, height slope * |x| (exactly
// representable by the triangles: the kink sits on the x = 0 vertex column).
GameMap troughAlongY(double slope) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [slope](double x_mm, double) { return slope * std::abs(x_mm); }));
    buildRegionIndex(&map);
    return map;
}

TEST(SkiDishPoseTest, FeetOnFlatGroundLiftTheDishByExactlyTheClearance) {
    GameMap const map = flatFloor();
    std::optional<SkiDishPose> const p =
        skiDishPose(skier(suit::SuitType::k_medium, Vec3<double>{}, 0), map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(p->up.z, 1.0, 1e-9);
    EXPECT_NEAR(p->bottom_mm.x, 0.0, k_tol);
    EXPECT_NEAR(p->bottom_mm.y, 0.0, k_tol);
    EXPECT_NEAR(p->bottom_mm.z, k_ski_dish_ground_clearance_mm, 1e-6);
}

TEST(SkiDishPoseTest, FeetSunkIntoFlatGroundLiftTheDishToTheClearanceAboveIt) {
    GameMap const map = flatFloor();
    for (std::int64_t const sunk : {std::int64_t{10}, std::int64_t{200}}) {
        std::optional<SkiDishPose> const p =
            skiDishPose(skier(suit::SuitType::k_light, Vec3<double>{1.0, 0.0, 0.0}, -sunk), map);
        ASSERT_TRUE(p.has_value());
        EXPECT_NEAR(p->bottom_mm.z, k_ski_dish_ground_clearance_mm, 1e-6) << "sunk " << sunk;
    }
}

TEST(SkiDishPoseTest, FeetInsideTheClearanceBandLiftOnlyTheShortfall) {
    GameMap const map = flatFloor();
    auto const above = static_cast<std::int64_t>(k_ski_dish_ground_clearance_mm / 2.0);
    std::optional<SkiDishPose> const p =
        skiDishPose(skier(suit::SuitType::k_heavy, Vec3<double>{}, above), map);
    ASSERT_TRUE(p.has_value());
    // d = -above, so the lift is clearance - above and the dish ends at the clearance.
    EXPECT_NEAR(p->bottom_mm.z, k_ski_dish_ground_clearance_mm, 1e-6);
}

// On a planar slope the tilted cap lies wholly above the tangent plane, so the largest excess is
// the lowest point's own (ground minus feet) and the dish ends at the clearance above the ground.
TEST(SkiDishPoseTest, OnAPlanarSlopeTheDishIsLiftedToTheClearanceAboveTheGround) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    GroundSample const g = sampleGround(map, 0.0 * mm, 0.0 * mm);
    double const ground = g.height_mm.numerical_value_in(mm);
    auto const ground_z = static_cast<std::int64_t>(std::lround(ground));
    for (std::int64_t const sink : {std::int64_t{0}, std::int64_t{100}}) {
        std::optional<SkiDishPose> const p = skiDishPose(
            skier(suit::SuitType::k_light, Vec3<double>{0.0, 1.0, 0.0}, ground_z - sink), map);
        ASSERT_TRUE(p.has_value());
        ASSERT_GT(std::abs(p->up.x), 0.01) << "the dish should lie on the slope";
        EXPECT_NEAR(p->bottom_mm.z, ground + k_ski_dish_ground_clearance_mm, 1e-3)
            << "sink " << sink;
        EXPECT_NEAR(p->bottom_mm.x, 0.0, k_tol);
        EXPECT_NEAR(p->bottom_mm.y, 0.0, k_tol);
    }
}

TEST(SkiDishPoseTest, OnASlopeWithTheFeetWellAboveTheGroundThereIsNoLift) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    GroundSample const g = sampleGround(map, 0.0 * mm, 0.0 * mm);
    auto const ground_z =
        static_cast<std::int64_t>(std::lround(g.height_mm.numerical_value_in(mm)));
    std::int64_t const feet = ground_z + static_cast<std::int64_t>(k_ski_dish_ground_tolerance_mm);
    std::optional<SkiDishPose> const p =
        skiDishPose(skier(suit::SuitType::k_light, Vec3<double>{}, feet), map);
    ASSERT_TRUE(p.has_value());
    ASSERT_GT(std::abs(p->up.x), 0.01);
    EXPECT_NEAR(p->bottom_mm.z, static_cast<double>(feet), k_tol);
}

// Ground rising under the rim (a trough steeper than the cap) lifts the dish by more than the
// clearance, and never past the cap of height_mm plus the clearance.
TEST(SkiDishPoseTest, GroundRisingUnderTheRimLiftsTheDishPastTheClearance) {
    constexpr double k_slope = 1.0;
    GameMap const map = troughAlongY(k_slope);
    std::optional<SkiDishPose> const p =
        skiDishPose(skier(suit::SuitType::k_heavy, Vec3<double>{}, 0), map);
    ASSERT_TRUE(p.has_value());
    ASSERT_NEAR(p->up.z, 1.0, 1e-6) << "the trough's floor should read as level";
    ASSERT_GT(k_slope * p->long_radius_mm, p->height_mm) << "the trough must outgrow the cap";
    EXPECT_GT(p->bottom_mm.z, k_ski_dish_ground_clearance_mm + 1.0);
    EXPECT_LE(p->bottom_mm.z, p->height_mm + k_ski_dish_ground_clearance_mm + 1e-6);
}

TEST(SkiDishPoseTest, ADeepTroughLiftsTheDishExactlyToTheCap) {
    for (suit::SuitType const t : k_suits) {
        GameMap const map = troughAlongY(5.0);
        std::optional<SkiDishPose> const p = skiDishPose(skier(t, Vec3<double>{}, 0), map);
        ASSERT_TRUE(p.has_value());
        ASSERT_NEAR(p->up.z, 1.0, 1e-6);
        ASSERT_GT(5.0 * p->long_radius_mm, 2.0 * p->height_mm) << "the trough must hit the cap";
        EXPECT_NEAR(p->bottom_mm.z, p->height_mm + k_ski_dish_ground_clearance_mm, 1e-6);
    }
}

// The 17 documented sample points of a pose's cap surface.
std::vector<Vec3d> dishSamples(SkiDishPose const& p) {
    double const m = k_ski_dish_mesh_height;
    double const big_r = (1.0 + m * m) / (2.0 * m);
    auto const h = [&](double f) {
        return (big_r - std::sqrt(big_r * big_r - f * f)) * p.height_mm / m;
    };
    Vec3d const& u = p.up;
    Vec3d const& l = p.long_axis;
    Vec3d const side{u.y * l.z - u.z * l.y, u.z * l.x - u.x * l.z, u.x * l.y - u.y * l.x};
    std::vector<Vec3d> out{p.bottom_mm};
    for (double const f : {0.5, 1.0}) {
        for (int k = 0; k < 8; ++k) {
            double const a = k * std::numbers::pi / 4.0;
            out.push_back(p.bottom_mm + p.long_axis * (f * p.long_radius_mm * std::cos(a)) +
                          side * (f * p.short_radius_mm * std::sin(a)) + p.up * h(f));
        }
    }
    return out;
}

void expectSamplesClearTheGround(SkiDishPose const& p, GameMap const& map) {
    std::vector<Vec3d> const samples = dishSamples(p);
    ASSERT_EQ(samples.size(), 17U);
    for (Vec3d const& q : samples) {
        double const ground =
            sampleGround(map, q.x * mm, q.y * mm).height_mm.numerical_value_in(mm);
        EXPECT_GE(q.z, ground + k_ski_dish_ground_clearance_mm - 1e-6)
            << "at (" << q.x << ", " << q.y << ")";
    }
}

TEST(SkiDishPoseTest, BelowTheCapEverySamplePointClearsTheGround) {
    for (double const slope : {0.02, 0.05, 0.1}) {
        GameMap const map = troughAlongY(slope);
        for (suit::SuitType const t : k_suits) {
            for (Vec3<double> const axis :
                 {Vec3<double>{}, Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0}}) {
                std::optional<SkiDishPose> const p = skiDishPose(skier(t, axis, -50), map);
                ASSERT_TRUE(p.has_value());
                ASSERT_LT(p->bottom_mm.z + 50.0,
                          p->height_mm + k_ski_dish_ground_clearance_mm - 1e-6)
                    << "slope " << slope << ": the lift should stay below the cap";
                expectSamplesClearTheGround(*p, map);
            }
        }
    }
}

TEST(SkiDishPoseTest, OnAPlanarSlopeEverySamplePointClearsTheGround) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    auto const ground_z = static_cast<std::int64_t>(
        std::lround(sampleGround(map, 0.0 * mm, 0.0 * mm).height_mm.numerical_value_in(mm)));
    for (Vec3<double> const axis : {Vec3<double>{}, Vec3<double>{0.0, 1.0, 0.0}}) {
        std::optional<SkiDishPose> const p =
            skiDishPose(skier(suit::SuitType::k_medium, axis, ground_z - 30), map);
        ASSERT_TRUE(p.has_value());
        ASSERT_GT(std::abs(p->up.x), 0.01);
        expectSamplesClearTheGround(*p, map);
    }
}

// A plane rising along x through height 0 at the origin, so the tolerance boundary is exact.
GameMap rampAlongX(double slope) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, slope, 0.0, [slope](double x_mm, double) { return slope * x_mm; }));
    buildRegionIndex(&map);
    return map;
}

TEST(SkiDishPoseTest, TheGroundToleranceIsInclusiveAboveAndBelow) {
    GameMap const map = rampAlongX(0.5);
    auto const tol = static_cast<std::int64_t>(k_ski_dish_ground_tolerance_mm);
    ASSERT_EQ(static_cast<double>(tol), k_ski_dish_ground_tolerance_mm);
    for (std::int64_t const feet : {tol, -tol}) {
        std::optional<SkiDishPose> const p =
            skiDishPose(skier(suit::SuitType::k_light, Vec3<double>{}, feet), map);
        ASSERT_TRUE(p.has_value());
        EXPECT_GT(std::abs(p->up.x), 0.01) << "feet " << feet << " should take the ground normal";
    }
    for (std::int64_t const feet : {tol + 1, -tol - 1}) {
        std::optional<SkiDishPose> const p =
            skiDishPose(skier(suit::SuitType::k_light, Vec3<double>{}, feet), map);
        ASSERT_TRUE(p.has_value());
        EXPECT_NEAR(p->up.z, 1.0, 1e-9) << "feet " << feet << " should take the level fallback";
        EXPECT_NEAR(p->bottom_mm.z, static_cast<double>(feet), k_tol) << "fallback is not lifted";
    }
}

TEST(SkiDishPoseTest, AFaceSupportedDishIsNotLifted) {
    GameMap const map = flatFloor();
    for (bool const wall : {false, true}) {
        // Feet sunk into the layer-0 floor: a ground-sampled dish would be lifted.
        PlayerState s = skier(suit::SuitType::k_medium, Vec3<double>{}, -100);
        s.body.structure_supported = !wall;
        s.body.wall_supported = wall;
        s.body.attach_normal = Vec3<double>{0.0, 0.0, 1.0};
        std::optional<SkiDishPose> const p = skiDishPose(s, map);
        ASSERT_TRUE(p.has_value());
        EXPECT_NEAR(p->bottom_mm.z, -100.0, k_tol) << (wall ? "wall" : "structure");
    }
}

TEST(SkiDishPoseTest, TheLevelFallbackIsNotLifted) {
    GameMap const map = flatFloor();
    // Far below the layer-0 ground (beyond the tolerance): the level fallback, left in place.
    std::int64_t const feet = -static_cast<std::int64_t>(k_ski_dish_ground_tolerance_mm) - 1000;
    std::optional<SkiDishPose> const p =
        skiDishPose(skier(suit::SuitType::k_light, Vec3<double>{}, feet), map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(p->up.z, 1.0, 1e-9);
    EXPECT_NEAR(p->bottom_mm.z, static_cast<double>(feet), k_tol);
}

// -- skiDishSliceProfile ------------------------------------------------------

SkiDishPose levelEllipse() {
    SkiDishPose p;
    p.up = Vec3d{0.0, 0.0, 1.0};
    p.long_axis = Vec3d{1.0, 0.0, 0.0};
    p.long_radius_mm = 3.0;
    p.short_radius_mm = 1.0;
    p.height_mm = 0.5;
    return p;
}

TEST(SkiDishSliceProfileTest, AlongTheLongAxisIsTheLongRadiusAndAcrossIsTheShort) {
    SkiDishPose const pose = levelEllipse();
    EXPECT_NEAR(skiDishSliceProfile(pose, Vec3d{1.0, 0.0, 0.0}).half_width_mm, pose.long_radius_mm,
                1e-9);
    EXPECT_NEAR(skiDishSliceProfile(pose, Vec3d{-1.0, 0.0, 0.0}).half_width_mm, pose.long_radius_mm,
                1e-9);
    EXPECT_NEAR(skiDishSliceProfile(pose, Vec3d{0.0, 1.0, 0.0}).half_width_mm, pose.short_radius_mm,
                1e-9);
}

TEST(SkiDishSliceProfileTest, AtFortyFiveDegreesIsTheEllipseRadiusBetweenThem) {
    SkiDishPose const pose = levelEllipse();
    double const s2 = std::sqrt(0.5);
    double const w = skiDishSliceProfile(pose, Vec3d{s2, s2, 0.0}).half_width_mm;
    double const a = pose.long_radius_mm;
    double const b = pose.short_radius_mm;
    EXPECT_NEAR(w, 1.0 / std::sqrt(0.5 / (a * a) + 0.5 / (b * b)), 1e-9);
    EXPECT_GT(w, b);
    EXPECT_LT(w, a);
}

TEST(SkiDishSliceProfileTest, ASliceParallelToUpGivesTheShortRadiusAndAUnitAxis) {
    SkiDishPose pose;
    pose.up = Vec3d{0.0, 1.0, 0.0};  // a dish on a wall facing +y
    pose.long_axis = Vec3d{0.0, 0.0, 1.0};
    pose.long_radius_mm = 3.0;
    pose.short_radius_mm = 1.0;
    pose.height_mm = 0.5;
    SkiDishProfile const prof = skiDishSliceProfile(pose, Vec3d{0.0, 1.0, 0.0});
    EXPECT_NEAR(prof.half_width_mm, pose.short_radius_mm, 1e-9);
    EXPECT_NEAR(std::hypot(prof.up_along, prof.up_z), 1.0, 1e-9);
    EXPECT_NEAR(prof.up_along, 1.0, 1e-9);
}

TEST(SkiDishSliceProfileTest, ALevelDishHasAVerticalAxisAndCarriesTheHeight) {
    SkiDishPose const pose = levelEllipse();
    SkiDishProfile const prof = skiDishSliceProfile(pose, Vec3d{0.6, 0.8, 0.0});
    EXPECT_NEAR(prof.up_along, 0.0, 1e-9);
    EXPECT_NEAR(prof.up_z, 1.0, 1e-9);
    EXPECT_NEAR(prof.height_mm, pose.height_mm, 1e-12);
}

TEST(SkiDishSliceProfileTest, ASlopedDishLeansItsAxisTowardTheSlice) {
    SkiDishPose pose = levelEllipse();
    double const s2 = std::sqrt(0.5);
    pose.up = Vec3d{s2, 0.0, s2};
    pose.long_axis = Vec3d{0.0, 1.0, 0.0};
    SkiDishProfile const prof = skiDishSliceProfile(pose, Vec3d{1.0, 0.0, 0.0});
    EXPECT_NEAR(prof.up_along, s2, 1e-9);
    EXPECT_NEAR(prof.up_z, s2, 1e-9);
    // Across the long axis: the short radius.
    EXPECT_NEAR(prof.half_width_mm, pose.short_radius_mm, 1e-9);
}

// skiDishHoldAlpha / resolveSkiDish / pruneSkiDishHold (render/ski_dish.hpp \detail): the
// visual hysteresis, stated against k_ski_dish_hold_ns and k_ski_dish_fade_ns.
constexpr float k_alpha_tol = 1e-5f;

TEST(SkiDishHoldAlphaTest, FullAlphaThroughTheHoldIncludingNegativeElapsed) {
    EXPECT_FLOAT_EQ(skiDishHoldAlpha(-k_ski_dish_hold_ns), 1.0f);
    EXPECT_FLOAT_EQ(skiDishHoldAlpha(-1), 1.0f);
    EXPECT_FLOAT_EQ(skiDishHoldAlpha(0), 1.0f);
    EXPECT_FLOAT_EQ(skiDishHoldAlpha(k_ski_dish_hold_ns / 2), 1.0f);
    EXPECT_FLOAT_EQ(skiDishHoldAlpha(k_ski_dish_hold_ns), 1.0f);
}

TEST(SkiDishHoldAlphaTest, FadesLinearlyAfterTheHold) {
    EXPECT_LT(skiDishHoldAlpha(k_ski_dish_hold_ns + k_ski_dish_fade_ns / 1000), 1.0f);
    EXPECT_NEAR(skiDishHoldAlpha(k_ski_dish_hold_ns + k_ski_dish_fade_ns / 4), 0.75f, k_alpha_tol);
    EXPECT_NEAR(skiDishHoldAlpha(k_ski_dish_hold_ns + k_ski_dish_fade_ns / 2), 0.5f, k_alpha_tol);
    float prev = 1.0f;
    for (std::int64_t k = 1; k < 10; ++k) {
        float const a = skiDishHoldAlpha(k_ski_dish_hold_ns + k * k_ski_dish_fade_ns / 10);
        EXPECT_LT(a, prev);
        EXPECT_GT(a, 0.0f);
        prev = a;
    }
}

TEST(SkiDishHoldAlphaTest, ZeroFromHoldPlusFadeOn) {
    std::int64_t const end = k_ski_dish_hold_ns + k_ski_dish_fade_ns;
    EXPECT_FLOAT_EQ(skiDishHoldAlpha(end), 0.0f);
    EXPECT_FLOAT_EQ(skiDishHoldAlpha(end + 1), 0.0f);
    EXPECT_FLOAT_EQ(skiDishHoldAlpha(10 * end), 0.0f);
}

PlayerState agent(std::uint64_t id, bool skiing, Vec3<double> ski_axis, std::int64_t x_mm = 0) {
    PlayerState s = skier(suit::SuitType::k_medium, ski_axis);
    s.agent_id = id;
    s.body.skiing = skiing;
    s.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    return s;
}

TickPoint at(std::int64_t ns) { return tickFromNanos(ns); }

constexpr std::int64_t k_t0 = 1'000'000'000;

TEST(ResolveSkiDishTest, NoDishWithoutSkiingOrMemory) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    EXPECT_FALSE(resolveSkiDish(hold, agent(1, false, {}), map, at(k_t0)).has_value());
    EXPECT_FALSE(hold.contains(1));
}

TEST(ResolveSkiDishTest, AppearsAtFullAlphaOnTheFirstSkiingFrame) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    PlayerState const s = agent(1, true, Vec3<double>{1.0, 0.0, 0.0});
    std::optional<SkiDishDraw> const d = resolveSkiDish(hold, s, map, at(k_t0));
    ASSERT_TRUE(d.has_value());
    EXPECT_FLOAT_EQ(d->alpha, k_ski_dish_alpha);
    ASSERT_TRUE(hold.contains(1));
    EXPECT_TRUE(hold.at(1).seen);
    EXPECT_EQ(hold.at(1).last_skiing, at(k_t0));
    std::optional<SkiDishPose> const p = skiDishPose(s, map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(d->pose.long_radius_mm, p->long_radius_mm, k_tol);
    EXPECT_NEAR(d->pose.bottom_mm.z, p->bottom_mm.z, k_tol);
}

TEST(ResolveSkiDishTest, HoldsAtFullAlphaThroughAGapShorterThanTheHold) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    constexpr std::int64_t k_gap = k_ski_dish_hold_ns / 2;
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    std::optional<SkiDishDraw> const gap =
        resolveSkiDish(hold, agent(1, false, {}), map, at(k_t0 + k_gap));
    ASSERT_TRUE(gap.has_value());
    EXPECT_FLOAT_EQ(gap->alpha, k_ski_dish_alpha);
    ASSERT_TRUE(hold.contains(1));
    EXPECT_EQ(hold.at(1).last_skiing, at(k_t0));
    EXPECT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0 + 2 * k_gap)).has_value());
}

TEST(ResolveSkiDishTest, FadesThenErasesAndStaysGoneAfterRelease) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    std::int64_t const mid = k_t0 + k_ski_dish_hold_ns + k_ski_dish_fade_ns / 2;
    std::optional<SkiDishDraw> const fading =
        resolveSkiDish(hold, agent(1, false, {}), map, at(mid));
    ASSERT_TRUE(fading.has_value());
    EXPECT_NEAR(fading->alpha, k_ski_dish_alpha * skiDishHoldAlpha(mid - k_t0), k_alpha_tol);
    EXPECT_LT(fading->alpha, k_ski_dish_alpha);
    EXPECT_GT(fading->alpha, 0.0f);
    std::int64_t const end = k_t0 + k_ski_dish_hold_ns + k_ski_dish_fade_ns;
    EXPECT_FALSE(resolveSkiDish(hold, agent(1, false, {}), map, at(end)).has_value());
    EXPECT_FALSE(hold.contains(1));
    EXPECT_FALSE(resolveSkiDish(hold, agent(1, false, {}), map, at(mid)).has_value());
}

TEST(ResolveSkiDishTest, HeldDishFollowsTheMovedBodyWithTheRecordedDirectionalAxis) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    Vec3<double> const axis{0.0, 1.0, 0.0};
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, axis), map, at(k_t0)).has_value());
    PlayerState const moved = agent(1, false, {}, 1000);
    std::optional<SkiDishDraw> const d =
        resolveSkiDish(hold, moved, map, at(k_t0 + k_ski_dish_hold_ns / 2));
    ASSERT_TRUE(d.has_value());
    PlayerState expected = moved;
    expected.body.skiing = true;
    expected.body.ski_axis = axis;
    std::optional<SkiDishPose> const p = skiDishPose(expected, map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(d->pose.bottom_mm.x, p->bottom_mm.x, k_tol);
    EXPECT_NEAR(d->pose.bottom_mm.y, p->bottom_mm.y, k_tol);
    EXPECT_NEAR(d->pose.bottom_mm.z, p->bottom_mm.z, k_tol);
    EXPECT_NEAR(d->pose.long_radius_mm, p->long_radius_mm, k_tol);
    EXPECT_NEAR(d->pose.short_radius_mm, p->short_radius_mm, k_tol);
    EXPECT_NEAR(dot(d->pose.long_axis, p->long_axis), 1.0, 1e-9);
    EXPECT_GT(d->pose.long_radius_mm, d->pose.short_radius_mm);
}

TEST(ResolveSkiDishTest, HeldFrameMarksTheEntrySeenSoPruneKeepsIt) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    pruneSkiDishHold(hold);
    ASSERT_TRUE(hold.contains(1));
    EXPECT_FALSE(hold.at(1).seen);
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, false, {}), map, at(k_t0 + 1)).has_value());
    EXPECT_TRUE(hold.at(1).seen);
}

TEST(ResolveSkiDishTest, ReArmedSkiRestartsTheHoldFromTheLatestSkiingFrameWithTheLatestAxis) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    Vec3<double> const first_axis{1.0, 0.0, 0.0};
    Vec3<double> const latest_axis{0.0, 1.0, 0.0};
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, first_axis), map, at(k_t0)).has_value());
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, false, {}), map, at(k_t0 + k_ski_dish_hold_ns / 2))
                    .has_value());
    std::int64_t const t1 = k_t0 + k_ski_dish_hold_ns;
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, latest_axis), map, at(t1)).has_value());
    std::int64_t const late = t1 + k_ski_dish_hold_ns;
    ASSERT_EQ(skiDishHoldAlpha(late - k_t0), 0.0f);
    std::optional<SkiDishDraw> const d = resolveSkiDish(hold, agent(1, false, {}), map, at(late));
    ASSERT_TRUE(d.has_value());
    EXPECT_FLOAT_EQ(d->alpha, k_ski_dish_alpha * skiDishHoldAlpha(late - t1));
    PlayerState expected = agent(1, true, latest_axis);
    std::optional<SkiDishPose> const p = skiDishPose(expected, map);
    ASSERT_TRUE(p.has_value());
    EXPECT_GT(std::abs(dot(d->pose.long_axis, p->long_axis)),
              std::abs(dot(d->pose.long_axis, Vec3d{1.0, 0.0, 0.0})));
    std::int64_t const end = t1 + k_ski_dish_hold_ns + k_ski_dish_fade_ns;
    EXPECT_FALSE(resolveSkiDish(hold, agent(1, false, {}), map, at(end)).has_value());
}

TEST(ResolveSkiDishTest, BackwardsClockDropsTheEntry) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    EXPECT_FALSE(resolveSkiDish(hold, agent(1, false, {}), map, at(k_t0 - 1)).has_value());
    EXPECT_FALSE(hold.contains(1));
    EXPECT_FALSE(resolveSkiDish(hold, agent(1, false, {}), map, at(k_t0 + 1)).has_value());
}

TEST(ResolveSkiDishTest, AgentsAreHeldIndependently) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    EXPECT_FALSE(resolveSkiDish(hold, agent(2, false, {}), map, at(k_t0 + 1)).has_value());
    EXPECT_TRUE(resolveSkiDish(hold, agent(1, false, {}), map, at(k_t0 + 1)).has_value());
}

TEST(PruneSkiDishHoldTest, KeepsResolvedEntriesAndDropsUnresolvedOnesUntilEmpty) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    ASSERT_TRUE(resolveSkiDish(hold, agent(2, true, {}), map, at(k_t0)).has_value());
    pruneSkiDishHold(hold);
    EXPECT_TRUE(hold.contains(1));
    EXPECT_TRUE(hold.contains(2));
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, false, {}), map, at(k_t0 + 1)).has_value());
    pruneSkiDishHold(hold);
    EXPECT_TRUE(hold.contains(1));
    EXPECT_FALSE(hold.contains(2));
    EXPECT_FALSE(resolveSkiDish(hold, agent(2, false, {}), map, at(k_t0 + 2)).has_value());
    pruneSkiDishHold(hold);
    EXPECT_TRUE(hold.empty());
}

TEST(PruneSkiDishHoldTest, PruneOnAnEmptyHoldIsANoOp) {
    SkiDishHold hold;
    pruneSkiDishHold(hold);
    EXPECT_TRUE(hold.empty());
}

// -- Shape blend (approachSkiDishShape, three-argument skiDishPose, resolveSkiDish) ----------

constexpr Vec3d k_up{0.0, 0.0, 1.0};
constexpr double k_pi = std::numbers::pi;
constexpr std::int64_t k_small_ns = 10'000'000;

SkiDishShape shapeAt(double angle_rad, double long_r, double short_r) {
    return SkiDishShape{Vec3d{std::cos(angle_rad), std::sin(angle_rad), 0.0}, long_r, short_r};
}

// The unsigned angle between two axes, folding the sign flip (an axis, not a direction).
double axisAngle(Vec3d const& a, Vec3d const& b) {
    return std::acos(std::min(1.0, std::abs(dot(a, b)) / (len(a) * len(b))));
}

TEST(ApproachSkiDishShapeTest, NonPositiveElapsedKeepsTheShownShape) {
    SkiDishShape const shown = shapeAt(0.3, 900.0, 300.0);
    SkiDishShape const target = shapeAt(1.2, 600.0, 600.0);
    for (std::int64_t const e : {std::int64_t{0}, std::int64_t{-5'000'000}}) {
        SkiDishShape const r = approachSkiDishShape(shown, target, k_up, e);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, shown.long_radius_mm);
        EXPECT_DOUBLE_EQ(r.short_radius_mm, shown.short_radius_mm);
        EXPECT_NEAR(axisAngle(r.long_axis, shown.long_axis), 0.0, 1e-9);
    }
}

TEST(ApproachSkiDishShapeTest, AGapAtOrBeyondTheSnapReachesTheTarget) {
    SkiDishShape const shown = shapeAt(0.3, 900.0, 300.0);
    SkiDishShape const target = shapeAt(1.2, 600.0, 600.0);
    for (std::int64_t const e : {k_ski_dish_shape_snap_ns, 3 * k_ski_dish_shape_snap_ns}) {
        SkiDishShape const r = approachSkiDishShape(shown, target, k_up, e);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, target.long_radius_mm);
        EXPECT_DOUBLE_EQ(r.short_radius_mm, target.short_radius_mm);
        EXPECT_NEAR(axisAngle(r.long_axis, target.long_axis), 0.0, 1e-9);
    }
}

TEST(ApproachSkiDishShapeTest, GrowingAndShrinkingRadiiMoveStrictlyBetweenShownAndTarget) {
    SkiDishShape const shown = shapeAt(0.0, 300.0, 900.0);
    SkiDishShape const target = shapeAt(0.0, 900.0, 300.0);
    SkiDishShape const r = approachSkiDishShape(shown, target, k_up, k_small_ns);
    EXPECT_GT(r.long_radius_mm, 300.0);
    EXPECT_LT(r.long_radius_mm, 900.0);
    EXPECT_GT(r.short_radius_mm, 300.0);
    EXPECT_LT(r.short_radius_mm, 900.0);
}

TEST(ApproachSkiDishShapeTest, TheAxisTurnsTowardTheTargetStayingUnitAndInPlane) {
    for (double const deg : {0.0, 45.0, 90.0, 135.0}) {
        SkiDishShape const shown = shapeAt(0.0, 600.0, 600.0);
        SkiDishShape const target = shapeAt(deg * k_pi / 180.0, 600.0, 600.0);
        double prev = axisAngle(shown.long_axis, target.long_axis);
        for (std::int64_t e = k_small_ns; e < k_ski_dish_shape_snap_ns; e *= 2) {
            SkiDishShape const r = approachSkiDishShape(shown, target, k_up, e);
            EXPECT_NEAR(len(r.long_axis), 1.0, 1e-9) << deg;
            EXPECT_NEAR(dot(r.long_axis, k_up), 0.0, 1e-9) << deg;
            double const a = axisAngle(r.long_axis, target.long_axis);
            EXPECT_LE(a, prev + 1e-9) << deg << " deg, " << e << " ns";
            prev = a;
        }
    }
}

// 135 degrees apart is 45 degrees the short way through the sign flip: the axis stays inside
// that wedge and never sweeps through the 90-degree direction.
TEST(ApproachSkiDishShapeTest, AxesMoreThanNinetyDegreesApartTurnTheShortWay) {
    SkiDishShape const shown = shapeAt(0.0, 600.0, 600.0);
    SkiDishShape const target = shapeAt(135.0 * k_pi / 180.0, 600.0, 600.0);
    for (std::int64_t e = k_small_ns; e < k_ski_dish_shape_snap_ns; e *= 2) {
        SkiDishShape const r = approachSkiDishShape(shown, target, k_up, e);
        EXPECT_LE(axisAngle(r.long_axis, shown.long_axis), k_pi / 4.0 + 1e-9) << e;
        EXPECT_LE(axisAngle(r.long_axis, target.long_axis), k_pi / 4.0 + 1e-9) << e;
    }
}

TEST(ApproachSkiDishShapeTest, AnOutOfPlaneShownAxisIsProjected) {
    SkiDishShape const shown{Vec3d{1.0, 0.0, 2.0}, 600.0, 600.0};
    SkiDishShape const r = approachSkiDishShape(shown, shapeAt(0.5, 600.0, 600.0), k_up, 0);
    EXPECT_NEAR(len(r.long_axis), 1.0, 1e-9);
    EXPECT_NEAR(axisAngle(r.long_axis, Vec3d{1.0, 0.0, 0.0}), 0.0, 1e-9);
}

TEST(ApproachSkiDishShapeTest, AShownAxisParallelToUpTakesTheTarget) {
    SkiDishShape const shown{k_up, 300.0, 300.0};
    SkiDishShape const target = shapeAt(0.7, 900.0, 600.0);
    SkiDishShape const r = approachSkiDishShape(shown, target, k_up, k_small_ns);
    EXPECT_NEAR(axisAngle(r.long_axis, target.long_axis), 0.0, 1e-9);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, target.long_radius_mm);
    EXPECT_DOUBLE_EQ(r.short_radius_mm, target.short_radius_mm);
}

TEST(ApproachSkiDishShapeTest, ATargetAxisParallelToUpKeepsTheShownAxisAndBlendsTheRadii) {
    SkiDishShape const shown = shapeAt(0.7, 300.0, 300.0);
    SkiDishShape const target{k_up, 900.0, 600.0};
    SkiDishShape const r = approachSkiDishShape(shown, target, k_up, k_small_ns);
    EXPECT_NEAR(axisAngle(r.long_axis, shown.long_axis), 0.0, 1e-9);
    EXPECT_GT(r.long_radius_mm, 300.0);
    EXPECT_LT(r.long_radius_mm, 900.0);
}

TEST(ApproachSkiDishShapeTest, TwoStepsEqualOneStepOfTheirSum) {
    SkiDishShape const shown = shapeAt(0.1, 900.0, 300.0);
    SkiDishShape const target = shapeAt(2.0, 600.0, 600.0);
    std::int64_t const a = 7'000'000;
    std::int64_t const b = 23'000'000;
    SkiDishShape const two =
        approachSkiDishShape(approachSkiDishShape(shown, target, k_up, a), target, k_up, b);
    SkiDishShape const one = approachSkiDishShape(shown, target, k_up, a + b);
    EXPECT_NEAR(two.long_radius_mm, one.long_radius_mm, 1e-9 * one.long_radius_mm);
    EXPECT_NEAR(two.short_radius_mm, one.short_radius_mm, 1e-9 * one.short_radius_mm);
    EXPECT_NEAR(dot(two.long_axis, one.long_axis), 1.0, 1e-9);
}

SkiDishShape shapeOf(SkiDishPose const& p) {
    return SkiDishShape{p.long_axis, p.long_radius_mm, p.short_radius_mm};
}

void expectNearVec(Vec3d const& a, Vec3d const& b) {
    EXPECT_NEAR(a.x, b.x, 1e-9);
    EXPECT_NEAR(a.y, b.y, 1e-9);
    EXPECT_NEAR(a.z, b.z, 1e-9);
}

void expectSamePose(SkiDishPose const& a, SkiDishPose const& b) {
    expectNearVec(a.bottom_mm, b.bottom_mm);
    expectNearVec(a.up, b.up);
    expectNearVec(a.long_axis, b.long_axis);
    EXPECT_DOUBLE_EQ(a.long_radius_mm, b.long_radius_mm);
    EXPECT_DOUBLE_EQ(a.short_radius_mm, b.short_radius_mm);
    EXPECT_DOUBLE_EQ(a.height_mm, b.height_mm);
}

std::int64_t slopeGroundZ(GameMap const& map) {
    return static_cast<std::int64_t>(
        std::lround(sampleGround(map, 0.0 * mm, 0.0 * mm).height_mm.numerical_value_in(mm)));
}

TEST(SkiDishPoseShapeTest, EqualsTheTwoArgumentFormWithTheShapeItComputes) {
    GameMap const flat = flatFloor();
    GameMap const slope = tiltedSlabWithSolidGapWall();
    std::pair<GameMap const*, std::int64_t> const cases[] = {{&flat, -50},
                                                             {&slope, slopeGroundZ(slope) - 30}};
    for (Vec3<double> const axis : {Vec3<double>{}, Vec3<double>{0.0, 1.0, 0.0}}) {
        for (auto const& [map, z] : cases) {
            PlayerState const s = skier(suit::SuitType::k_medium, axis, z);
            std::optional<SkiDishPose> const p2 = skiDishPose(s, *map);
            ASSERT_TRUE(p2.has_value());
            std::optional<SkiDishPose> const p3 = skiDishPose(s, *map, shapeOf(*p2));
            ASSERT_TRUE(p3.has_value());
            expectSamePose(*p3, *p2);
        }
    }
}

TEST(SkiDishPoseShapeTest, NotSkiingHasNoDish) {
    GameMap const map = flatFloor();
    PlayerState s = skier(suit::SuitType::k_medium, Vec3<double>{});
    s.body.skiing = false;
    EXPECT_FALSE(skiDishPose(s, map, shapeAt(0.0, 600.0, 600.0)).has_value());
}

TEST(SkiDishPoseShapeTest, TakesTheShapeRadiiAndProjectsAnOutOfPlaneAxis) {
    GameMap const map = flatFloor();
    PlayerState const s = skier(suit::SuitType::k_medium, Vec3<double>{}, 1000);
    std::optional<SkiDishPose> const p =
        skiDishPose(s, map, SkiDishShape{Vec3d{0.0, 3.0, 4.0}, 777.0, 333.0});
    ASSERT_TRUE(p.has_value());
    expectUnitAndPerpendicular(*p);
    EXPECT_NEAR(axisAngle(p->long_axis, Vec3d{0.0, 1.0, 0.0}), 0.0, 1e-9);
    EXPECT_DOUBLE_EQ(p->long_radius_mm, 777.0);
    EXPECT_DOUBLE_EQ(p->short_radius_mm, 333.0);
}

TEST(SkiDishPoseShapeTest, AShapeAxisParallelToUpFallsBackToTheSkiAxisRule) {
    GameMap const map = flatFloor();
    PlayerState const s = skier(suit::SuitType::k_medium, Vec3<double>{0.0, 1.0, 0.0}, 1000);
    std::optional<SkiDishPose> const p2 = skiDishPose(s, map);
    std::optional<SkiDishPose> const p3 = skiDishPose(s, map, SkiDishShape{k_up, 500.0, 400.0});
    ASSERT_TRUE(p2.has_value());
    ASSERT_TRUE(p3.has_value());
    EXPECT_NEAR(axisAngle(p3->long_axis, p2->long_axis), 0.0, 1e-9);
}

TEST(SkiDishPoseShapeTest, TheLiftGuaranteeHoldsForAGivenShapeOnFlatAndSlopedGround) {
    GameMap const flat = flatFloor();
    GameMap const slope = tiltedSlabWithSolidGapWall();
    std::pair<GameMap const*, std::int64_t> const cases[] = {{&flat, -50},
                                                             {&slope, slopeGroundZ(slope) - 30}};
    double const r = suitRadiusMm(suit::SuitType::k_medium);
    for (auto const& [map, z] : cases) {
        for (double const deg : {0.0, 30.0, 90.0}) {
            SkiDishShape const shape = shapeAt(deg * k_pi / 180.0, 2.5 * r, 1.5 * r);
            std::optional<SkiDishPose> const p =
                skiDishPose(skier(suit::SuitType::k_medium, Vec3<double>{}, z), *map, shape);
            ASSERT_TRUE(p.has_value());
            expectSamplesClearTheGround(*p, *map);
        }
    }
}

double directionalLongRadius(GameMap const& map) {
    std::optional<SkiDishPose> const p =
        skiDishPose(agent(1, true, Vec3<double>{1.0, 0.0, 0.0}), map);
    return p ? p->long_radius_mm : 0.0;
}

TEST(ResolveSkiDishTest, AFreshEntryDrawsTheTargetShape) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    PlayerState const s = agent(1, true, Vec3<double>{0.0, 1.0, 0.0});
    std::optional<SkiDishDraw> const d = resolveSkiDish(hold, s, map, at(k_t0));
    std::optional<SkiDishPose> const p = skiDishPose(s, map);
    ASSERT_TRUE(d.has_value());
    ASSERT_TRUE(p.has_value());
    expectSamePose(d->pose, *p);
}

TEST(ResolveSkiDishTest, OmniToDirectionalSkiingGrowsTheDishStrictlyThenReachesTheTarget) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    double const target = directionalLongRadius(map);
    Vec3<double> const dir{1.0, 0.0, 0.0};
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    double prev = skiDishPose(agent(1, true, {}), map)->long_radius_mm;
    ASSERT_LT(prev, target);
    for (int i = 1; i <= 6; ++i) {
        std::optional<SkiDishDraw> const d =
            resolveSkiDish(hold, agent(1, true, dir), map, at(k_t0 + i * k_small_ns));
        ASSERT_TRUE(d.has_value());
        EXPECT_GT(d->pose.long_radius_mm, prev) << "frame " << i;
        EXPECT_LT(d->pose.long_radius_mm, target) << "frame " << i;
        prev = d->pose.long_radius_mm;
    }
    std::optional<SkiDishDraw> const late = resolveSkiDish(
        hold, agent(1, true, dir), map, at(k_t0 + 6 * k_small_ns + k_ski_dish_shape_snap_ns));
    ASSERT_TRUE(late.has_value());
    EXPECT_DOUBLE_EQ(late->pose.long_radius_mm, target);
}

TEST(ResolveSkiDishTest, ABackwardsClockSnapsTheShapeToTheTarget) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveSkiDish(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    std::optional<SkiDishDraw> const d =
        resolveSkiDish(hold, agent(1, true, Vec3<double>{1.0, 0.0, 0.0}), map, at(k_t0 - 1));
    ASSERT_TRUE(d.has_value());
    EXPECT_DOUBLE_EQ(d->pose.long_radius_mm, directionalLongRadius(map));
}

}  // namespace
}  // namespace unbound::render
