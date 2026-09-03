#include "src/unbound/render/suit_render.hpp"

#include <gtest/gtest.h>

#include <cmath>

// Pure geometry derivation for the spawn ghost shell (ISSUES.md "Spawn sphere
// must ENCLOSE the capsule, not sit next to it"): the radius/center must come
// from the suit's own capsule table, never a hardcoded number. These tests
// exercise that arithmetic directly -- no GPU device involved, same pattern
// as render3d/terrain_renderer_test.cc's pure free-function tests.

namespace unbound::render {
namespace {

// A capsule's tightest bounding sphere, computed independently of
// capsuleCenterUpMm's implementation: half the straight section plus the cap
// radius, i.e. the distance from the capsule's own center to a pole tip.
double expectedCapsuleCenterUpMm(unbound::render3d::EntityRenderer::CapsuleDims const& dims) {
    return static_cast<double>(dims.cylinder_height_mm) / 2.0 + static_cast<double>(dims.radius_mm);
}

TEST(SuitRenderTest, CapsuleCenterUpMatchesEachSuitsOwnTable) {
    for (unbound::SuitType const suit :
         {unbound::SuitType::k_light, unbound::SuitType::k_medium, unbound::SuitType::k_heavy}) {
        unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(suit);
        EXPECT_DOUBLE_EQ(capsuleCenterUpMm(suit), expectedCapsuleCenterUpMm(dims));
    }
}

// Regression pin on the suit table's current numbers (physics/suit.hpp): a
// silent table change should be visible here, not just in a wrong-looking
// bubble in the field.
TEST(SuitRenderTest, CapsuleCenterUpKnownValues) {
    EXPECT_DOUBLE_EQ(capsuleCenterUpMm(unbound::SuitType::k_light), 900.0);
    EXPECT_DOUBLE_EQ(capsuleCenterUpMm(unbound::SuitType::k_medium), 1000.0);
    EXPECT_DOUBLE_EQ(capsuleCenterUpMm(unbound::SuitType::k_heavy), 1100.0);
}

TEST(SuitRenderTest, GhostShellRadiusIsCenterUpTimesMargin) {
    for (unbound::SuitType const suit :
         {unbound::SuitType::k_light, unbound::SuitType::k_medium, unbound::SuitType::k_heavy}) {
        double const margin = 1.35;
        EXPECT_DOUBLE_EQ(spawnGhostShellRadiusMm(suit, margin), capsuleCenterUpMm(suit) * margin);
    }
}

// The whole point of the fix: with margin > 1, the shell must clear every
// point on the capsule (whose farthest point from the capsule's own center is
// exactly capsuleCenterUpMm -- the pole tip), not just touch it.
TEST(SuitRenderTest, GhostShellRadiusStrictlyExceedsTheTightBoundWithMarginAboveOne) {
    for (unbound::SuitType const suit :
         {unbound::SuitType::k_light, unbound::SuitType::k_medium, unbound::SuitType::k_heavy}) {
        double const tight_bound = capsuleCenterUpMm(suit);
        EXPECT_GT(spawnGhostShellRadiusMm(suit, 1.35), tight_bound);
    }
}

// A margin of exactly 1 must degenerate to the tight bound -- no silent
// extra/missing slack baked into the formula itself.
TEST(SuitRenderTest, GhostShellRadiusAtUnitMarginEqualsTheTightBound) {
    EXPECT_DOUBLE_EQ(spawnGhostShellRadiusMm(unbound::SuitType::k_medium, 1.0),
                     capsuleCenterUpMm(unbound::SuitType::k_medium));
}

// A heavier suit's wider/taller capsule must never get the SAME shell a
// lighter suit would -- otherwise the "one source of truth" derivation has
// silently collapsed back to a shared constant.
TEST(SuitRenderTest, LargerSuitsGetLargerShells) {
    double const light = spawnGhostShellRadiusMm(unbound::SuitType::k_light, 1.35);
    double const medium = spawnGhostShellRadiusMm(unbound::SuitType::k_medium, 1.35);
    double const heavy = spawnGhostShellRadiusMm(unbound::SuitType::k_heavy, 1.35);
    EXPECT_LT(light, medium);
    EXPECT_LT(medium, heavy);
}

}  // namespace
}  // namespace unbound::render
