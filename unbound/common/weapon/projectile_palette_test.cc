#include "unbound/common/weapon/projectile_palette.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "unbound/common/color.hpp"
#include "unbound/common/weapon/payloads.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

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

bool sameHue(Color const& a, Color const& b) { return a == b; }

// --- payloadHue -------------------------------------------------------------

TEST(PayloadHueTest, GrenadePayloadsAreDistinctFromEachOther) {
    Color const explosive = payloadHue(weapon::PayloadType::k_explosive);
    Color const impulse = payloadHue(weapon::PayloadType::k_impulse);
    Color const shock = payloadHue(weapon::PayloadType::k_shock);
    EXPECT_FALSE(sameHue(explosive, impulse));
    EXPECT_FALSE(sameHue(explosive, shock));
    EXPECT_FALSE(sameHue(impulse, shock));
}

TEST(PayloadHueTest, PayloadWithoutColorIsWhite) {
    EXPECT_TRUE(sameHue(payloadHue(weapon::PayloadType::k_none), Color{255, 255, 255, 255}));
}

TEST(PayloadHueTest, ShockPayloadEqualsTheSharedShockHue) {
    EXPECT_TRUE(sameHue(payloadHue(weapon::PayloadType::k_shock), k_shock_hue));
}

// --- projectileDisplayHue ----------------------------------------------------

TEST(PayloadHueTest, EveryPayloadIsItsRowsColourOrWhite) {
    for (std::uint8_t byte = 0; byte < toUnderlying(weapon::PayloadType::k_count); ++byte) {
        auto const payload = static_cast<weapon::PayloadType>(byte);
        std::optional<Color> const row = weapon::describe(payload).color;
        EXPECT_EQ(payloadHue(payload), row.value_or(Color{255, 255, 255, 255}))
            << "payload " << static_cast<int>(byte);
    }
}

// --- projectileHue / weaponHue ------------------------------------------------

TEST(ProjectileHueTest, EveryKindIsItsRowsColourOrWhite) {
    for (std::uint8_t byte = 0; byte < toUnderlying(weapon::ProjectileType::k_count); ++byte) {
        auto const kind = static_cast<weapon::ProjectileType>(byte);
        std::optional<Color> const row = weapon::describe(kind).color;
        EXPECT_EQ(projectileHue(kind), row.value_or(Color{255, 255, 255, 255}))
            << "kind " << static_cast<int>(byte);
    }
}

TEST(ProjectileHueTest, KindsWithoutAColourOfTheirOwnAreWhite) {
    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_grenade, weapon::ProjectileType::k_mine,
          weapon::ProjectileType::k_flag}) {
        EXPECT_EQ(projectileHue(kind), (Color{255, 255, 255, 255}))
            << "kind " << static_cast<int>(toUnderlying(kind));
    }
}

TEST(WeaponHueTest, EveryWeaponIsWeaponColor) {
    for (std::uint8_t byte = 0; byte < toUnderlying(weapon::WeaponType::k_count); ++byte) {
        auto const w = static_cast<weapon::WeaponType>(byte);
        EXPECT_EQ(weaponHue(w), weapon::color(w)) << "weapon " << static_cast<int>(byte);
    }
}

// --- projectileDisplayHue ----------------------------------------------------

TEST(ProjectileDisplayHueTest, ABodyWithoutColorShowsItsPayloadAColoredBodyIgnoresIt) {
    for (std::uint8_t kind_byte = 0; kind_byte < toUnderlying(weapon::ProjectileType::k_count);
         ++kind_byte) {
        auto const kind = static_cast<weapon::ProjectileType>(kind_byte);
        bool const has_own_colour = weapon::describe(kind).color.has_value();
        for (std::uint8_t payload = 0; payload < toUnderlying(weapon::PayloadType::k_count);
             ++payload) {
            auto const p = static_cast<weapon::PayloadType>(payload);
            Color const expected = has_own_colour ? projectileHue(kind) : payloadHue(p);
            EXPECT_EQ(projectileDisplayHue(kind, p), expected)
                << "kind " << static_cast<int>(kind_byte) << " payload "
                << static_cast<int>(payload);
        }
    }
}

// --- Rail vs mortar: relative luminance, not RGB literals --------------------

double relativeLuminance(Color const& color) {
    ColorF32 const hue = toFloat(color);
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
