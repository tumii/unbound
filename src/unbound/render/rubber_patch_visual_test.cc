/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/rubber_patch_visual.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/render/glow.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/payloads.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/rubber_patch.hpp"
#include "unbound/state/rubber_patch.hpp"

// The rubber patch look: the rim's blink schedule, the shaders' uniform block and the slice circle.
namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_s = 1'000 * k_ms;

std::int64_t lifetimeNs() { return k_rubber_patch_lifetime_ns.numerical_value_in(ns); }
std::int64_t windowNs() { return k_rubber_blink_window_ns.numerical_value_in(ns); }
// The age at which the blink window opens (L - W).
std::int64_t blinkStartNs() { return lifetimeNs() - windowNs(); }

RubberPatch patchAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm,
                    std::int64_t spawn_ns = 0) {
    RubberPatch p;
    p.center = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
    p.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    p.spawn_tick = tickFromNanos(spawn_ns);
    return p;
}

double radiusMm(RubberPatch const& p) { return rubberPatchRadius(p).numerical_value_in(mm); }
float xMm(RubberPatch const& p) { return static_cast<float>(p.center.x.numerical_value_in(mm)); }
float yMm(RubberPatch const& p) { return static_cast<float>(p.center.y.numerical_value_in(mm)); }
float zMm(RubberPatch const& p) { return static_cast<float>(p.center.z.numerical_value_in(mm)); }

// -- rubberPatchBlink --------------------------------------------------------------------------

TEST(RubberPatchBlinkTest, ZeroBeforeTheSpawn) {
    EXPECT_EQ(rubberPatchBlink(-1), 0.0f);
    EXPECT_EQ(rubberPatchBlink(-k_s), 0.0f);
}

TEST(RubberPatchBlinkTest, SteadyFullBeforeTheBlinkWindow) {
    EXPECT_EQ(rubberPatchBlink(0), 1.0f);
    EXPECT_EQ(rubberPatchBlink(blinkStartNs() / 2), 1.0f);
    EXPECT_EQ(rubberPatchBlink(blinkStartNs() - 1), 1.0f);
}

TEST(RubberPatchBlinkTest, FirstBlinkSecondIsHalfDuringItsFirstOnPhase) {
    EXPECT_EQ(rubberPatchBlink(blinkStartNs()), 0.5f);
    EXPECT_EQ(rubberPatchBlink(blinkStartNs() + 250 * k_ms - 1), 0.5f);
}

TEST(RubberPatchBlinkTest, FirstBlinkSecondIsDarkDuringItsFirstOffPhase) {
    EXPECT_EQ(rubberPatchBlink(blinkStartNs() + 250 * k_ms), 0.0f);
    EXPECT_EQ(rubberPatchBlink(blinkStartNs() + 500 * k_ms - 1), 0.0f);
}

TEST(RubberPatchBlinkTest, EachLaterBlinkSecondStartsOnAtHalfTheBrightness) {
    EXPECT_EQ(rubberPatchBlink(blinkStartNs() + k_s), 0.25f);
    EXPECT_EQ(rubberPatchBlink(blinkStartNs() + 2 * k_s), 0.125f);
}

TEST(RubberPatchBlinkTest, DarkInTheLastNanosecondAndFromTheLifetimeOn) {
    EXPECT_EQ(rubberPatchBlink(lifetimeNs() - 1), 0.0f);
    EXPECT_EQ(rubberPatchBlink(lifetimeNs()), 0.0f);
    EXPECT_EQ(rubberPatchBlink(lifetimeNs() + k_s), 0.0f);
}

TEST(RubberPatchBlinkTest, LastThreeSecondsHoldTwoFourAndEightOnPhasesEachDimmer) {
    std::array<int, 3> const expected_on_phases = {2, 4, 8};
    std::array<float, 3> const expected_level = {0.5f, 0.25f, 0.125f};
    for (std::size_t k = 0; k < 3; ++k) {
        int on_phases = 0;
        bool was_on = false;
        for (std::int64_t t = 0; t < k_s; t += k_ms) {
            float const v =
                rubberPatchBlink(blinkStartNs() + static_cast<std::int64_t>(k) * k_s + t);
            bool const on = v != 0.0f;
            if (on) EXPECT_EQ(v, expected_level[k]) << "second " << k << " t " << t;
            if (on && !was_on) ++on_phases;
            was_on = on;
        }
        EXPECT_EQ(on_phases, expected_on_phases[k]) << "second " << k;
    }
}

// -- makeRubberPatchFragUniforms ---------------------------------------------------------------

void expectEntryZero(RubberPatchFragUniforms const& u, std::size_t i) {
    for (std::size_t c = 0; c < 4; ++c) {
        EXPECT_EQ(u.center_radius[i][c], 0.0f) << i;
        EXPECT_EQ(u.rim[i][c], 0.0f) << i;
    }
}

void expectParamsAndColor(RubberPatchFragUniforms const& u) {
    EXPECT_FLOAT_EQ(u.params[1], static_cast<float>(k_rubber_rim_width_mm));
    EXPECT_FLOAT_EQ(u.params[2], k_rubber_fill_strength);
    EXPECT_EQ(u.params[3], 0.0f);
    std::optional<Color> const c = weapon::describe(weapon::PayloadType::k_rubber).color;
    ASSERT_TRUE(c.has_value());
    EXPECT_FLOAT_EQ(u.color[0], static_cast<float>(c->r) / 255.0f);
    EXPECT_FLOAT_EQ(u.color[1], static_cast<float>(c->g) / 255.0f);
    EXPECT_FLOAT_EQ(u.color[2], static_cast<float>(c->b) / 255.0f);
    EXPECT_FLOAT_EQ(u.color[3], 1.0f);
}

TEST(MakeRubberPatchFragUniformsTest, NoPatchesPacksCountZeroWithParamsAndColor) {
    RubberPatchFragUniforms const u = makeRubberPatchFragUniforms({}, Vec3d{}, 0, false);
    EXPECT_EQ(u.params[0], 0.0f);
    expectParamsAndColor(u);
    for (std::size_t i = 0; i < k_max_drawn_rubber_patches; ++i) expectEntryZero(u, i);
}

TEST(MakeRubberPatchFragUniformsTest, OverviewPacksCountZeroWithParamsAndColor) {
    std::vector<RubberPatch> const patches = {patchAt(0, 0, 0), patchAt(1000, 0, 0)};
    RubberPatchFragUniforms const u = makeRubberPatchFragUniforms(patches, Vec3d{}, k_s, true);
    EXPECT_EQ(u.params[0], 0.0f);
    expectParamsAndColor(u);
    for (std::size_t i = 0; i < k_max_drawn_rubber_patches; ++i) expectEntryZero(u, i);
}

TEST(MakeRubberPatchFragUniformsTest, ActivePatchesArePackedInInputOrderFromTheirSources) {
    std::int64_t const now = 10 * k_s;
    // Ages: steady, at the blink window's opening, a nanosecond after spawn. The input order is
    // not the distance order from the camera.
    std::vector<RubberPatch> const patches = {
        patchAt(5000, 0, 100, now - k_s),
        patchAt(-2000, 300, 0, now - blinkStartNs()),
        patchAt(0, 7000, -40, now - 1),
    };
    RubberPatchFragUniforms const u = makeRubberPatchFragUniforms(patches, Vec3d{}, now, false);
    EXPECT_EQ(u.params[0], 3.0f);
    expectParamsAndColor(u);
    for (std::size_t i = 0; i < patches.size(); ++i) {
        RubberPatch const& p = patches[i];
        EXPECT_FLOAT_EQ(u.center_radius[i][0], xMm(p)) << i;
        EXPECT_FLOAT_EQ(u.center_radius[i][1], yMm(p)) << i;
        EXPECT_FLOAT_EQ(u.center_radius[i][2], zMm(p)) << i;
        EXPECT_FLOAT_EQ(u.center_radius[i][3], static_cast<float>(radiusMm(p))) << i;
        std::int64_t const age = now - toNanos(p.spawn_tick);
        EXPECT_FLOAT_EQ(u.rim[i][0], glowPeak(k_glow_rubber_rim) * rubberPatchBlink(age)) << i;
        EXPECT_EQ(u.rim[i][1], 0.0f);
        EXPECT_EQ(u.rim[i][2], 0.0f);
        EXPECT_EQ(u.rim[i][3], 0.0f);
    }
    for (std::size_t i = patches.size(); i < k_max_drawn_rubber_patches; ++i) expectEntryZero(u, i);
}

TEST(MakeRubberPatchFragUniformsTest, PatchesNotYetSpawnedOrExpiredAreLeftOut) {
    std::int64_t const now = 10 * k_s;
    std::vector<RubberPatch> const patches = {
        patchAt(1, 0, 0, now + 1),                 // negative age
        patchAt(2, 0, 0, now - lifetimeNs()),      // age == L
        patchAt(3, 0, 0, now),                     // age 0: kept
        patchAt(4, 0, 0, now - lifetimeNs() - 1),  // age > L
        patchAt(5, 0, 0, now - lifetimeNs() + 1),  // age L - 1: kept
    };
    RubberPatchFragUniforms const u = makeRubberPatchFragUniforms(patches, Vec3d{}, now, false);
    ASSERT_EQ(u.params[0], 2.0f);
    EXPECT_FLOAT_EQ(u.center_radius[0][0], 3.0f);
    EXPECT_FLOAT_EQ(u.center_radius[1][0], 5.0f);
    expectEntryZero(u, 2);
}

TEST(MakeRubberPatchFragUniformsTest, BeyondTheCapKeepsTheNearestToTheCameraNearestFirst) {
    std::int64_t const now = k_s;
    std::size_t const n = k_max_drawn_rubber_patches + 4;
    std::vector<RubberPatch> patches;
    // Patch i sits (n - i) m from the camera: the input is farthest first.
    for (std::size_t i = 0; i < n; ++i) {
        auto const x = 100'000 - 1'000 * static_cast<std::int64_t>(n - i);
        patches.push_back(patchAt(x, 0, 0));
    }
    // An expired patch right at the camera never takes a slot.
    patches.push_back(patchAt(100'000, 0, 0, now - lifetimeNs()));
    RubberPatchFragUniforms const u =
        makeRubberPatchFragUniforms(patches, Vec3d{100'000.0, 0.0, 0.0}, now, false);
    ASSERT_EQ(u.params[0], static_cast<float>(k_max_drawn_rubber_patches));
    for (std::size_t j = 0; j < k_max_drawn_rubber_patches; ++j) {
        EXPECT_FLOAT_EQ(u.center_radius[j][0], xMm(patches[n - 1 - j])) << j;
    }
}

TEST(MakeRubberPatchFragUniformsTest, EqualDistancesBeyondTheCapKeepTheEarlierPatchesInOrder) {
    std::int64_t const now = k_s;
    // Distinct integer points all exactly 5 m from the origin camera.
    std::vector<RubberPatch> patches;
    for (std::int64_t const sa : {1, -1}) {
        for (std::int64_t const sb : {1, -1}) {
            patches.push_back(patchAt(sa * 3000, sb * 4000, 0));
            patches.push_back(patchAt(sa * 4000, sb * 3000, 0));
            patches.push_back(patchAt(sa * 3000, 0, sb * 4000));
            patches.push_back(patchAt(0, sa * 4000, sb * 3000));
            patches.push_back(patchAt(sa * 4000, 0, sb * 3000));
        }
    }
    ASSERT_GT(patches.size(), k_max_drawn_rubber_patches);
    RubberPatchFragUniforms const u = makeRubberPatchFragUniforms(patches, Vec3d{}, now, false);
    ASSERT_EQ(u.params[0], static_cast<float>(k_max_drawn_rubber_patches));
    for (std::size_t j = 0; j < k_max_drawn_rubber_patches; ++j) {
        EXPECT_FLOAT_EQ(u.center_radius[j][0], xMm(patches[j])) << j;
        EXPECT_FLOAT_EQ(u.center_radius[j][1], yMm(patches[j])) << j;
        EXPECT_FLOAT_EQ(u.center_radius[j][2], zMm(patches[j])) << j;
    }
}

// -- rubberPatchSliceCircle --------------------------------------------------------------------

TEST(RubberPatchSliceCircleTest, CentreOnThePlaneGivesTheFullRadius) {
    Slice const slice{Vec3d{100.0, 200.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    RubberPatch const p = patchAt(2100, 200, 750);
    std::optional<RubberSliceCircle> const c = rubberPatchSliceCircle(p, slice);
    ASSERT_TRUE(c.has_value());
    EXPECT_DOUBLE_EQ(c->radius_mm, radiusMm(p));
    EXPECT_DOUBLE_EQ(c->along_mm, 2000.0);
    EXPECT_DOUBLE_EQ(c->z_mm, 750.0);
}

TEST(RubberPatchSliceCircleTest, AlongIsSignedBehindTheOrigin) {
    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    std::optional<RubberSliceCircle> const c = rubberPatchSliceCircle(patchAt(0, -3000, 0), slice);
    ASSERT_TRUE(c.has_value());
    EXPECT_DOUBLE_EQ(c->along_mm, -3000.0);
}

TEST(RubberPatchSliceCircleTest, HalfTheRadiusOffThePlaneGivesTheChord) {
    double const r = radiusMm(patchAt(0, 0, 0));
    auto const h = static_cast<std::int64_t>(std::llround(r / 2.0));
    double const hd = static_cast<double>(h);
    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    std::optional<RubberSliceCircle> const c = rubberPatchSliceCircle(patchAt(400, h, 0), slice);
    ASSERT_TRUE(c.has_value());
    EXPECT_NEAR(c->radius_mm, std::sqrt(r * r - hd * hd), 1e-9);
    EXPECT_NEAR(c->radius_mm, r * std::sqrt(3.0) / 2.0, 1.0);  // h is R/2 rounded to whole mm
    EXPECT_DOUBLE_EQ(c->along_mm, 400.0);
}

TEST(RubberPatchSliceCircleTest, ARadiusOrMoreOffThePlaneMisses) {
    double const r = radiusMm(patchAt(0, 0, 0));
    Slice const slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    auto const at_r = static_cast<std::int64_t>(std::ceil(r));  // == R when R is whole mm
    EXPECT_FALSE(rubberPatchSliceCircle(patchAt(0, at_r, 0), slice).has_value());
    EXPECT_FALSE(rubberPatchSliceCircle(patchAt(0, -at_r, 0), slice).has_value());
    EXPECT_FALSE(rubberPatchSliceCircle(patchAt(0, at_r + 5000, 0), slice).has_value());
    EXPECT_TRUE(rubberPatchSliceCircle(patchAt(0, at_r - 1, 0), slice).has_value());
}

TEST(RubberPatchSliceCircleTest, ANonUnitDirectionMatchesTheNormalizedOne) {
    RubberPatch const p = patchAt(1500, 900, 300);
    Slice const unit{Vec3d{-200.0, 100.0, 0.0}, Vec3d{0.6, 0.8, 0.0}};
    Slice const scaled{Vec3d{-200.0, 100.0, 0.0}, Vec3d{3.0, 4.0, 7.0}};
    std::optional<RubberSliceCircle> const a = rubberPatchSliceCircle(p, unit);
    std::optional<RubberSliceCircle> const b = rubberPatchSliceCircle(p, scaled);
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    EXPECT_NEAR(a->along_mm, b->along_mm, 1e-9);
    EXPECT_NEAR(a->z_mm, b->z_mm, 1e-9);
    EXPECT_NEAR(a->radius_mm, b->radius_mm, 1e-9);
}

}  // namespace
}  // namespace unbound::render
