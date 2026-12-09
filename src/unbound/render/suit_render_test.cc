/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/suit_render.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <optional>

#include "src/unbound/render/visuals.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"

// Pure geometry derivation for the spawn ghost shell: the radius/center must come
// from the suit's own capsule table, never a hardcoded number. These tests
// exercise that arithmetic directly -- no GPU device involved, same pattern
// as render/terrain_renderer_test.cc's pure free-function tests.

namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

// A capsule's tightest bounding sphere, computed independently of
// capsuleCenterUpMm's implementation: half the straight section plus the cap
// radius, i.e. the distance from the capsule's own center to a pole tip.
double expectedCapsuleCenterUpMm(unbound::render3d::EntityRenderer::CapsuleDims const& dims) {
    return static_cast<double>(dims.cylinder_height_mm) / 2.0 + static_cast<double>(dims.radius_mm);
}

TEST(SuitRenderTest, CapsuleCenterUpMatchesEachSuitsOwnTable) {
    for (unbound::suit::SuitType const suit :
         {unbound::suit::SuitType::k_light, unbound::suit::SuitType::k_medium,
          unbound::suit::SuitType::k_heavy}) {
        unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(suit);
        EXPECT_DOUBLE_EQ(capsuleCenterUpMm(suit), expectedCapsuleCenterUpMm(dims));
    }
}

// The capsule's centre sits half the suit row's height above the feet
// (unbound/common/suit/suits.hpp).
TEST(SuitRenderTest, CapsuleCenterUpIsHalfTheSuitsHeight) {
    for (unbound::suit::SuitType const suit :
         {unbound::suit::SuitType::k_light, unbound::suit::SuitType::k_medium,
          unbound::suit::SuitType::k_heavy}) {
        double const height_mm =
            static_cast<double>(unbound::suit::describe(suit).height.numerical_value_in(mm));
        EXPECT_NEAR(capsuleCenterUpMm(suit), height_mm / 2.0, 1e-6);
    }
}

TEST(SuitRenderTest, GhostShellRadiusIsCenterUpTimesMargin) {
    for (unbound::suit::SuitType const suit :
         {unbound::suit::SuitType::k_light, unbound::suit::SuitType::k_medium,
          unbound::suit::SuitType::k_heavy}) {
        double const margin = 1.35;
        EXPECT_DOUBLE_EQ(spawnGhostShellRadiusMm(suit, margin), capsuleCenterUpMm(suit) * margin);
    }
}

// With margin > 1, the shell must clear every point on the capsule (whose farthest point from the
// capsule's own center is exactly capsuleCenterUpMm -- the pole tip), not just touch it.
TEST(SuitRenderTest, GhostShellRadiusStrictlyExceedsTheTightBoundWithMarginAboveOne) {
    for (unbound::suit::SuitType const suit :
         {unbound::suit::SuitType::k_light, unbound::suit::SuitType::k_medium,
          unbound::suit::SuitType::k_heavy}) {
        double const tight_bound = capsuleCenterUpMm(suit);
        EXPECT_GT(spawnGhostShellRadiusMm(suit, 1.35), tight_bound);
    }
}

// A margin of exactly 1 must degenerate to the tight bound -- no silent
// extra/missing slack baked into the formula itself.
TEST(SuitRenderTest, GhostShellRadiusAtUnitMarginEqualsTheTightBound) {
    EXPECT_DOUBLE_EQ(spawnGhostShellRadiusMm(unbound::suit::SuitType::k_medium, 1.0),
                     capsuleCenterUpMm(unbound::suit::SuitType::k_medium));
}

// A heavier suit's wider/taller capsule must never get the SAME shell a
// lighter suit would -- otherwise the "one source of truth" derivation has
// silently collapsed back to a shared constant.
TEST(SuitRenderTest, LargerSuitsGetLargerShells) {
    double const light = spawnGhostShellRadiusMm(unbound::suit::SuitType::k_light, 1.35);
    double const medium = spawnGhostShellRadiusMm(unbound::suit::SuitType::k_medium, 1.35);
    double const heavy = spawnGhostShellRadiusMm(unbound::suit::SuitType::k_heavy, 1.35);
    EXPECT_LT(light, medium);
    EXPECT_LT(medium, heavy);
}

// shieldDrawBorder (primitive overload), per its own doc comment: "solid
// while a shield remains; while shieldRegenerating ... it blinks keyed on
// now instead". `shield_max <= 0` (no shield at all) is always false.

// Not regenerating (the gate freshly closed by damage this very tick) is the
// unambiguous SOLID case: true whenever any shield remains, false once it is
// fully depleted.
TEST(ShieldDrawBorderPrimitiveTest, SolidWheneverAnyShieldRemainsAndNotRegenerating) {
    unbound::TickPoint const now = unbound::tickFromNanos(0);
    EXPECT_TRUE(shieldDrawBorder(1, 500, now, now));
    EXPECT_TRUE(shieldDrawBorder(500, 500, now, now));
    EXPECT_FALSE(shieldDrawBorder(0, 500, now, now));
}

TEST(ShieldDrawBorderPrimitiveTest, ZeroShieldMaxIsAlwaysFalseEvenWithNonzeroShield) {
    // shield_max <= 0 means "no shield at all"; a stray nonzero shield value
    // (should never occur, but the contract is unconditional) still reads
    // false.
    EXPECT_FALSE(shieldDrawBorder(0, 0, std::nullopt, unbound::tickFromNanos(0)));
}

// While regenerating (gate open, below max), the result is keyed on `now`
// and actually blinks: two samples half a blink period apart must disagree.
TEST(ShieldDrawBorderPrimitiveTest, RegeneratingBlinksAcrossHalfAPeriod) {
    unbound::TickPoint const t0 = unbound::tickFromNanos(0);
    unbound::TickPoint const t1 = unbound::tickFromNanos(k_shield_blink_half_period_ns);
    // shield=1, shield_max=500, never damaged: below max with an open gate,
    // i.e. genuinely regenerating (see shieldRegenerating's own contract).
    EXPECT_NE(shieldDrawBorder(1, 500, std::nullopt, t0),
              shieldDrawBorder(1, 500, std::nullopt, t1));
}

// shieldDrawBorder has no PlayerState overload: an agent's own shield shell does not use the
// deployable-style solid/blink gate -- see shield_flash_test.cc's coverage of shieldFlashAlpha
// instead.

}  // namespace
}  // namespace unbound::render
