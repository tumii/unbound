/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/ski_dish.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/render/ski_dish_tuning.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/floor_under.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// skiDishPose / skiDishSliceProfile (render/ski_dish.hpp \detail): every class of the pose's
// \detail, stated as relations to the suit radius and the owning tuning constants.
namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_tol = 1e-9;

double suitRadiusMm(suit::SuitType t) {
    return static_cast<double>(suit::describe(t).radius.numerical_value_in(mm));
}

/// \brief A skier's state with its presentation (the ski axis).
struct Skier : PlayerState {
    AgentPresentation presentation;
};

Skier skier(suit::SuitType suit_type, Vec3<double> ski_axis, std::int64_t z_mm = 0) {
    Skier s;
    s.spawn.suit_type = suit_type;
    s.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, z_mm * mm};
    s.live.body.skiing = true;
    s.presentation.ski_axis = ski_axis;
    return s;
}

/// \brief `skiDishPose` of `s` with its presentation.
std::optional<SkiDishPose> dishOf(Skier const& s, GameMap const& map) {
    return skiDishPose(s, map, s.presentation);
}

/// \brief `skiDishPose` of `s` with its presentation and `shape`.
std::optional<SkiDishPose> dishOf(Skier const& s, GameMap const& map, SkiDishShape const& shape) {
    return skiDishPose(s, map, shape, s.presentation);
}

/// \brief `skiDishPose` of a state with no presentation (a zero ski axis).
std::optional<SkiDishPose> dishOf(PlayerState const& s, GameMap const& map) {
    return skiDishPose(s, map);
}

/// \brief `skiDishPose` of a state with no presentation and `shape`.
std::optional<SkiDishPose> dishOf(PlayerState const& s, GameMap const& map,
                                  SkiDishShape const& shape) {
    return skiDishPose(s, map, shape);
}

/// \brief `resolveSkiDish` of a state with no presentation.
std::optional<SkiDishDraw> resolveOf(SkiDishHold& hold, PlayerState const& s, GameMap const& map,
                                     TickPoint now) {
    return resolveSkiDish(hold, s, map, now);
}

/// \brief `resolveSkiDish` of `s` with its presentation.
std::optional<SkiDishDraw> resolveOf(SkiDishHold& hold, Skier const& s, GameMap const& map,
                                     TickPoint now) {
    return resolveSkiDish(hold, s, map, now, s.presentation);
}

double len(Vec3d const& v) { return std::sqrt(dot(v, v)); }

void expectUnitAndPerpendicular(SkiDishPose const& p) {
    EXPECT_NEAR(len(p.up), 1.0, 1e-9);
    EXPECT_NEAR(len(p.long_axis), 1.0, 1e-9);
    EXPECT_NEAR(dot(p.up, p.long_axis), 0.0, 1e-9);
}

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

// --- leanedSkiDish on a settled tilted lock line ---

constexpr double k_full_tilt = std::numbers::pi / 4.0;  // a sample, the steepest line drawn

using V = Vec3<double>;
V vecOf(Vec3d const& d) { return V{d.x, d.y, d.z}; }

/// \brief The drawn lens of a locked suit and the sole it hangs from.
struct TiltedDish {
    SkiDishPose pose;
    V sole_mm;
};

/// \brief A suit locked on `normal` with its feet at `feet_mm`, line tilted by `tilt`, placed as
///   the renderer places it: skiDishPose under the sole frame.
TiltedDish tiltedLockDish(suit::SuitType suit_type, V const& feet_mm, V const& normal,
                          double tilt) {
    V const world_up{0.0, 0.0, 1.0};
    V const level = normalized(cross(world_up, normal));
    V const m = normalized(world_up - normal * dot(world_up, normal));
    V const line = level * std::cos(tilt) + m * std::sin(tilt);
    Skier s = skier(suit_type, line);
    s.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(feet_mm.x)),
                                                  exactLengthFromMm(std::llround(feet_mm.y)),
                                                  exactLengthFromMm(std::llround(feet_mm.z))};
    s.live.body.ski_locked = true;
    s.live.body.ski_normal = normal;
    s.live.body.ski_heading = line;
    WeaponAim const aim{.frame = level, .target = level * (10'000.0 * mm)};
    BoneFrame const sole = bodySoleFrame(s, aim.frame, bodyMotionTarget(s, aim));
    V const sole_mm{sole.origin.x.numerical_value_in(mm), sole.origin.y.numerical_value_in(mm),
                    sole.origin.z.numerical_value_in(mm)};
    GameMap const map = flatFloor();
    SkiDiscLean const lean{.sole_mm = Vec3d{sole_mm.x, sole_mm.y, sole_mm.z},
                           .up = Vec3d{sole.up.x, sole.up.y, sole.up.z}};
    return {leanedSkiDish(*dishOf(s, map), lean), sole_mm};
}

std::vector<V> rimOf(SkiDishPose const& p) {
    V const up = vecOf(p.up);
    V const along = vecOf(p.long_axis);
    V const centre = vecOf(p.bottom_mm) + up * (p.height_mm / 2.0);
    V const across = cross(up, along);
    std::vector<V> rim;
    for (int k = 0; k < 32; ++k) {
        double const a = k * std::numbers::pi / 16.0;
        rim.push_back(centre + along * (p.long_radius_mm * std::cos(a)) +
                      across * (p.short_radius_mm * std::sin(a)));
    }
    return rim;
}

V const k_wall_out{-1.0, 0.0, 0.0};
constexpr double k_lens_wall_x_mm = 5000.0;

TEST(LeanedSkiDishTiltTest, OnAPlumbWallTheBoardRunsParallelAndStaysOnTheRidersSide) {
    double const layer = Length{k_ski_layer}.numerical_value_in(mm);
    for (suit::SuitType const t : k_suits) {
        V const feet{k_lens_wall_x_mm - suitRadiusMm(t) - layer, 0.0, 4000.0};
        for (double const tilt : {-k_full_tilt, 0.0, k_full_tilt}) {
            SkiDishPose const p = tiltedLockDish(t, feet, k_wall_out, tilt).pose;
            expectUnitAndPerpendicular(p);
            V const along = vecOf(p.long_axis);
            EXPECT_NEAR(dot(along, k_wall_out), 0.0, 1e-9);
            // Both tips at one distance from the plane: rim points 0 and 16 are the tips.
            std::vector<V> const rim = rimOf(p);
            EXPECT_NEAR(rim[0].x, rim[16].x, 1e-6);
            for (V const& point : rim) {
                EXPECT_LT(point.x, k_lens_wall_x_mm) << suit::name(t) << " tilt " << tilt;
            }
        }
    }
}

TEST(LeanedSkiDishTiltTest, TheLensTopSitsOnTheSole) {
    for (suit::SuitType const t : k_suits) {
        for (double const tilt : {-k_full_tilt, k_full_tilt}) {
            TiltedDish const d = tiltedLockDish(t, V{1000.0, 0.0, 4000.0}, k_wall_out, tilt);
            V const top = vecOf(d.pose.bottom_mm) + vecOf(d.pose.up) * d.pose.height_mm;
            EXPECT_NEAR(top.x, d.sole_mm.x, k_tol);
            EXPECT_NEAR(top.y, d.sole_mm.y, k_tol);
            EXPECT_NEAR(top.z, d.sole_mm.z, k_tol);
        }
    }
}

TEST(SkiDishPoseTest, NotSkiingHasNoDish) {
    GameMap const map = flatFloor();
    Skier s = skier(suit::SuitType::k_medium, Vec3<double>{1.0, 0.0, 0.0});
    s.live.body.skiing = false;
    EXPECT_FALSE(dishOf(s, map).has_value());
}

TEST(SkiDishPoseTest, OmniSkiIsARoundDishOfTheOmniScaleTimesTheSuitRadius) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        std::optional<SkiDishPose> const p = dishOf(skier(t, Vec3<double>{}), map);
        ASSERT_TRUE(p.has_value());
        double const r = suitRadiusMm(t);
        EXPECT_NEAR(p->long_radius_mm, k_ski_dish_omni_radius_scale * r, k_tol);
        EXPECT_NEAR(p->short_radius_mm, p->long_radius_mm, k_tol);
        EXPECT_NEAR(p->height_mm, toMillimetersF64(k_ski_layer) - k_ski_disc_surface_gap_mm, k_tol);
        expectUnitAndPerpendicular(*p);
    }
}

TEST(SkiDishPoseTest, DirectionalSkiIsAnEllipseAlongTheProjectedAxis) {
    GameMap const map = flatFloor();
    double const s2 = std::sqrt(0.5);
    for (suit::SuitType const t : k_suits) {
        // A ski axis with an up component: the long axis is its projection into the dish plane.
        std::optional<SkiDishPose> const p = dishOf(skier(t, Vec3<double>{s2, 0.0, s2}), map);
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

// The lens hangs below the feet: its top is the feet, its bottom one thickness lower along up.
TEST(SkiDishPoseTest, TheTopIsTheFeet) {
    GameMap const map = flatFloor();
    std::optional<SkiDishPose> const p =
        dishOf(skier(suit::SuitType::k_light, Vec3<double>{0.0, 1.0, 0.0}, 120), map);
    ASSERT_TRUE(p.has_value());
    Vec3d const top = p->bottom_mm + p->up * p->height_mm;
    EXPECT_NEAR(top.x, 0.0, k_tol);
    EXPECT_NEAR(top.y, 0.0, k_tol);
    EXPECT_NEAR(top.z, 120.0, k_tol);
    EXPECT_LT(p->bottom_mm.z, top.z);
}

TEST(SkiDishPoseTest, ASkiAxisParallelToUpIsTreatedAsOmni) {
    GameMap const map = flatFloor();
    std::optional<SkiDishPose> const p =
        dishOf(skier(suit::SuitType::k_heavy, Vec3<double>{0.0, 0.0, 1.0}), map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(p->long_radius_mm,
                k_ski_dish_omni_radius_scale * suitRadiusMm(suit::SuitType::k_heavy), k_tol);
    EXPECT_NEAR(p->short_radius_mm, p->long_radius_mm, k_tol);
    expectUnitAndPerpendicular(*p);
}

TEST(SkiDishPoseTest, UpIsTheSkiNormalWhenItIsSet) {
    GameMap const map = flatFloor();
    Skier s = skier(suit::SuitType::k_medium, Vec3<double>{0.0, 0.0, 1.0}, 1500);
    s.live.body.ski_normal = Vec3<double>{2.0, 0.0, 0.0};  // not unit: up is its normalization
    std::optional<SkiDishPose> const p = dishOf(s, map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(p->up.x, 1.0, 1e-9);
    EXPECT_NEAR(p->up.y, 0.0, 1e-9);
    EXPECT_NEAR(p->up.z, 0.0, 1e-9);
    // The ski axis (world up) now lies in the dish plane: directional, long along +z.
    EXPECT_NEAR(p->long_axis.z, 1.0, 1e-9);
    EXPECT_GT(p->long_radius_mm, p->short_radius_mm);
}

// tiltedSlabWithSolidGapWall's layer 0 is a plane sloped along x with its analytic normal baked.
// At (0, k_cave_y_mm), outside the strip the regions cut, layer 0 is the floor of the cave under
// the slab that begins 2000 mm above it.
constexpr std::int64_t k_cave_y_mm = 4000;

/// \brief `skier` with its feet moved to (0, k_cave_y_mm).
Skier caveSkier(suit::SuitType suit_type, std::int64_t z_mm) {
    Skier s = skier(suit_type, Vec3<double>{}, z_mm);
    s.live.body.position = Vec3Point<ExactLength>{0 * mm, k_cave_y_mm * mm, z_mm * mm};
    return s;
}

TEST(SkiDishPoseTest, UpIsTheGroundNormalWhenTheFeetAreWithinToleranceOfASlope) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    GroundSample const g = sampleGround(map, 0.0 * mm, static_cast<double>(k_cave_y_mm) * mm);
    Vec3d const n = normalized(Vec3d{g.normal_x, g.normal_y, g.normal_z});
    ASSERT_GT(std::abs(n.x), 0.01) << "fixture should be sloped";
    auto const ground_z =
        static_cast<std::int64_t>(std::lround(g.height_mm.numerical_value_in(mm)));
    auto const tol = static_cast<std::int64_t>(k_ski_dish_ground_tolerance_mm);
    for (std::int64_t const above : {std::int64_t{0}, tol / 2, tol}) {
        std::optional<SkiDishPose> const p =
            dishOf(caveSkier(suit::SuitType::k_light, ground_z + above), map);
        ASSERT_TRUE(p.has_value());
        EXPECT_NEAR(p->up.x, n.x, 1e-6) << "above " << above;
        EXPECT_NEAR(p->up.y, n.y, 1e-6) << "above " << above;
        EXPECT_NEAR(p->up.z, n.z, 1e-6) << "above " << above;
        expectUnitAndPerpendicular(*p);
    }
}

TEST(SkiDishPoseTest, UpIsWorldUpWhenTheFeetAreBeyondToleranceAboveTheGround) {
    GameMap const map = tiltedSlabWithSolidGapWall();
    GroundSample const g = sampleGround(map, 0.0 * mm, static_cast<double>(k_cave_y_mm) * mm);
    auto const ground_z =
        static_cast<std::int64_t>(std::lround(g.height_mm.numerical_value_in(mm)));
    auto const tol = static_cast<std::int64_t>(k_ski_dish_ground_tolerance_mm);
    std::int64_t const feet_z = ground_z + tol + 1000;
    std::vector<SolidInterval> const runs =
        solidIntervals(map, 0.0 * mm, static_cast<double>(k_cave_y_mm) * mm);
    ASSERT_GE(runs.size(), 2U) << "fixture should have a slab over the cave";
    ASSERT_TRUE(runs[1].lower.has_value());
    ASSERT_LT(static_cast<double>(feet_z), runs[1].lower->height_mm.numerical_value_in(mm))
        << "the feet should stay in the cave, below the slab underside";
    std::optional<SkiDishPose> const p = dishOf(caveSkier(suit::SuitType::k_light, feet_z), map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(p->up.x, 0.0, 1e-9);
    EXPECT_NEAR(p->up.y, 0.0, 1e-9);
    EXPECT_NEAR(p->up.z, 1.0, 1e-9);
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
            dishOf(skier(suit::SuitType::k_light, Vec3<double>{}, feet), map);
        ASSERT_TRUE(p.has_value());
        EXPECT_GT(std::abs(p->up.x), 0.01) << "feet " << feet << " should take the ground normal";
    }
    for (std::int64_t const feet : {tol + 1, -tol - 1}) {
        std::optional<SkiDishPose> const p =
            dishOf(skier(suit::SuitType::k_light, Vec3<double>{}, feet), map);
        ASSERT_TRUE(p.has_value());
        EXPECT_NEAR(p->up.z, 1.0, 1e-9) << "feet " << feet << " should take the level fallback";
    }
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

Skier agent(std::uint64_t id, bool skiing, Vec3<double> ski_axis, std::int64_t x_mm = 0) {
    Skier s = skier(suit::SuitType::k_medium, ski_axis);
    s.spawn.agent_id = id;
    s.live.body.skiing = skiing;
    // Feet a full ski layer above the floor, where the lens needs no lift.
    s.live.body.position = Vec3Point<ExactLength>{
        x_mm * mm, 0 * mm,
        static_cast<std::int64_t>(std::lround(toMillimetersF64(k_ski_layer))) * mm};
    return s;
}

TickPoint at(std::int64_t ns) { return tickFromNanos(ns); }

constexpr std::int64_t k_t0 = 1'000'000'000;

TEST(ResolveSkiDishTest, NoDishWithoutSkiingOrMemory) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    EXPECT_FALSE(resolveOf(hold, agent(1, false, {}), map, at(k_t0)).has_value());
    EXPECT_FALSE(hold.contains(1));
}

TEST(ResolveSkiDishTest, AppearsAtFullAlphaOnTheFirstSkiingFrame) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    Skier const s = agent(1, true, Vec3<double>{1.0, 0.0, 0.0});
    std::optional<SkiDishDraw> const d = resolveOf(hold, s, map, at(k_t0));
    ASSERT_TRUE(d.has_value());
    EXPECT_FLOAT_EQ(d->alpha, k_ski_dish_alpha);
    ASSERT_TRUE(hold.contains(1));
    EXPECT_TRUE(hold.at(1).seen);
    EXPECT_EQ(hold.at(1).last_skiing, at(k_t0));
    std::optional<SkiDishPose> const p = dishOf(s, map);
    ASSERT_TRUE(p.has_value());
    EXPECT_NEAR(d->pose.long_radius_mm, p->long_radius_mm, k_tol);
    EXPECT_NEAR(d->pose.bottom_mm.z, p->bottom_mm.z, k_tol);
}

TEST(ResolveSkiDishTest, HoldsAtFullAlphaThroughAGapShorterThanTheHold) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    constexpr std::int64_t k_gap = k_ski_dish_hold_ns / 2;
    ASSERT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    std::optional<SkiDishDraw> const gap =
        resolveOf(hold, agent(1, false, {}), map, at(k_t0 + k_gap));
    ASSERT_TRUE(gap.has_value());
    EXPECT_FLOAT_EQ(gap->alpha, k_ski_dish_alpha);
    ASSERT_TRUE(hold.contains(1));
    EXPECT_EQ(hold.at(1).last_skiing, at(k_t0));
    EXPECT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0 + 2 * k_gap)).has_value());
}

TEST(ResolveSkiDishTest, FadesThenErasesAndStaysGoneAfterRelease) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    std::int64_t const mid = k_t0 + k_ski_dish_hold_ns + k_ski_dish_fade_ns / 2;
    std::optional<SkiDishDraw> const fading = resolveOf(hold, agent(1, false, {}), map, at(mid));
    ASSERT_TRUE(fading.has_value());
    EXPECT_NEAR(fading->alpha, k_ski_dish_alpha * skiDishHoldAlpha(mid - k_t0), k_alpha_tol);
    EXPECT_LT(fading->alpha, k_ski_dish_alpha);
    EXPECT_GT(fading->alpha, 0.0f);
    std::int64_t const end = k_t0 + k_ski_dish_hold_ns + k_ski_dish_fade_ns;
    EXPECT_FALSE(resolveOf(hold, agent(1, false, {}), map, at(end)).has_value());
    EXPECT_FALSE(hold.contains(1));
    EXPECT_FALSE(resolveOf(hold, agent(1, false, {}), map, at(mid)).has_value());
}

TEST(ResolveSkiDishTest, HeldDishFollowsTheMovedBodyWithTheRecordedDirectionalAxis) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    Vec3<double> const axis{0.0, 1.0, 0.0};
    ASSERT_TRUE(resolveOf(hold, agent(1, true, axis), map, at(k_t0)).has_value());
    Skier const moved = agent(1, false, {}, 1000);
    std::optional<SkiDishDraw> const d =
        resolveOf(hold, moved, map, at(k_t0 + k_ski_dish_hold_ns / 2));
    ASSERT_TRUE(d.has_value());
    Skier expected = moved;
    expected.live.body.skiing = true;
    expected.presentation.ski_axis = axis;
    std::optional<SkiDishPose> const p = dishOf(expected, map);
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
    ASSERT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    pruneSkiDishHold(hold);
    ASSERT_TRUE(hold.contains(1));
    EXPECT_FALSE(hold.at(1).seen);
    ASSERT_TRUE(resolveOf(hold, agent(1, false, {}), map, at(k_t0 + 1)).has_value());
    EXPECT_TRUE(hold.at(1).seen);
}

TEST(ResolveSkiDishTest, ReArmedSkiRestartsTheHoldFromTheLatestSkiingFrameWithTheLatestAxis) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    Vec3<double> const first_axis{1.0, 0.0, 0.0};
    Vec3<double> const latest_axis{0.0, 1.0, 0.0};
    ASSERT_TRUE(resolveOf(hold, agent(1, true, first_axis), map, at(k_t0)).has_value());
    ASSERT_TRUE(
        resolveOf(hold, agent(1, false, {}), map, at(k_t0 + k_ski_dish_hold_ns / 2)).has_value());
    std::int64_t const t1 = k_t0 + k_ski_dish_hold_ns;
    ASSERT_TRUE(resolveOf(hold, agent(1, true, latest_axis), map, at(t1)).has_value());
    std::int64_t const late = t1 + k_ski_dish_hold_ns;
    ASSERT_EQ(skiDishHoldAlpha(late - k_t0), 0.0f);
    ASSERT_TRUE(hold.at(1).shown.has_value());
    SkiDishShape const shown = *hold.at(1).shown;
    std::optional<SkiDishDraw> const d = resolveOf(hold, agent(1, false, {}), map, at(late));
    ASSERT_TRUE(d.has_value());
    EXPECT_FLOAT_EQ(d->alpha, k_ski_dish_alpha * skiDishHoldAlpha(late - t1));
    Skier expected = agent(1, true, latest_axis);
    std::optional<SkiDishPose> const p = dishOf(expected, map);
    ASSERT_TRUE(p.has_value());
    SkiDishShape const blended = approachSkiDishShape(
        shown, SkiDishShape{p->long_axis, p->long_radius_mm, p->short_radius_mm}, p->up, late - t1);
    EXPECT_NEAR(std::abs(dot(d->pose.long_axis, blended.long_axis)), 1.0, 1e-9);
    EXPECT_GE(std::abs(dot(d->pose.long_axis, p->long_axis)),
              std::abs(dot(shown.long_axis, p->long_axis)) - 1e-12);
    std::int64_t const end = t1 + k_ski_dish_hold_ns + k_ski_dish_fade_ns;
    EXPECT_FALSE(resolveOf(hold, agent(1, false, {}), map, at(end)).has_value());
}

TEST(ResolveSkiDishTest, BackwardsClockDropsTheEntry) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    EXPECT_FALSE(resolveOf(hold, agent(1, false, {}), map, at(k_t0 - 1)).has_value());
    EXPECT_FALSE(hold.contains(1));
    EXPECT_FALSE(resolveOf(hold, agent(1, false, {}), map, at(k_t0 + 1)).has_value());
}

TEST(ResolveSkiDishTest, AgentsAreHeldIndependently) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    EXPECT_FALSE(resolveOf(hold, agent(2, false, {}), map, at(k_t0 + 1)).has_value());
    EXPECT_TRUE(resolveOf(hold, agent(1, false, {}), map, at(k_t0 + 1)).has_value());
}

TEST(PruneSkiDishHoldTest, KeepsResolvedEntriesAndDropsUnresolvedOnesUntilEmpty) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    ASSERT_TRUE(resolveOf(hold, agent(2, true, {}), map, at(k_t0)).has_value());
    pruneSkiDishHold(hold);
    EXPECT_TRUE(hold.contains(1));
    EXPECT_TRUE(hold.contains(2));
    ASSERT_TRUE(resolveOf(hold, agent(1, false, {}), map, at(k_t0 + 1)).has_value());
    pruneSkiDishHold(hold);
    EXPECT_TRUE(hold.contains(1));
    EXPECT_FALSE(hold.contains(2));
    EXPECT_FALSE(resolveOf(hold, agent(2, false, {}), map, at(k_t0 + 2)).has_value());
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
            Skier const s = skier(suit::SuitType::k_medium, axis, z);
            std::optional<SkiDishPose> const p2 = dishOf(s, *map);
            ASSERT_TRUE(p2.has_value());
            std::optional<SkiDishPose> const p3 = dishOf(s, *map, shapeOf(*p2));
            ASSERT_TRUE(p3.has_value());
            expectSamePose(*p3, *p2);
        }
    }
}

TEST(SkiDishPoseShapeTest, NotSkiingHasNoDish) {
    GameMap const map = flatFloor();
    Skier s = skier(suit::SuitType::k_medium, Vec3<double>{});
    s.live.body.skiing = false;
    EXPECT_FALSE(dishOf(s, map, shapeAt(0.0, 600.0, 600.0)).has_value());
}

TEST(SkiDishPoseShapeTest, TakesTheShapeRadiiAndProjectsAnOutOfPlaneAxis) {
    GameMap const map = flatFloor();
    Skier const s = skier(suit::SuitType::k_medium, Vec3<double>{}, 1000);
    std::optional<SkiDishPose> const p =
        dishOf(s, map, SkiDishShape{Vec3d{0.0, 3.0, 4.0}, 777.0, 333.0});
    ASSERT_TRUE(p.has_value());
    expectUnitAndPerpendicular(*p);
    EXPECT_NEAR(axisAngle(p->long_axis, Vec3d{0.0, 1.0, 0.0}), 0.0, 1e-9);
    EXPECT_DOUBLE_EQ(p->long_radius_mm, 777.0);
    EXPECT_DOUBLE_EQ(p->short_radius_mm, 333.0);
}

TEST(SkiDishPoseShapeTest, AShapeAxisParallelToUpFallsBackToTheSkiAxisRule) {
    GameMap const map = flatFloor();
    Skier const s = skier(suit::SuitType::k_medium, Vec3<double>{0.0, 1.0, 0.0}, 1000);
    std::optional<SkiDishPose> const p2 = dishOf(s, map);
    std::optional<SkiDishPose> const p3 = dishOf(s, map, SkiDishShape{k_up, 500.0, 400.0});
    ASSERT_TRUE(p2.has_value());
    ASSERT_TRUE(p3.has_value());
    EXPECT_NEAR(axisAngle(p3->long_axis, p2->long_axis), 0.0, 1e-9);
}

TEST(SkiDishPoseShapeTest, TheTopIsTheFeetForAGivenShapeOnFlatAndSlopedGround) {
    GameMap const flat = flatFloor();
    GameMap const slope = tiltedSlabWithSolidGapWall();
    std::pair<GameMap const*, std::int64_t> const cases[] = {{&flat, -50},
                                                             {&slope, slopeGroundZ(slope) - 30}};
    double const r = suitRadiusMm(suit::SuitType::k_medium);
    for (auto const& [map, z] : cases) {
        for (double const deg : {0.0, 30.0, 90.0}) {
            SkiDishShape const shape = shapeAt(deg * k_pi / 180.0, 2.5 * r, 1.5 * r);
            std::optional<SkiDishPose> const p =
                dishOf(skier(suit::SuitType::k_medium, Vec3<double>{}, z), *map, shape);
            ASSERT_TRUE(p.has_value());
            expectNearVec(p->bottom_mm + p->up * p->height_mm,
                          Vec3d{0.0, 0.0, static_cast<double>(z)});
        }
    }
}

double directionalLongRadius(GameMap const& map) {
    std::optional<SkiDishPose> const p = dishOf(agent(1, true, Vec3<double>{1.0, 0.0, 0.0}), map);
    return p ? p->long_radius_mm : 0.0;
}

TEST(ResolveSkiDishTest, AFreshEntryDrawsTheTargetShape) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    Skier const s = agent(1, true, Vec3<double>{0.0, 1.0, 0.0});
    std::optional<SkiDishDraw> const d = resolveOf(hold, s, map, at(k_t0));
    std::optional<SkiDishPose> const p = dishOf(s, map);
    ASSERT_TRUE(d.has_value());
    ASSERT_TRUE(p.has_value());
    expectSamePose(d->pose, *p);
}

TEST(ResolveSkiDishTest, OmniToDirectionalSkiingGrowsTheDishStrictlyThenReachesTheTarget) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    double const target = directionalLongRadius(map);
    Vec3<double> const dir{1.0, 0.0, 0.0};
    ASSERT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    double prev = dishOf(agent(1, true, {}), map)->long_radius_mm;
    ASSERT_LT(prev, target);
    for (int i = 1; i <= 6; ++i) {
        std::optional<SkiDishDraw> const d =
            resolveOf(hold, agent(1, true, dir), map, at(k_t0 + i * k_small_ns));
        ASSERT_TRUE(d.has_value());
        EXPECT_GT(d->pose.long_radius_mm, prev) << "frame " << i;
        EXPECT_LT(d->pose.long_radius_mm, target) << "frame " << i;
        prev = d->pose.long_radius_mm;
    }
    std::optional<SkiDishDraw> const late = resolveOf(
        hold, agent(1, true, dir), map, at(k_t0 + 6 * k_small_ns + k_ski_dish_shape_snap_ns));
    ASSERT_TRUE(late.has_value());
    EXPECT_DOUBLE_EQ(late->pose.long_radius_mm, target);
}

// -- The lens placement, leanedSkiDish, skiDiscHalfAlpha ------------

TEST(SkiDishPoseTest, EverySuitsLensHangsOneThicknessBelowTheFeetAlongUp) {
    GameMap const map = flatFloor();
    double const thickness = toMillimetersF64(k_ski_layer) - k_ski_disc_surface_gap_mm;
    for (suit::SuitType const t : k_suits) {
        for (Vec3<double> const axis : {Vec3<double>{}, Vec3<double>{1.0, 0.0, 0.0}}) {
            std::optional<SkiDishPose> const p = dishOf(skier(t, axis, 250), map);
            ASSERT_TRUE(p.has_value());
            EXPECT_NEAR(p->height_mm, thickness, k_tol);
            expectNearVec(p->bottom_mm + p->up * p->height_mm, Vec3d{0.0, 0.0, 250.0});
            expectNearVec(p->bottom_mm, Vec3d{0.0, 0.0, 250.0} - p->up * thickness);
        }
    }
}

TEST(SkiDishPoseTest, OnATiltedSkiNormalTheBottomLiesAlongMinusTheNormal) {
    GameMap const map = flatFloor();
    double const s2 = std::sqrt(0.5);
    for (suit::SuitType const t : k_suits) {
        Skier s = skier(t, Vec3<double>{0.0, 1.0, 0.0}, 900);
        s.live.body.ski_normal = Vec3<double>{s2, 0.0, s2};
        std::optional<SkiDishPose> const p = dishOf(s, map);
        ASSERT_TRUE(p.has_value());
        expectNearVec(p->up, Vec3d{s2, 0.0, s2});
        Vec3d const feet{0.0, 0.0, 900.0};
        Vec3d const down = feet - p->bottom_mm;
        EXPECT_NEAR(len(down), p->height_mm, k_tol);
        expectNearVec(down * (1.0 / len(down)), p->up);
        // The three-argument form places it the same way.
        std::optional<SkiDishPose> const q =
            dishOf(s, map, SkiDishShape{Vec3d{0.0, 1.0, 0.0}, 900.0, 400.0});
        ASSERT_TRUE(q.has_value());
        expectNearVec(q->bottom_mm, p->bottom_mm);
        EXPECT_DOUBLE_EQ(q->height_mm, p->height_mm);
    }
}

SkiDishPose levelPoseAt(double z) {
    GameMap const map = flatFloor();
    return *dishOf(
        skier(suit::SuitType::k_medium, Vec3<double>{1.0, 0.0, 0.0}, static_cast<std::int64_t>(z)),
        map);
}

TEST(LeanedSkiDishTest, TheIdentityLeanReturnsThePose) {
    SkiDishPose const p = levelPoseAt(400.0);
    SkiDishPose const r = leanedSkiDish(p, SkiDiscLean{p.bottom_mm + p.up * p.height_mm, p.up});
    expectNearVec(r.bottom_mm, p.bottom_mm);
    expectNearVec(r.up, p.up);
    expectNearVec(r.long_axis, p.long_axis);
    EXPECT_NEAR(r.long_radius_mm, p.long_radius_mm, k_tol);
    EXPECT_NEAR(r.short_radius_mm, p.short_radius_mm, k_tol);
    EXPECT_NEAR(r.height_mm, p.height_mm, k_tol);
}

TEST(LeanedSkiDishTest, AFortyFiveDegreeLeanPutsTheTopOnTheSoleAlongTheLeanUp) {
    SkiDishPose const p = levelPoseAt(400.0);
    double const s2 = std::sqrt(0.5);
    SkiDiscLean const lean{Vec3d{30.0, -20.0, 380.0}, Vec3d{0.0, s2, s2}};
    SkiDishPose const r = leanedSkiDish(p, lean);
    expectNearVec(r.up, lean.up);
    expectNearVec(r.bottom_mm + r.up * r.height_mm, lean.sole_mm);
    EXPECT_NEAR(len(r.long_axis), 1.0, 1e-9);
    EXPECT_NEAR(dot(r.long_axis, r.up), 0.0, 1e-9);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
    EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm);
    EXPECT_DOUBLE_EQ(r.height_mm, p.height_mm);
}

TEST(LeanedSkiDishTest, ALongAxisParallelToTheLeanUpFallsBackToWorldXThenY) {
    SkiDishPose const p = levelPoseAt(400.0);  // long axis +x
    // Lean up = +x: the pose's axis and world +x both degenerate, so world +y.
    SkiDishPose const r =
        leanedSkiDish(p, SkiDiscLean{Vec3d{0.0, 0.0, 400.0}, Vec3d{1.0, 0.0, 0.0}});
    EXPECT_NEAR(axisAngle(r.long_axis, Vec3d{0.0, 1.0, 0.0}), 0.0, 1e-9);
    // Pose axis along +y, lean up = +y: world +x projected.
    SkiDishPose q = p;
    q.long_axis = Vec3d{0.0, 1.0, 0.0};
    SkiDishPose const s =
        leanedSkiDish(q, SkiDiscLean{Vec3d{0.0, 0.0, 400.0}, Vec3d{0.0, 1.0, 0.0}});
    EXPECT_NEAR(axisAngle(s.long_axis, Vec3d{1.0, 0.0, 0.0}), 0.0, 1e-9);
    EXPECT_NEAR(dot(s.long_axis, s.up), 0.0, 1e-9);
}

TEST(SkiDiscHalfAlphaTest, TwoHalvesCoverLikeOneLayer) {
    for (int i = 0; i <= 100; ++i) {
        float const a = static_cast<float>(i) / 100.0f;
        float const h = skiDiscHalfAlpha(a);
        EXPECT_NEAR((1.0f - h) * (1.0f - h), 1.0f - a, 1e-6f) << a;
    }
    EXPECT_FLOAT_EQ(skiDiscHalfAlpha(0.0f), 0.0f);
    EXPECT_FLOAT_EQ(skiDiscHalfAlpha(1.0f), 1.0f);
}

TEST(SkiDiscHalfAlphaTest, StrictlyIncreasingAndBelowTheAlphaInside) {
    float prev = skiDiscHalfAlpha(0.0f);
    for (int i = 1; i <= 100; ++i) {
        float const a = static_cast<float>(i) / 100.0f;
        float const h = skiDiscHalfAlpha(a);
        EXPECT_GT(h, prev) << a;
        if (i < 100) EXPECT_LT(h, a) << a;
        prev = h;
    }
}

TEST(SkiDiscHalfAlphaTest, OutOfRangeInputClamps) {
    EXPECT_FLOAT_EQ(skiDiscHalfAlpha(-0.5f), skiDiscHalfAlpha(0.0f));
    EXPECT_FLOAT_EQ(skiDiscHalfAlpha(1.7f), skiDiscHalfAlpha(1.0f));
}

TEST(ResolveSkiDishTest, ABackwardsClockSnapsTheShapeToTheTarget) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    ASSERT_TRUE(resolveOf(hold, agent(1, true, {}), map, at(k_t0)).has_value());
    std::optional<SkiDishDraw> const d =
        resolveOf(hold, agent(1, true, Vec3<double>{1.0, 0.0, 0.0}), map, at(k_t0 - 1));
    ASSERT_TRUE(d.has_value());
    EXPECT_DOUBLE_EQ(d->pose.long_radius_mm, directionalLongRadius(map));
}

// -- skiDiscOverGround ---------------------------------------------------------

// A trough along y: height slope * |x|, flat-normal fixture so the pose's up stays world up.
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

// A directional medium-suit lens along x with its feet at `feet_z` over the origin.
SkiDishPose lensAt(GameMap const& map, double feet_z) {
    std::optional<SkiDishPose> const p =
        dishOf(skier(suit::SuitType::k_medium, Vec3<double>{1.0, 0.0, 0.0},
                     static_cast<std::int64_t>(feet_z)),
               map);
    EXPECT_TRUE(p.has_value());
    return *p;
}

Vec3d topOf(SkiDishPose const& p) { return p.bottom_mm + p.up * p.height_mm; }

// Whether both rim ends of `p` at long radius `r` lie the surface gap above the layer-0 ground.
bool rimEndsClear(SkiDishPose const& p, GameMap const& map, double r) {
    Vec3d const c = topOf(p) - p.up * (p.height_mm / 2.0);
    for (double const sign : {1.0, -1.0}) {
        Vec3d const end = c + p.long_axis * (sign * r);
        double const g = sampleGround(map, end.x * mm, end.y * mm).height_mm.numerical_value_in(mm);
        if (end.z - g < k_ski_disc_surface_gap_mm) return false;
    }
    return true;
}

void expectSameExceptHeightAndLong(SkiDishPose const& r, SkiDishPose const& p) {
    expectNearVec(topOf(r), topOf(p));
    expectNearVec(r.up, p.up);
    expectNearVec(r.long_axis, p.long_axis);
    EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm);
}

TEST(SkiDiscOverGroundTest, AFullCushionOverFlatGroundIsExactlyThePose) {
    GameMap const map = flatFloor();
    double const layer = toMillimetersF64(k_ski_layer);
    for (double const feet : {layer, layer + 30.0}) {
        SkiDishPose const p = lensAt(map, feet);
        SkiDishPose const r = skiDiscOverGround(p, map);
        expectNearVec(r.bottom_mm, p.bottom_mm);
        expectSameExceptHeightAndLong(r, p);
        EXPECT_DOUBLE_EQ(r.height_mm, p.height_mm);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
    }
}

TEST(SkiDiscOverGroundTest, FeetInTheCushionThinTheLensToTheGapAboveTheGroundKeepingTheTop) {
    GameMap const map = flatFloor();
    SkiDishPose const full = lensAt(map, toMillimetersF64(k_ski_layer));
    double const feet = std::round(k_ski_disc_surface_gap_mm +
                                   (k_ski_disc_min_thickness_mm + full.height_mm) / 2.0);
    SkiDishPose const p = lensAt(map, feet);
    SkiDishPose const r = skiDiscOverGround(p, map);
    double const expected = feet - k_ski_disc_surface_gap_mm;
    ASSERT_GT(expected, k_ski_disc_min_thickness_mm);
    ASSERT_LT(expected, p.height_mm);
    EXPECT_NEAR(r.height_mm, expected, 1e-6);
    expectSameExceptHeightAndLong(r, p);
    EXPECT_NEAR(r.bottom_mm.z, k_ski_disc_surface_gap_mm, 1e-6);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
}

TEST(SkiDiscOverGroundTest, FeetAtOrBelowTheGroundFloorAtTheMinimumThickness) {
    GameMap const map = flatFloor();
    for (double const feet : {k_ski_disc_surface_gap_mm, 0.0, -20.0}) {
        SkiDishPose const p = lensAt(map, feet);
        SkiDishPose const r = skiDiscOverGround(p, map);
        EXPECT_NEAR(r.height_mm, k_ski_disc_min_thickness_mm, k_tol) << "feet " << feet;
        expectSameExceptHeightAndLong(r, p);
    }
}

TEST(SkiDiscOverGroundTest, OnASlopeTheThicknessIsTheClampAlongTheGroundNormal) {
    GameMap const map = rampAlongX(0.5);
    for (std::int64_t const feet : {-40, 0, 40, 90, 200}) {
        std::optional<SkiDishPose> const p =
            dishOf(skier(suit::SuitType::k_light, Vec3<double>{0.0, 1.0, 0.0}, feet), map);
        ASSERT_TRUE(p.has_value());
        SkiDishPose const r = skiDiscOverGround(*p, map);
        Vec3d const top = topOf(*p);
        GroundSample const g = sampleGround(map, top.x * mm, top.y * mm);
        Vec3d const n = normalized(Vec3d{g.normal_x, g.normal_y, g.normal_z});
        double const want = std::clamp(
            (top.z - g.height_mm.numerical_value_in(mm)) * n.z - k_ski_disc_surface_gap_mm,
            k_ski_disc_min_thickness_mm, p->height_mm);
        EXPECT_NEAR(r.height_mm, want, 1e-6) << "feet " << feet;
        EXPECT_LE(r.height_mm, p->height_mm);
        expectNearVec(topOf(r), top);
    }
}

TEST(SkiDiscOverGroundTest, BeyondTheGroundToleranceThePoseIsUnchanged) {
    double const tol = k_ski_dish_ground_tolerance_mm;
    // Below flat ground beyond the tolerance: inside it this would be floored at the minimum.
    GameMap const flat = flatFloor();
    SkiDishPose const below = lensAt(flat, -tol - 1.0);
    SkiDishPose const r = skiDiscOverGround(below, flat);
    expectNearVec(r.bottom_mm, below.bottom_mm);
    EXPECT_DOUBLE_EQ(r.height_mm, below.height_mm);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, below.long_radius_mm);
    // High over a trough steep enough to cut every rim end: no shortening out of tolerance.
    SkiDishPose const p0 = lensAt(flat, 0.0);
    GameMap const steep = troughAlongY(4.0 * (tol + 1.0) / p0.short_radius_mm);
    SkiDishPose const high = lensAt(steep, tol + 1.0);
    ASSERT_FALSE(rimEndsClear(high, steep, high.short_radius_mm));
    SkiDishPose const h = skiDiscOverGround(high, steep);
    EXPECT_DOUBLE_EQ(h.long_radius_mm, high.long_radius_mm);
    EXPECT_DOUBLE_EQ(h.height_mm, high.height_mm);
    expectNearVec(h.bottom_mm, high.bottom_mm);
}

TEST(SkiDiscOverGroundTest, AShallowTroughWhoseEndsClearKeepsTheLongRadius) {
    double const feet = toMillimetersF64(k_ski_layer);
    SkiDishPose const flat_pose = lensAt(flatFloor(), feet);
    double const rim_z = feet - flat_pose.height_mm / 2.0;
    GameMap const map =
        troughAlongY(0.5 * (rim_z - k_ski_disc_surface_gap_mm) / flat_pose.long_radius_mm);
    SkiDishPose const p = lensAt(map, feet);
    ASSERT_TRUE(rimEndsClear(p, map, p.long_radius_mm));
    SkiDishPose const r = skiDiscOverGround(p, map);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
    EXPECT_DOUBLE_EQ(r.height_mm, p.height_mm);
}

TEST(SkiDiscOverGroundTest, IsPure) {
    GameMap const map = troughAlongY(0.3);
    SkiDishPose const p = lensAt(map, toMillimetersF64(k_ski_layer));
    SkiDishPose const a = skiDiscOverGround(p, map);
    SkiDishPose const b = skiDiscOverGround(p, map);
    expectNearVec(a.bottom_mm, b.bottom_mm);
    EXPECT_EQ(a.height_mm, b.height_mm);
    EXPECT_EQ(a.long_radius_mm, b.long_radius_mm);
}

TEST(SkiDiscOverGroundTest, NeverChangesTheRadiiEvenOverASteepTrough) {
    double const feet = toMillimetersF64(k_ski_layer);
    GameMap const map = troughAlongY(2.0);
    SkiDishPose const p = lensAt(map, feet);
    ASSERT_FALSE(rimEndsClear(p, map, p.long_radius_mm));
    SkiDishPose const r = skiDiscOverGround(p, map);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
    EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm);
    expectNearVec(topOf(r), topOf(p));
}

TEST(SkiDiscOverGroundTest, APoseThinnerThanTheMinimumIsNeverThickened) {
    GameMap const map = flatFloor();
    SkiDishPose p = lensAt(map, 0.0);
    Vec3d const top = topOf(p);
    p.height_mm = k_ski_disc_min_thickness_mm / 2.0;
    p.bottom_mm = top - p.up * p.height_mm;
    SkiDishPose const r = skiDiscOverGround(p, map);
    EXPECT_NEAR(r.height_mm, p.height_mm, k_tol);
    expectNearVec(topOf(r), top);
}

// -- skiDiscGroundFit ----------------------------------------------------------

// Whether the four rim points of `p` (rim centre from its own height) at radius scale `s` lie at
// least `need` above the layer-0 ground, as skiDiscGroundFit's \detail names them.
bool rimClears(SkiDishPose const& p, GameMap const& map, double s, double need) {
    Vec3d const c = topOf(p) - p.up * (p.height_mm / 2.0);
    Vec3d const across{p.up.y * p.long_axis.z - p.up.z * p.long_axis.y,
                       p.up.z * p.long_axis.x - p.up.x * p.long_axis.z,
                       p.up.x * p.long_axis.y - p.up.y * p.long_axis.x};
    for (double const sign : {1.0, -1.0}) {
        for (Vec3d const pt : {c + p.long_axis * (sign * p.long_radius_mm * s),
                               c + across * (sign * p.short_radius_mm * s)}) {
            double const g =
                sampleGround(map, pt.x * mm, pt.y * mm).height_mm.numerical_value_in(mm);
            if (pt.z - g < need) return false;
        }
    }
    return true;
}

// `need` of the \detail for the thinned pose `t`.
double fitNeed(SkiDishPose const& t, GameMap const& map) {
    Vec3d const c = topOf(t) - t.up * (t.height_mm / 2.0);
    double const g = sampleGround(map, c.x * mm, c.y * mm).height_mm.numerical_value_in(mm);
    return std::min(k_ski_disc_surface_gap_mm, c.z - g);
}

// `r` is skiDiscOverGround(p) apart from the radii, both scaled by one factor <= 1.
void expectThinnedAndScaledTogether(SkiDishPose const& r, SkiDishPose const& p,
                                    GameMap const& map) {
    SkiDishPose const t = skiDiscOverGround(p, map);
    expectNearVec(r.bottom_mm, t.bottom_mm);
    expectNearVec(r.up, t.up);
    expectNearVec(r.long_axis, t.long_axis);
    EXPECT_DOUBLE_EQ(r.height_mm, t.height_mm);
    EXPECT_NEAR(r.long_radius_mm / r.short_radius_mm, p.long_radius_mm / p.short_radius_mm, 1e-9);
    EXPECT_LE(r.long_radius_mm, p.long_radius_mm);
}

Skier skierAt(suit::SuitType t, Vec3<double> axis, double feet_z) {
    return skier(t, axis, static_cast<std::int64_t>(feet_z));
}

// The scale is on the 17-candidate grid, every earlier candidate fails and the chosen one
// clears (unless it is the floor).
void expectFirstClearingCandidate(SkiDishPose const& p, GameMap const& map) {
    SkiDishPose const r = skiDiscGroundFit(p, map, 0.0);
    SkiDishPose const t = skiDiscOverGround(p, map);
    expectThinnedAndScaledTogether(r, p, map);
    double const need = fitNeed(t, map);
    double const s_min = std::min(1.0, k_ski_disc_min_radius_mm / p.short_radius_mm);
    double const s = r.short_radius_mm / p.short_radius_mm;
    double const k = (1.0 - s) / (1.0 - s_min) * 16.0;
    EXPECT_NEAR(k, std::round(k), 1e-6);
    int const ki = static_cast<int>(std::round(k));
    SkiDishPose thin = p;
    thin.bottom_mm = t.bottom_mm;
    thin.height_mm = t.height_mm;
    for (int i = 0; i < ki; ++i) {
        double const s_i = 1.0 - (1.0 - s_min) * i / 16.0;
        EXPECT_FALSE(rimClears(thin, map, s_i, need)) << "candidate " << i;
    }
    if (ki < 16) EXPECT_TRUE(rimClears(thin, map, s, need));
}

TEST(SkiDiscGroundFitTest, ATroughShrinksADirectionalLensToTheFirstClearingCandidate) {
    double const feet = toMillimetersF64(k_ski_layer);
    SkiDishPose const flat = lensAt(flatFloor(), feet);
    ASSERT_GT(flat.short_radius_mm, k_ski_disc_min_radius_mm);
    double const rim_z = feet - flat.height_mm / 2.0;
    // The long rim ends clear about halfway between full size and the floor.
    double const s_min = k_ski_disc_min_radius_mm / flat.short_radius_mm;
    GameMap const map = troughAlongY((rim_z - k_ski_disc_surface_gap_mm) /
                                     ((1.0 + s_min) / 2.0 * flat.long_radius_mm));
    SkiDishPose const p = lensAt(map, feet);
    SkiDishPose const r = skiDiscGroundFit(p, map, 0.0);
    EXPECT_LT(r.long_radius_mm, p.long_radius_mm);
    EXPECT_GT(r.short_radius_mm, k_ski_disc_min_radius_mm);
    expectFirstClearingCandidate(p, map);
}

TEST(SkiDiscGroundFitTest, ATroughShrinksAnOmniLensToTheFirstClearingCandidate) {
    double const feet = toMillimetersF64(k_ski_layer);
    std::optional<SkiDishPose> const flat =
        dishOf(skierAt(suit::SuitType::k_heavy, {}, feet), flatFloor());
    ASSERT_TRUE(flat.has_value());
    ASSERT_DOUBLE_EQ(flat->long_radius_mm, flat->short_radius_mm);
    double const rim_z = feet - flat->height_mm / 2.0;
    GameMap const map =
        troughAlongY((rim_z - k_ski_disc_surface_gap_mm) / (0.7 * flat->long_radius_mm));
    std::optional<SkiDishPose> const p = dishOf(skierAt(suit::SuitType::k_heavy, {}, feet), map);
    ASSERT_TRUE(p.has_value());
    SkiDishPose const r = skiDiscGroundFit(*p, map, 0.0);
    EXPECT_LT(r.long_radius_mm, p->long_radius_mm);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, r.short_radius_mm);
    expectFirstClearingCandidate(*p, map);
}

TEST(SkiDiscGroundFitTest, ATroughTooSteepForAnyCandidateFloorsTheShortRadius) {
    double const feet = toMillimetersF64(k_ski_layer);
    GameMap const map = troughAlongY(3.0);
    SkiDishPose const p = lensAt(map, feet);
    ASSERT_GT(p.short_radius_mm, k_ski_disc_min_radius_mm);
    SkiDishPose const r = skiDiscGroundFit(p, map, 0.0);
    EXPECT_NEAR(r.short_radius_mm, k_ski_disc_min_radius_mm, 1e-9);
    expectFirstClearingCandidate(p, map);
}

TEST(SkiDiscGroundFitTest, ALensAlreadyBelowTheFloorIsNeverShrunk) {
    double const feet = toMillimetersF64(k_ski_layer);
    GameMap const map = troughAlongY(3.0);
    for (suit::SuitType const t : k_suits) {
        std::optional<SkiDishPose> const p =
            dishOf(skierAt(t, Vec3<double>{1.0, 0.0, 0.0}, feet), map);
        ASSERT_TRUE(p.has_value());
        if (p->short_radius_mm > k_ski_disc_min_radius_mm) continue;
        SkiDishPose const r = skiDiscGroundFit(*p, map, 0.0);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, p->long_radius_mm);
        EXPECT_DOUBLE_EQ(r.short_radius_mm, p->short_radius_mm);
    }
    SkiDishPose p = lensAt(map, feet);
    p.short_radius_mm = k_ski_disc_min_radius_mm / 2.0;
    p.long_radius_mm = 3.0 * p.short_radius_mm;
    SkiDishPose const r = skiDiscGroundFit(p, map, 0.0);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
    EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm);
}

TEST(SkiDiscGroundFitTest, FlatGroundKeepsTheRadiiEvenWithTheFeetInsideTheCushion) {
    GameMap const map = flatFloor();
    double const layer = toMillimetersF64(k_ski_layer);
    for (double const feet : {layer + 30.0, layer, 25.0, k_ski_disc_surface_gap_mm, 0.0, -20.0}) {
        SkiDishPose const p = lensAt(map, feet);
        SkiDishPose const r = skiDiscGroundFit(p, map, 0.0);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm) << "feet " << feet;
        EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm) << "feet " << feet;
        expectThinnedAndScaledTogether(r, p, map);
    }
}

TEST(SkiDiscGroundFitTest, ConvexGroundKeepsTheRadii) {
    GameMap const map = troughAlongY(-1.0);  // a ridge along y
    for (double const feet : {toMillimetersF64(k_ski_layer), 0.0}) {
        SkiDishPose const p = lensAt(map, feet);
        SkiDishPose const r = skiDiscGroundFit(p, map, 0.0);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm) << "feet " << feet;
        EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm) << "feet " << feet;
    }
}

TEST(SkiDiscGroundFitTest, BeyondTheGroundToleranceIsTheUnchangedPose) {
    GameMap const map = troughAlongY(3.0);
    SkiDishPose const p = lensAt(map, k_ski_dish_ground_tolerance_mm + 1.0);
    SkiDishPose const r = skiDiscGroundFit(p, map, 0.0);
    expectNearVec(r.bottom_mm, p.bottom_mm);
    EXPECT_DOUBLE_EQ(r.height_mm, p.height_mm);
    EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
    EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm);
}

TEST(SkiDiscGroundFitTest, ARegionBesideTheLensAndACeilingAboveDoNotChangeTheFit) {
    // halfHeightDivider's wall region runs along y = 0; the lens sits 4000 mm off it, under the
    // cavern's ceiling, over the same flat floor as flatFloor.
    GameMap const walled = halfHeightDivider();
    GameMap const plain = flatFloor();
    for (double const feet : {toMillimetersF64(k_ski_layer), 30.0}) {
        SkiDishPose p = lensAt(plain, feet);
        p.bottom_mm.y += 4000.0;
        expectSamePose(skiDiscGroundFit(p, walled, 0.0), skiDiscGroundFit(p, plain, 0.0));
    }
}

TEST(SkiDiscGroundFitTest, IsPure) {
    GameMap const map = troughAlongY(0.3);
    SkiDishPose const p = lensAt(map, toMillimetersF64(k_ski_layer));
    SkiDishPose const a = skiDiscGroundFit(p, map, 0.0);
    SkiDishPose const b = skiDiscGroundFit(p, map, 0.0);
    expectNearVec(a.bottom_mm, b.bottom_mm);
    EXPECT_EQ(a.height_mm, b.height_mm);
    EXPECT_EQ(a.long_radius_mm, b.long_radius_mm);
    EXPECT_EQ(a.short_radius_mm, b.short_radius_mm);
}

// -- resolveSkiDish over a ground fit ------------------------------------------

TEST(ResolveSkiDishTest, EnteringAndLeavingATroughBlendsTheFittedRadiiWithoutAStep) {
    double const feet = toMillimetersF64(k_ski_layer);
    Skier s = skierAt(suit::SuitType::k_medium, Vec3<double>{1.0, 0.0, 0.0}, feet);
    s.spawn.agent_id = 7;
    GameMap const flat = flatFloor();
    GameMap const trough = troughAlongY(3.0);
    double const max_lift = toMillimetersF64(maxSkiFootLift(s.spawn.suit_type));
    SkiDishPose const full_pose = skiDiscGroundFit(*dishOf(s, flat), flat, max_lift);
    double const full = full_pose.long_radius_mm;
    double const ratio = full_pose.long_radius_mm / full_pose.short_radius_mm;
    double const fitted = skiDiscGroundFit(*dishOf(s, trough), trough, max_lift).long_radius_mm;
    ASSERT_LT(fitted, full);

    SkiDishHold hold;
    std::int64_t t = k_t0;
    std::optional<SkiDishDraw> d = resolveOf(hold, s, flat, at(t));
    ASSERT_TRUE(d.has_value());
    EXPECT_DOUBLE_EQ(d->pose.long_radius_mm, full);

    constexpr std::int64_t k_frame = 16'000'000;
    auto run = [&](GameMap const& map, double from, double target) {
        double prev = from;
        for (std::int64_t e = 0; e < k_ski_dish_shape_snap_ns / 2; e += k_frame) {
            t += k_frame;
            d = resolveOf(hold, s, map, at(t));
            ASSERT_TRUE(d.has_value());
            double const r = d->pose.long_radius_mm;
            // Moving monotonically toward the target, never past it ...
            EXPECT_LE(std::abs(r - target), std::abs(prev - target) + 1e-9);
            EXPECT_GE((r - target) * (from - target), -1e-9);
            // ... covering at most the blend's share of what is left in one frame.
            double const share =
                -std::expm1(-static_cast<double>(k_frame) /
                            static_cast<double>(k_ski_dish_shape_time_constant_ns));
            EXPECT_LE(std::abs(r - prev), share * std::abs(prev - target) * (1.0 + 1e-3) + 1e-9);
            EXPECT_NEAR(r / d->pose.short_radius_mm, ratio, 1e-6);
            prev = r;
        }
        EXPECT_NEAR(prev, target, 1e-3 * std::abs(from - target));
    };
    run(trough, full, fitted);
    run(flat, fitted, full);
}

TEST(ResolveSkiDishTest, AnOmniTargetKeepsTheShownLongAxisWhileTheRadiiBlendTowardTheRound) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    std::optional<SkiDishDraw> const first =
        resolveOf(hold, agent(1, true, Vec3<double>{0.0, 1.0, 0.0}), map, at(k_t0));
    ASSERT_TRUE(first.has_value());
    ASSERT_GT(first->pose.long_radius_mm, first->pose.short_radius_mm);
    std::optional<SkiDishPose> const round = dishOf(agent(1, true, {}), map);
    ASSERT_TRUE(round.has_value());
    ASSERT_DOUBLE_EQ(round->long_radius_mm, round->short_radius_mm);
    ASSERT_LT(std::abs(dot(round->long_axis, first->pose.long_axis)), 0.5);

    std::optional<SkiDishDraw> const d =
        resolveOf(hold, agent(1, true, {}), map, at(k_t0 + k_small_ns));
    ASSERT_TRUE(d.has_value());
    EXPECT_NEAR(std::abs(dot(d->pose.long_axis, first->pose.long_axis)), 1.0, 1e-9);
    SkiDishShape const expected = approachSkiDishShape(
        shapeOf(first->pose),
        SkiDishShape{first->pose.long_axis, round->long_radius_mm, round->short_radius_mm},
        round->up, k_small_ns);
    EXPECT_NEAR(d->pose.long_radius_mm, expected.long_radius_mm, 1e-9);
    EXPECT_NEAR(d->pose.short_radius_mm, expected.short_radius_mm, 1e-9);
    EXPECT_NE(d->pose.long_radius_mm, round->long_radius_mm);
}

TEST(ResolveSkiDishTest, DirectionalToOmniReachesTheRoundDishOnTheShownAxisAfterTheSnap) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    std::optional<SkiDishDraw> const first =
        resolveOf(hold, agent(1, true, Vec3<double>{0.0, 1.0, 0.0}), map, at(k_t0));
    ASSERT_TRUE(first.has_value());
    std::optional<SkiDishPose> const round = dishOf(agent(1, true, {}), map);
    ASSERT_TRUE(round.has_value());
    std::optional<SkiDishDraw> const d =
        resolveOf(hold, agent(1, true, {}), map, at(k_t0 + k_ski_dish_shape_snap_ns));
    ASSERT_TRUE(d.has_value());
    EXPECT_NEAR(d->pose.long_radius_mm, round->long_radius_mm, 1e-9);
    EXPECT_NEAR(d->pose.short_radius_mm, round->short_radius_mm, 1e-9);
    EXPECT_NEAR(std::abs(dot(d->pose.long_axis, first->pose.long_axis)), 1.0, 1e-9);
}

TEST(ResolveSkiDishTest, AHeldFrameBlendsFromTheShownShapeTowardTheRecordedAxis) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    Vec3<double> const latest_axis{0.0, 1.0, 0.0};
    ASSERT_TRUE(
        resolveOf(hold, agent(1, true, Vec3<double>{1.0, 0.0, 0.0}), map, at(k_t0)).has_value());
    ASSERT_TRUE(
        resolveOf(hold, agent(1, true, latest_axis), map, at(k_t0 + k_small_ns)).has_value());
    ASSERT_TRUE(hold.at(1).shown.has_value());
    SkiDishShape const shown = *hold.at(1).shown;

    std::optional<SkiDishDraw> const d =
        resolveOf(hold, agent(1, false, {}, 1000), map, at(k_t0 + (2 * k_small_ns)));
    ASSERT_TRUE(d.has_value());
    Skier target_state = agent(1, true, latest_axis, 1000);
    std::optional<SkiDishPose> const target = dishOf(target_state, map);
    ASSERT_TRUE(target.has_value());
    SkiDishShape const expected =
        approachSkiDishShape(shown, shapeOf(*target), target->up, k_small_ns);
    EXPECT_NEAR(std::abs(dot(d->pose.long_axis, expected.long_axis)), 1.0, 1e-9);
    EXPECT_NEAR(d->pose.long_radius_mm, expected.long_radius_mm, 1e-9);
    EXPECT_NEAR(d->pose.short_radius_mm, expected.short_radius_mm, 1e-9);
    EXPECT_NEAR(d->pose.bottom_mm.x, target->bottom_mm.x, 1e-9);
    EXPECT_LT(std::abs(dot(d->pose.long_axis, target->long_axis)), 1.0 - 1e-6);
}

// -- The lift over a dip (skiDiscRequiredLiftMm, skiDiscGroundFit's max_lift_mm,
//    SkiDishShape::lift_mm, SkiDishDraw::lift_mm) ----------------------------------------

SkiDishPose raised(SkiDishPose p, double lift_mm) {
    p.bottom_mm = p.bottom_mm + Vec3d{0.0, 0.0, lift_mm};
    return p;
}

double layerMm() { return toMillimetersF64(k_ski_layer); }

TEST(SkiDiscRequiredLiftTest, AFullCushionOverFlatGroundNeedsNone) {
    GameMap const map = flatFloor();
    for (double const feet : {layerMm(), layerMm() + 1.0, layerMm() + 400.0}) {
        EXPECT_EQ(skiDiscRequiredLiftMm(lensAt(map, feet), map), 0.0) << feet;
    }
}

// Over flat ground the lowest point decides: the cushion's shortfall below a full layer.
TEST(SkiDiscRequiredLiftTest, FeetInsideTheCushionOverFlatGroundNeedTheShortfall) {
    GameMap const map = flatFloor();
    for (double const feet : {layerMm() - 1.0, 40.0, 0.0, -30.0}) {
        EXPECT_NEAR(skiDiscRequiredLiftMm(lensAt(map, feet), map), layerMm() - feet, 1e-6) << feet;
    }
}

TEST(SkiDiscRequiredLiftTest, ADeeperTroughNeedsMore) {
    double prev = 0.0;
    for (double const slope : {0.05, 0.1, 0.2, 0.4}) {
        GameMap const map = troughAlongY(slope);
        double const lift = skiDiscRequiredLiftMm(lensAt(map, layerMm()), map);
        EXPECT_GT(lift, prev) << slope;
        prev = lift;
    }
}

TEST(SkiDiscRequiredLiftTest, RaisingThePoseByItsLiftLeavesNoneAndLessLeavesTheRest) {
    for (double const slope : {0.1, 0.4}) {
        GameMap const map = troughAlongY(slope);
        SkiDishPose const p = lensAt(map, layerMm());
        double const lift = skiDiscRequiredLiftMm(p, map);
        ASSERT_GT(lift, 0.0);
        EXPECT_NEAR(skiDiscRequiredLiftMm(raised(p, lift), map), 0.0, 1e-6) << slope;
        EXPECT_NEAR(skiDiscRequiredLiftMm(raised(p, lift / 4.0), map), 0.75 * lift, 1e-6) << slope;
    }
}

TEST(SkiDiscRequiredLiftTest, ConvexGroundAtAFullCushionNeedsNone) {
    GameMap const map = troughAlongY(-0.5);  // a ridge along y
    EXPECT_EQ(skiDiscRequiredLiftMm(lensAt(map, layerMm()), map), 0.0);
}

/// \brief `p` moved 4000 mm along +y, clear of halfHeightDivider's divider: the divider's top is
///   the floor only over its own columns, and beside it the cavern floor matches flatFloor.
SkiDishPose besideTheDivider(SkiDishPose p) {
    p.bottom_mm.y += 4000.0;
    return p;
}

TEST(SkiDiscRequiredLiftTest, ARegionBesideTheLensAndACeilingAboveDoNotChangeItAndItIsPure) {
    GameMap const walled = halfHeightDivider();
    GameMap const plain = flatFloor();
    for (double const feet : {layerMm(), 30.0}) {
        SkiDishPose const p = besideTheDivider(lensAt(plain, feet));
        EXPECT_EQ(skiDiscRequiredLiftMm(p, walled), skiDiscRequiredLiftMm(p, plain)) << feet;
        EXPECT_EQ(skiDiscRequiredLiftMm(p, walled), skiDiscRequiredLiftMm(p, walled)) << feet;
    }
}

TEST(SkiDiscGroundFitLiftTest, ALiftWithinTheCapRaisesTheTopByTheRequiredLiftAndKeepsTheRadii) {
    for (double const slope : {0.1, 0.4, 3.0}) {
        GameMap const map = troughAlongY(slope);
        SkiDishPose const p = lensAt(map, layerMm());
        double const need = skiDiscRequiredLiftMm(p, map);
        ASSERT_GT(need, 0.0);
        for (double const cap : {need, 2.0 * need + 100.0}) {
            SkiDishPose const r = skiDiscGroundFit(p, map, cap);
            SCOPED_TRACE(::testing::Message() << "slope " << slope << " cap " << cap);
            expectNearVec(topOf(r), topOf(p) + Vec3d{0.0, 0.0, need});
            EXPECT_NEAR(r.long_radius_mm, p.long_radius_mm, 1e-9);
            EXPECT_NEAR(r.short_radius_mm, p.short_radius_mm, 1e-9);
            expectNearVec(r.up, p.up);
            expectNearVec(r.long_axis, p.long_axis);
            EXPECT_DOUBLE_EQ(r.height_mm, skiDiscOverGround(raised(p, need), map).height_mm);
        }
    }
}

TEST(SkiDiscGroundFitLiftTest, ACappedLiftRaisesByTheCapAndShrinksOnlyWhereItCannotClear) {
    GameMap const map = troughAlongY(3.0);
    SkiDishPose const p = lensAt(map, layerMm());
    double const need = skiDiscRequiredLiftMm(p, map);
    double const cap = need / 4.0;
    SkiDishPose const r = skiDiscGroundFit(p, map, cap);
    expectNearVec(topOf(r), topOf(p) + Vec3d{0.0, 0.0, cap});
    EXPECT_LT(r.long_radius_mm, p.long_radius_mm);
    EXPECT_NEAR(r.long_radius_mm / r.short_radius_mm, p.long_radius_mm / p.short_radius_mm, 1e-9);
    EXPECT_GE(r.short_radius_mm, k_ski_disc_min_radius_mm - 1e-9);
    EXPECT_DOUBLE_EQ(r.height_mm, skiDiscOverGround(raised(p, cap), map).height_mm);
}

TEST(SkiDiscGroundFitLiftTest, AFullCushionOverFlatGroundIsTheZeroLiftFitForAnyCap) {
    GameMap const map = flatFloor();
    SkiDishPose const p = lensAt(map, layerMm());
    SkiDishPose const zero = skiDiscGroundFit(p, map, 0.0);
    for (double const cap : {1.0, 250.0, 1e6}) {
        expectSamePose(skiDiscGroundFit(p, map, cap), zero);
    }
}

TEST(SkiDiscGroundFitLiftTest, BeyondTheGroundToleranceAnyCapIsTheUnchangedPose) {
    GameMap const map = troughAlongY(3.0);
    SkiDishPose const p = lensAt(map, k_ski_dish_ground_tolerance_mm + 1.0);
    for (double const cap : {0.0, 300.0}) {
        expectSamePose(skiDiscGroundFit(p, map, cap), p);
    }
}

TEST(SkiDiscGroundFitLiftTest, ARegionBesideTheLensAndACeilingAboveDoNotChangeItAndItIsPure) {
    GameMap const walled = halfHeightDivider();
    GameMap const plain = flatFloor();
    SkiDishPose const p = besideTheDivider(lensAt(plain, 30.0));
    expectSamePose(skiDiscGroundFit(p, walled, 200.0), skiDiscGroundFit(p, plain, 200.0));
    expectSamePose(skiDiscGroundFit(p, walled, 200.0), skiDiscGroundFit(p, walled, 200.0));
}

SkiDishShape liftedShape(double angle, double long_r, double short_r, double lift) {
    SkiDishShape s = shapeAt(angle, long_r, short_r);
    s.lift_mm = lift;
    return s;
}

TEST(ApproachSkiDishShapeTest, TheLiftBlendsLikeTheRadii) {
    SkiDishShape const shown = liftedShape(0.2, 900.0, 300.0, 10.0);
    SkiDishShape const target = liftedShape(0.2, 600.0, 200.0, 170.0);
    for (std::int64_t const e : {std::int64_t{1'000'000}, std::int64_t{30'000'000}}) {
        SkiDishShape const m = approachSkiDishShape(shown, target, k_up, e);
        double const share = (m.long_radius_mm - shown.long_radius_mm) /
                             (target.long_radius_mm - shown.long_radius_mm);
        ASSERT_GT(share, 0.0);
        ASSERT_LT(share, 1.0);
        EXPECT_NEAR((m.lift_mm - shown.lift_mm) / (target.lift_mm - shown.lift_mm), share, 1e-9);
    }
    EXPECT_DOUBLE_EQ(approachSkiDishShape(shown, target, k_up, 0).lift_mm, shown.lift_mm);
    EXPECT_DOUBLE_EQ(approachSkiDishShape(shown, target, k_up, k_ski_dish_shape_snap_ns).lift_mm,
                     target.lift_mm);
}

TEST(SkiDishPoseShapeTest, TheShapesLiftRaisesTheLensAlongWorldZ) {
    GameMap const flat = flatFloor();
    double const s2 = std::sqrt(0.5);
    for (Vec3<double> const normal : {Vec3<double>{}, Vec3<double>{s2, 0.0, s2}}) {
        Skier s = skier(suit::SuitType::k_medium, Vec3<double>{0.0, 1.0, 0.0}, 300);
        s.live.body.ski_normal = normal;
        SkiDishShape const level = shapeAt(1.0, 800.0, 400.0);
        SkiDishShape const up = liftedShape(1.0, 800.0, 400.0, 75.0);
        std::optional<SkiDishPose> const a = dishOf(s, flat, level);
        std::optional<SkiDishPose> const b = dishOf(s, flat, up);
        ASSERT_TRUE(a.has_value());
        ASSERT_TRUE(b.has_value());
        expectNearVec(topOf(*b), Vec3d{0.0, 0.0, 375.0});
        expectNearVec(b->bottom_mm, a->bottom_mm + Vec3d{0.0, 0.0, 75.0});
        expectNearVec(b->up, a->up);
        expectNearVec(b->long_axis, a->long_axis);
        EXPECT_DOUBLE_EQ(b->height_mm, a->height_mm);
    }
}

// A medium skier over a trough at a full layer, not locked: the lens needs a lift.
Skier troughSkier(std::uint64_t id) {
    Skier s = skierAt(suit::SuitType::k_medium, Vec3<double>{1.0, 0.0, 0.0}, layerMm());
    s.spawn.agent_id = id;
    return s;
}

double maxLiftMm(PlayerState const& s) {
    return toMillimetersF64(maxSkiFootLift(s.spawn.suit_type));
}

TEST(ResolveSkiDishLiftTest, AFreshEntryDrawsTheGroundFitsLiftCappedByTheKnees) {
    for (double const slope : {0.1, 3.0}) {
        GameMap const map = troughAlongY(slope);
        Skier const s = troughSkier(3);
        SkiDishPose const p = *dishOf(s, map);
        SkiDishPose const f = skiDiscGroundFit(p, map, maxLiftMm(s));
        double const lift = topOf(f).z - topOf(p).z;
        ASSERT_GT(lift, 0.0);
        EXPECT_LE(lift, maxLiftMm(s) + 1e-9);
        SkiDishHold hold;
        std::optional<SkiDishDraw> const d = resolveOf(hold, s, map, at(k_t0));
        ASSERT_TRUE(d.has_value());
        EXPECT_NEAR(d->lift_mm, lift, 1e-9) << slope;
        expectNearVec(topOf(d->pose), topOf(p) + Vec3d{0.0, 0.0, lift});
        EXPECT_NEAR(d->pose.long_radius_mm, f.long_radius_mm, 1e-9);
    }
}

TEST(ResolveSkiDishLiftTest, AFullCushionOverFlatGroundHasNoLift) {
    GameMap const map = flatFloor();
    SkiDishHold hold;
    std::optional<SkiDishDraw> const d = resolveOf(hold, troughSkier(4), map, at(k_t0));
    ASSERT_TRUE(d.has_value());
    EXPECT_EQ(d->lift_mm, 0.0);
}

TEST(ResolveSkiDishLiftTest, ALockedSuitGetsNoLiftAndItsOwnShape) {
    GameMap const map = troughAlongY(3.0);
    Skier s = troughSkier(5);
    s.live.body.ski_locked = true;
    s.live.body.ski_normal = Vec3<double>{-1.0, 0.0, 0.0};
    SkiDishHold hold;
    std::optional<SkiDishDraw> const d = resolveOf(hold, s, map, at(k_t0));
    std::optional<SkiDishPose> const p = dishOf(s, map);
    ASSERT_TRUE(d.has_value());
    ASSERT_TRUE(p.has_value());
    EXPECT_EQ(d->lift_mm, 0.0);
    expectSamePose(d->pose, *p);
}

TEST(ResolveSkiDishLiftTest, EnteringADipTheLiftBlendsUpWithoutAStepAndLockingDropsItGradually) {
    GameMap const flat = flatFloor();
    GameMap const dip = troughAlongY(0.1);
    Skier s = troughSkier(6);
    double const target =
        topOf(skiDiscGroundFit(*dishOf(s, dip), dip, maxLiftMm(s))).z - topOf(*dishOf(s, dip)).z;
    ASSERT_GT(target, 0.0);
    double const share = -std::expm1(-static_cast<double>(k_small_ns) /
                                     static_cast<double>(k_ski_dish_shape_time_constant_ns));
    SkiDishHold hold;
    std::int64_t t = k_t0;
    ASSERT_EQ(resolveOf(hold, s, flat, at(t))->lift_mm, 0.0);
    double prev = 0.0;
    for (int i = 0; i < 5; ++i) {
        t += k_small_ns;
        std::optional<SkiDishDraw> const d = resolveOf(hold, s, dip, at(t));
        ASSERT_TRUE(d.has_value());
        EXPECT_GT(d->lift_mm, prev) << i;
        EXPECT_LT(d->lift_mm, target) << i;
        EXPECT_NEAR(d->lift_mm - prev, share * (target - prev), 1e-6) << i;
        expectNearVec(topOf(d->pose), Vec3d{0.0, 0.0, layerMm() + d->lift_mm});
        prev = d->lift_mm;
    }
    // Locked on a face across the ski axis (an axis along the lock normal would snap the shape).
    s.live.body.ski_locked = true;
    s.live.body.ski_normal = Vec3<double>{0.0, -1.0, 0.0};
    t += k_small_ns;
    std::optional<SkiDishDraw> const locked = resolveOf(hold, s, dip, at(t));
    ASSERT_TRUE(locked.has_value());
    EXPECT_LT(locked->lift_mm, prev);
    EXPECT_GT(locked->lift_mm, 0.0);
}

// -- The dish on stacked maps: every ground read is floorUnder's floor ----------------------
//
// flatSlabWithShaft: floor at 0, slab [3000, 4000] mm, a void shaft of radius 3000 mm at the
// origin. Columns at x = 5000 are outside the shaft.

constexpr double k_slab_top_mm = 4000.0;
constexpr double k_off_shaft_x_mm = 5000.0;

/// \brief A skiing, unlocked body of `suit_type` with zero ski_normal, feet at (x_mm, y_mm, z_mm)
///   and ski axis `axis`.
Skier stackedSkier(suit::SuitType suit_type, double x_mm, double y_mm, double z_mm,
                   Vec3<double> axis = {}) {
    Skier s = skier(suit_type, axis);
    s.spawn.agent_id = 40 + static_cast<std::uint64_t>(suit_type);
    s.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                  exactLengthFromMm(std::llround(y_mm)),
                                                  exactLengthFromMm(std::llround(z_mm))};
    return s;
}

/// \brief floorUnder's bound at (x, y) for reference height z; expects it to exist.
IntervalBound floorOf(GameMap const& map, double x_mm, double y_mm, double z_mm) {
    std::optional<IntervalBound> const f =
        floorUnder(map, milliMetersF64(x_mm), milliMetersF64(y_mm), milliMetersF64(z_mm));
    EXPECT_TRUE(f.has_value());
    return f.value_or(IntervalBound{});
}

Vec3d unitNormalOf(IntervalBound const& b) {
    return normalized(Vec3d{b.normal_x, b.normal_y, b.normal_z});
}

/// \brief A flat layer 0 at z = 0 under a slab tilted along x (slope 0.2) from 3000 + 0.2 x to
///   4000 + 0.2 x, both slab layers with the tilted normal baked. No regions.
GameMap tiltedSlabOverFlatFloor() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    constexpr double k_slope = 0.2;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, k_slope, 0.0, [](double x, double) { return 3000.0 + k_slope * x; }));
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, k_slope, 0.0, [](double x, double) { return 4000.0 + k_slope * x; }));
    buildRegionIndex(&map);
    return map;
}

TEST(SkiDishStackedTest, UpIsTheTiltedUpperFloorsNormalNotLayerZerosOrWorldUp) {
    GameMap const map = tiltedSlabOverFlatFloor();
    double const feet_z = k_slab_top_mm + layerMm();  // the slab top is 4000 at x = 0
    Vec3d const n = unitNormalOf(floorOf(map, 0.0, 0.0, feet_z));
    Vec3d const layer0 = unitNormalOf(floorOf(map, 0.0, 0.0, 1000.0));
    ASSERT_GT(std::abs(n.x), 0.01) << "the slab should be tilted";
    ASSERT_NEAR(layer0.z, 1.0, 1e-9) << "layer 0 should be level";
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        std::optional<SkiDishPose> const p = dishOf(stackedSkier(t, 0.0, 0.0, feet_z), map);
        ASSERT_TRUE(p.has_value());
        expectNearVec(p->up, n);
        EXPECT_LT(p->up.z, 1.0 - 1e-3);
        expectUnitAndPerpendicular(*p);
    }
}

TEST(SkiDishStackedTest, UpIsTheSlabTopsNormalOneSkiLayerAboveIt) {
    GameMap const map = flatSlabWithShaft();
    double const feet_z = k_slab_top_mm + layerMm();
    Vec3d const n = unitNormalOf(floorOf(map, k_off_shaft_x_mm, 0.0, feet_z));
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        std::optional<SkiDishPose> const p =
            dishOf(stackedSkier(t, k_off_shaft_x_mm, 0.0, feet_z), map);
        ASSERT_TRUE(p.has_value());
        expectNearVec(p->up, n);
    }
}

TEST(SkiDishStackedTest, LessThanACushionAboveTheSlabTopThinsTheLensKeepingItsTop) {
    GameMap const map = flatSlabWithShaft();
    double const feet_z = k_slab_top_mm + layerMm() / 2.0;
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        std::optional<SkiDishPose> const p =
            dishOf(stackedSkier(t, k_off_shaft_x_mm, 0.0, feet_z), map);
        ASSERT_TRUE(p.has_value());
        SkiDishPose const r = skiDiscOverGround(*p, map);
        EXPECT_LT(r.height_mm, p->height_mm);
        expectNearVec(topOf(r), topOf(*p));
        EXPECT_GT(r.bottom_mm.z, k_slab_top_mm);
    }
}

TEST(SkiDishStackedTest, InTheCaveUnderTheSlabTheDishReadsTheCaveFloor) {
    GameMap const map = flatSlabWithShaft();
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        // One ski layer above the cave floor: up is the cave floor's normal, a full cushion.
        double const full_z = layerMm();
        Vec3d const n = unitNormalOf(floorOf(map, k_off_shaft_x_mm, 0.0, full_z));
        std::optional<SkiDishPose> const p =
            dishOf(stackedSkier(t, k_off_shaft_x_mm, 0.0, full_z), map);
        ASSERT_TRUE(p.has_value());
        expectNearVec(p->up, n);
        EXPECT_EQ(skiDiscRequiredLiftMm(*p, map), 0.0);
        // Half a layer above it: thinned toward the cave floor, never toward the slab overhead.
        std::optional<SkiDishPose> const low =
            dishOf(stackedSkier(t, k_off_shaft_x_mm, 0.0, layerMm() / 2.0), map);
        ASSERT_TRUE(low.has_value());
        SkiDishPose const r = skiDiscOverGround(*low, map);
        EXPECT_LT(r.height_mm, low->height_mm);
        EXPECT_GT(r.bottom_mm.z, 0.0);
        EXPECT_GT(skiDiscRequiredLiftMm(*low, map), 0.0);
    }
}

TEST(SkiDishStackedTest, TheGroundFitLiftsAndThinsAgainstTheSlabTopNotLayerZero) {
    GameMap const map = flatSlabWithShaft();
    double const feet_z = k_slab_top_mm + layerMm() / 2.0;
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        std::optional<SkiDishPose> const p =
            dishOf(stackedSkier(t, k_off_shaft_x_mm, 0.0, feet_z), map);
        ASSERT_TRUE(p.has_value());
        double const cap = toMillimetersF64(maxSkiFootLift(t));
        double const need = skiDiscRequiredLiftMm(*p, map);
        ASSERT_GT(need, 0.0);
        SkiDishPose const r = skiDiscGroundFit(*p, map, cap);
        double const lift = std::min(need, cap);
        expectNearVec(topOf(r), topOf(*p) + Vec3d{0.0, 0.0, lift});
        EXPECT_DOUBLE_EQ(r.height_mm, skiDiscOverGround(raised(*p, lift), map).height_mm);
        EXPECT_LE(r.height_mm, p->height_mm);
        EXPECT_GT(r.bottom_mm.z, k_slab_top_mm);
        // A flat slab top: the radii stay.
        EXPECT_DOUBLE_EQ(r.long_radius_mm, p->long_radius_mm);
        EXPECT_DOUBLE_EQ(r.short_radius_mm, p->short_radius_mm);
    }
}

TEST(SkiDishStackedTest, WithinTheToleranceAboveTheUpperFloorTheDishTiltsAndBeyondItLiesLevel) {
    GameMap const map = tiltedSlabOverFlatFloor();
    double const tol = k_ski_dish_ground_tolerance_mm;
    ASSERT_EQ(tol, std::round(tol)) << "feet are whole millimetres";
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        std::optional<SkiDishPose> const inside =
            dishOf(stackedSkier(t, 0.0, 0.0, k_slab_top_mm + tol - 1.0), map);
        ASSERT_TRUE(inside.has_value());
        EXPECT_GT(std::abs(inside->up.x), 0.01);
        std::optional<SkiDishPose> const outside =
            dishOf(stackedSkier(t, 0.0, 0.0, k_slab_top_mm + tol + 1.0), map);
        ASSERT_TRUE(outside.has_value());
        expectNearVec(outside->up, Vec3d{0.0, 0.0, 1.0});
        double const cap = toMillimetersF64(maxSkiFootLift(t));
        expectSamePose(skiDiscGroundFit(*outside, map, cap), *outside);
    }
}

TEST(SkiDishStackedTest, BeyondTheToleranceOverTheSlabTheFitIgnoresLayerZeroBelow) {
    // The same feet over a flat slab whose layer 0 is level or a deep trough: unchanged both ways.
    GameMap const level = flatSlabWithShaft();
    GameMap const troughed = [] {
        GameMap m = flatSlabWithShaft();
        m.layers[0] = map_fixtures_detail::buildLayer(
            9, 9, 2000.0, [](double x, double) { return 2000.0 - 0.25 * std::abs(x); });
        buildRegionIndex(&m);
        return m;
    }();
    double const tol = k_ski_dish_ground_tolerance_mm;
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        Skier const s = stackedSkier(t, k_off_shaft_x_mm, 0.0, k_slab_top_mm + tol + 1.0);
        double const cap = toMillimetersF64(maxSkiFootLift(t));
        for (GameMap const* map : {&level, &troughed}) {
            std::optional<SkiDishPose> const p = dishOf(s, *map);
            ASSERT_TRUE(p.has_value());
            expectNearVec(p->up, Vec3d{0.0, 0.0, 1.0});
            expectSamePose(skiDiscGroundFit(*p, *map, cap), *p);
        }
    }
}

/// \brief flatSlabWithShaft without its shaft, with the slab top (`dip_in_top`) or layer 0 (not)
///   rising 0.3 mm per mm away from x = 0: a trough along y under a lens at the origin.
GameMap slabWithTrough(bool dip_in_top) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    auto const trough = [](double x) { return 0.3 * std::abs(x); };
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [&](double x, double) { return dip_in_top ? 0.0 : trough(x); }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 3000.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [&](double x, double) {
        return k_slab_top_mm + (dip_in_top ? trough(x) : 0.0);
    }));
    buildRegionIndex(&map);
    return map;
}

TEST(SkiDishStackedTest, ADipInTheSlabTopAsksForALiftAndADipOnlyInLayerZeroDoesNot) {
    GameMap const dipped = slabWithTrough(true);
    GameMap const flat_top = slabWithTrough(false);
    double const feet_z = k_slab_top_mm + layerMm();
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        Skier const s = stackedSkier(t, 0.0, 0.0, feet_z, Vec3<double>{1.0, 0.0, 0.0});
        std::optional<SkiDishPose> const over_dip = dishOf(s, dipped);
        std::optional<SkiDishPose> const over_flat = dishOf(s, flat_top);
        ASSERT_TRUE(over_dip.has_value());
        ASSERT_TRUE(over_flat.has_value());
        EXPECT_GT(skiDiscRequiredLiftMm(*over_dip, dipped), 0.0);
        EXPECT_EQ(skiDiscRequiredLiftMm(*over_flat, flat_top), 0.0);
    }
}

TEST(SkiDishStackedTest, ALensHalfOverAShaftEdgeNeitherLiftsNorShrinksForTheShaft) {
    GameMap const map = flatSlabWithShaft();
    double const shaft_radius = 3000.0;
    double const feet_z = k_slab_top_mm + layerMm();
    for (suit::SuitType const t : k_suits) {
        SCOPED_TRACE(suit::name(t));
        // Directional along x, centred just outside the rim: the -x half hangs over the shaft.
        Skier const s =
            stackedSkier(t, shaft_radius + 100.0, 0.0, feet_z, Vec3<double>{1.0, 0.0, 0.0});
        std::optional<SkiDishPose> const p = dishOf(s, map);
        ASSERT_TRUE(p.has_value());
        ASSERT_LT(topOf(*p).x - p->long_radius_mm, shaft_radius - 100.0)
            << "the lens should reach over the shaft";
        EXPECT_EQ(skiDiscRequiredLiftMm(*p, map), 0.0);
        double const cap = toMillimetersF64(maxSkiFootLift(t));
        SkiDishPose const r = skiDiscGroundFit(*p, map, cap);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, p->long_radius_mm);
        EXPECT_DOUBLE_EQ(r.short_radius_mm, p->short_radius_mm);
        expectNearVec(topOf(r), topOf(*p));
    }
}

// Smoke: the renderer's entry point on the upper floor of a stacked map.
TEST(SkiDishStackedTest, ResolveSkiDishOnTheUpperFloorLiesOnTheSlabForEverySuit) {
    GameMap const map = flatSlabWithShaft();
    for (double const feet_z : {k_slab_top_mm + layerMm(), k_slab_top_mm + layerMm() / 2.0}) {
        Vec3d const n = unitNormalOf(floorOf(map, k_off_shaft_x_mm, 0.0, feet_z));
        for (suit::SuitType const t : k_suits) {
            SCOPED_TRACE(::testing::Message() << suit::name(t) << " feet " << feet_z);
            Skier const s = stackedSkier(t, k_off_shaft_x_mm, 0.0, feet_z);
            ASSERT_FALSE(s.live.body.ski_locked);
            SkiDishHold hold;
            std::optional<SkiDishDraw> const d = resolveOf(hold, s, map, at(k_t0));
            ASSERT_TRUE(d.has_value());
            expectNearVec(d->pose.up, n);
            EXPECT_GT(d->pose.bottom_mm.z, k_slab_top_mm);
        }
    }
}

// -- a map without layers: no floor anywhere ------------------------------------

TEST(SkiDishNoFloorTest, UpIsWorldUpWithoutAFloor) {
    GameMap const map;
    for (std::int64_t const feet : {std::int64_t{0}, std::int64_t{100}, std::int64_t{-100}}) {
        std::optional<SkiDishPose> const p =
            dishOf(skier(suit::SuitType::k_medium, Vec3<double>{1.0, 0.0, 0.0}, feet), map);
        ASSERT_TRUE(p.has_value());
        EXPECT_NEAR(p->up.x, 0.0, 1e-9) << "feet " << feet;
        EXPECT_NEAR(p->up.y, 0.0, 1e-9) << "feet " << feet;
        EXPECT_NEAR(p->up.z, 1.0, 1e-9) << "feet " << feet;
        expectNearVec(topOf(*p), Vec3d{0.0, 0.0, static_cast<double>(feet)});
    }
}

TEST(SkiDishNoFloorTest, OverGroundReturnsThePoseUnchanged) {
    GameMap const map;
    for (double const feet : {0.0, toMillimetersF64(k_ski_layer)}) {
        SkiDishPose const p = lensAt(map, feet);
        SkiDishPose const r = skiDiscOverGround(p, map);
        expectNearVec(r.bottom_mm, p.bottom_mm);
        expectNearVec(r.up, p.up);
        expectNearVec(r.long_axis, p.long_axis);
        EXPECT_DOUBLE_EQ(r.height_mm, p.height_mm);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
        EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm);
    }
}

TEST(SkiDishNoFloorTest, NoSampleAddsALift) {
    GameMap const map;
    for (double const feet : {0.0, -500.0, toMillimetersF64(k_ski_layer)}) {
        EXPECT_EQ(skiDiscRequiredLiftMm(lensAt(map, feet), map), 0.0) << "feet " << feet;
    }
}

TEST(SkiDishNoFloorTest, TheGroundFitFallsBackToThePose) {
    GameMap const map;
    for (double const max_lift : {0.0, 500.0}) {
        SkiDishPose const p = lensAt(map, 0.0);
        SkiDishPose const r = skiDiscGroundFit(p, map, max_lift);
        expectNearVec(r.bottom_mm, p.bottom_mm);
        expectNearVec(r.up, p.up);
        expectNearVec(r.long_axis, p.long_axis);
        EXPECT_DOUBLE_EQ(r.height_mm, p.height_mm);
        EXPECT_DOUBLE_EQ(r.long_radius_mm, p.long_radius_mm);
        EXPECT_DOUBLE_EQ(r.short_radius_mm, p.short_radius_mm);
    }
}

}  // namespace
}  // namespace unbound::render
