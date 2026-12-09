/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/weapon/projectile_palette.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "unbound/common/color.hpp"
#include "unbound/common/weapon/payloads.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"

// Test contract:
//   - payloadColor: every payload is its row's colour or opaque white; the payloads the arm
//     throwables carry (weapon::isArmThrowable rows) are distinct from each other;
//     payloadColor(k_shock) == k_shock_color.
//   - projectileDisplayColor: grenade kind x each payload -> payloadColor; every other kind x any
//     payload -> projectileColor(kind).
//   - Rail vs mortar: rail's relative luminance exceeds mortar's by at least 0.1, and
//     projectileColor(weapon::ProjectileType::k_rail_slug) != k_shock_color. RGB literals
//     themselves are never pinned.
namespace unbound {
namespace {

// --- payloadColor -------------------------------------------------------------

TEST(PayloadColorTest, ArmThrowablePayloadsAreDistinctFromEachOther) {
    std::vector<weapon::PayloadType> payloads;
    for (std::uint8_t byte = 0; byte < toUnderlying(weapon::WeaponType::k_count); ++byte) {
        auto const w = static_cast<weapon::WeaponType>(byte);
        if (!weapon::isArmThrowable(w)) continue;
        weapon::PayloadType const p = weapon::payload(w);
        if (std::ranges::find(payloads, p) == payloads.end()) payloads.push_back(p);
    }
    ASSERT_GE(payloads.size(), 2U);
    for (std::size_t i = 0; i < payloads.size(); ++i) {
        for (std::size_t j = i + 1; j < payloads.size(); ++j) {
            EXPECT_NE(payloadColor(payloads[i]), payloadColor(payloads[j]))
                << "payloads " << static_cast<int>(toUnderlying(payloads[i])) << " and "
                << static_cast<int>(toUnderlying(payloads[j]));
        }
    }
}

TEST(PayloadColorTest, PayloadWithoutColorIsWhite) {
    EXPECT_EQ(payloadColor(weapon::PayloadType::k_none), (Color{255, 255, 255, 255}));
}

TEST(PayloadColorTest, ShockPayloadEqualsTheSharedShockColor) {
    EXPECT_EQ(payloadColor(weapon::PayloadType::k_shock), k_shock_color);
}

TEST(PayloadColorTest, EveryPayloadIsItsRowsColourOrWhite) {
    for (std::uint8_t byte = 0; byte < toUnderlying(weapon::PayloadType::k_count); ++byte) {
        auto const payload = static_cast<weapon::PayloadType>(byte);
        std::optional<Color> const row = weapon::describe(payload).color;
        EXPECT_EQ(payloadColor(payload), row.value_or(Color{255, 255, 255, 255}))
            << "payload " << static_cast<int>(byte);
    }
}

// --- projectileColor ----------------------------------------------------------

TEST(ProjectileKindColorTest, EveryKindIsItsRowsColourOrWhite) {
    for (std::uint8_t byte = 0; byte < toUnderlying(weapon::ProjectileType::k_count); ++byte) {
        auto const kind = static_cast<weapon::ProjectileType>(byte);
        std::optional<Color> const row = weapon::describe(kind).color;
        EXPECT_EQ(projectileColor(kind), row.value_or(Color{255, 255, 255, 255}))
            << "kind " << static_cast<int>(byte);
    }
}

TEST(ProjectileKindColorTest, KindsWithoutAColourOfTheirOwnAreWhite) {
    for (weapon::ProjectileType const kind :
         {weapon::ProjectileType::k_grenade, weapon::ProjectileType::k_mine,
          weapon::ProjectileType::k_flag}) {
        EXPECT_EQ(projectileColor(kind), (Color{255, 255, 255, 255}))
            << "kind " << static_cast<int>(toUnderlying(kind));
    }
}

// --- projectileDisplayColor ----------------------------------------------------

TEST(ProjectileDisplayColorTest, ABodyWithoutColorShowsItsPayloadAColoredBodyIgnoresIt) {
    for (std::uint8_t kind_byte = 0; kind_byte < toUnderlying(weapon::ProjectileType::k_count);
         ++kind_byte) {
        auto const kind = static_cast<weapon::ProjectileType>(kind_byte);
        bool const has_own_colour = weapon::describe(kind).color.has_value();
        for (std::uint8_t payload = 0; payload < toUnderlying(weapon::PayloadType::k_count);
             ++payload) {
            auto const p = static_cast<weapon::PayloadType>(payload);
            Color const expected = has_own_colour ? projectileColor(kind) : payloadColor(p);
            EXPECT_EQ(projectileDisplayColor(kind, p), expected)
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
        relativeLuminance(projectileColor(weapon::ProjectileType::k_rail_slug));
    double const mortar_luminance =
        relativeLuminance(projectileColor(weapon::ProjectileType::k_mortar_shell));
    EXPECT_GE(rail_luminance - mortar_luminance, 0.1);
}

TEST(RailVsMortarTest, RailIsNotTheSharedShockColor) {
    EXPECT_NE(projectileColor(weapon::ProjectileType::k_rail_slug), k_shock_color);
}

}  // namespace
}  // namespace unbound
