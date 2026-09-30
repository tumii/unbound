#include "unbound/common/weapon/projectile_palette.hpp"

#include <gtest/gtest.h>

#include <cstdint>

// PLAN-night2-color-redesign's own Test contract:
//   - payloadHue: the three grenade payloads distinct from each other; no color reads white;
//     payloadHue(k_shock) == k_shock_hue.
//   - projectileDisplayHue: grenade kind x each payload -> payloadHue; every other kind x any
//     payload -> projectileHue(kind).
//   - Rail vs mortar: rail's relative luminance exceeds mortar's by at least 0.1, and
//     projectileHue(weapon::ProjectileType::k_rail_slug) != k_shock_hue. RGB literals themselves
//     are never pinned.
namespace unbound {
namespace {

bool sameHue(ProjectileHue const& a, ProjectileHue const& b) { return a == b; }

// --- payloadHue -------------------------------------------------------------

TEST(PayloadHueTest, GrenadePayloadsAreDistinctFromEachOther) {
    ProjectileHue const explosive = payloadHue(weapon::PayloadType::k_explosive);
    ProjectileHue const impulse = payloadHue(weapon::PayloadType::k_impulse);
    ProjectileHue const shock = payloadHue(weapon::PayloadType::k_shock);
    EXPECT_FALSE(sameHue(explosive, impulse));
    EXPECT_FALSE(sameHue(explosive, shock));
    EXPECT_FALSE(sameHue(impulse, shock));
}

TEST(PayloadHueTest, PayloadWithoutColorIsWhite) {
    EXPECT_TRUE(sameHue(payloadHue(weapon::PayloadType::k_none), ProjectileHue{1.0f, 1.0f, 1.0f}));
}

TEST(PayloadHueTest, ShockPayloadEqualsTheSharedShockHue) {
    EXPECT_TRUE(sameHue(payloadHue(weapon::PayloadType::k_shock), k_shock_hue));
}

// --- projectileDisplayHue ----------------------------------------------------

TEST(ProjectileDisplayHueTest, ABodyWithoutColorShowsItsPayload) {
    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_grenade, weapon::ProjectileType::k_mine}) {
        for (std::uint8_t payload = 0; payload < toUnderlying(weapon::PayloadType::k_count);
             ++payload) {
            auto const p = static_cast<weapon::PayloadType>(payload);
            EXPECT_TRUE(sameHue(projectileDisplayHue(kind, p), payloadHue(p)))
                << "payload " << static_cast<int>(payload);
        }
    }
}

TEST(ProjectileDisplayHueTest, AColoredBodyIgnoresPayload) {
    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_disc, weapon::ProjectileType::k_bolt,
          weapon::ProjectileType::k_mortar_shell, weapon::ProjectileType::k_rail_slug}) {
        for (std::uint8_t payload = 0; payload < toUnderlying(weapon::PayloadType::k_count);
             ++payload) {
            EXPECT_TRUE(
                sameHue(projectileDisplayHue(kind, static_cast<weapon::PayloadType>(payload)),
                        projectileHue(kind)))
                << "payload " << static_cast<int>(payload);
        }
    }
}

// --- Rail vs mortar: relative luminance, not RGB literals --------------------

double relativeLuminance(ProjectileHue const& hue) {
    return 0.2126 * hue.r + 0.7152 * hue.g + 0.0722 * hue.b;
}

TEST(RailVsMortarTest, RailsRelativeLuminanceExceedsMortarsByAtLeastZeroPointOne) {
    double const rail_luminance =
        relativeLuminance(projectileHue(weapon::ProjectileType::k_rail_slug));
    double const mortar_luminance =
        relativeLuminance(projectileHue(weapon::ProjectileType::k_mortar_shell));
    EXPECT_GE(rail_luminance - mortar_luminance, 0.1);
}

TEST(RailVsMortarTest, RailIsNotTheSharedShockHue) {
    EXPECT_FALSE(sameHue(projectileHue(weapon::ProjectileType::k_rail_slug), k_shock_hue));
}

}  // namespace
}  // namespace unbound
