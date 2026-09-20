#include "src/unbound/world/projectile_palette.hpp"

#include <gtest/gtest.h>

#include <cstdint>

// PLAN-night2-color-redesign's own Test contract:
//   - payloadHue: three defined rows distinct from each other; out-of-range byte equals row 0;
//     payloadHue(2) == k_shock_hue.
//   - projectileDisplayHue: grenade kind x each payload -> payloadHue; every other kind x any
//     payload -> projectileHue(kind).
//   - Rail vs mortar: rail's relative luminance exceeds mortar's by at least 0.1, and
//     projectileHue(5) != k_shock_hue. RGB literals themselves are never pinned.
namespace unbound {
namespace {

bool sameHue(ProjectileHue const& a, ProjectileHue const& b) { return a == b; }

// --- payloadHue -------------------------------------------------------------

TEST(PayloadHueTest, ThreeDefinedRowsAreDistinctFromEachOther) {
    ProjectileHue const explosive = payloadHue(0);
    ProjectileHue const kinetic = payloadHue(1);
    ProjectileHue const shock = payloadHue(2);
    EXPECT_FALSE(sameHue(explosive, kinetic));
    EXPECT_FALSE(sameHue(explosive, shock));
    EXPECT_FALSE(sameHue(kinetic, shock));
}

TEST(PayloadHueTest, OutOfRangeByteEqualsRowZero) {
    ProjectileHue const explosive = payloadHue(0);
    EXPECT_TRUE(sameHue(payloadHue(3), explosive));
    EXPECT_TRUE(sameHue(payloadHue(255), explosive));
}

TEST(PayloadHueTest, ShockPayloadEqualsTheSharedShockHue) {
    EXPECT_TRUE(sameHue(payloadHue(2), k_shock_hue));
}

// --- projectileDisplayHue ----------------------------------------------------

TEST(ProjectileDisplayHueTest, GrenadeKindUsesPayloadHueForEveryPayloadByte) {
    for (std::uint8_t payload = 0; payload < 4; ++payload) {
        EXPECT_TRUE(
            sameHue(projectileDisplayHue(k_grenade_kind_byte, payload), payloadHue(payload)))
            << "payload " << static_cast<int>(payload);
    }
}

TEST(ProjectileDisplayHueTest, EveryOtherKindIgnoresPayloadAndUsesProjectileHue) {
    // Every real ProjectileKind byte other than the grenade kind, plus one out-of-range byte --
    // projectileHue itself falls back to the same row (test_ball) for any unrecognized byte, and
    // projectileDisplayHue must forward to it unchanged regardless of payload.
    for (std::uint8_t const kind :
         {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{4}, std::uint8_t{5},
          std::uint8_t{6}, std::uint8_t{7}, std::uint8_t{8}, std::uint8_t{200}}) {
        ProjectileHue const expected = projectileHue(kind);
        for (std::uint8_t payload = 0; payload < 4; ++payload) {
            EXPECT_TRUE(sameHue(projectileDisplayHue(kind, payload), expected))
                << "kind " << static_cast<int>(kind) << " payload " << static_cast<int>(payload);
        }
    }
}

// --- Rail vs mortar: relative luminance, not RGB literals --------------------

double relativeLuminance(ProjectileHue const& hue) {
    return 0.2126 * hue.r + 0.7152 * hue.g + 0.0722 * hue.b;
}

TEST(RailVsMortarTest, RailsRelativeLuminanceExceedsMortarsByAtLeastZeroPointOne) {
    double const rail_luminance = relativeLuminance(projectileHue(5));
    double const mortar_luminance = relativeLuminance(projectileHue(4));
    EXPECT_GE(rail_luminance - mortar_luminance, 0.1);
}

TEST(RailVsMortarTest, RailIsNotTheSharedShockHue) {
    EXPECT_FALSE(sameHue(projectileHue(5), k_shock_hue));
}

}  // namespace
}  // namespace unbound
