/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/weapon.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <string_view>
#include <unordered_set>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound {
namespace {

// --- weapon::describe/weapon::k_weapons: the one catalogue every lookup (and, later,
// the loadout screen) reads. ---

TEST(WeaponTableTest, EveryNameIsUnique) {
    std::unordered_set<std::string_view> names;
    for (weapon::WeaponDescription const& spec : weapon::k_weapons) names.insert(spec.display_name);
    EXPECT_EQ(names.size(), weapon::k_weapons.size());
}
// --- weapon::name/weapon::weaponFromName: the loadouts config domain's
// on-disk representation of a weapon::WeaponType (lowercase snake_case, as opposed
// to weapon::describe(t).display_name's capitalized display text). ---

TEST(WeaponTableTest, WeaponConfigTokenIsExhaustiveLowercaseAndDistinct) {
    std::unordered_set<std::string_view> tokens;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const t = static_cast<weapon::WeaponType>(i);
        std::string_view const token = weapon::name(t);
        EXPECT_FALSE(token.empty()) << "index " << i;
        for (char c : token) {
            EXPECT_TRUE((c >= 'a' && c <= 'z') || c == '_')
                << "token '" << token << "' (index " << i << ") has a non-lowercase-snake char";
        }
        tokens.insert(token);
    }
    EXPECT_EQ(tokens.size(), toUnderlying(weapon::WeaponType::k_count))
        << "every weapon::WeaponType must get its own token";
}

TEST(WeaponTableTest, WeaponConfigTokenOfNoneIsNone) {
    EXPECT_EQ(weapon::name(weapon::WeaponType::k_none), "none");
}

TEST(WeaponTableTest, NonePellersAndDamageAreZero) {
    weapon::WeaponDescription const& none = weapon::describe(weapon::WeaponType::k_none);
    EXPECT_EQ(none.firing.pellets, 0);
    EXPECT_EQ(none.firing.hit_yield, 0.0);
}

TEST(WeaponTableTest, EveryRowButNoneAndTheMeleeSlotWeaponsHasAtLeastOnePellet) {
    for (weapon::WeaponDescription const& spec : weapon::k_weapons) {
        if (spec.type == weapon::WeaponType::k_none || spec.type == weapon::WeaponType::k_sword ||
            spec.type == weapon::WeaponType::k_shock_baton ||
            spec.type == weapon::WeaponType::k_speed_lance ||
            spec.type == weapon::WeaponType::k_buckler ||
            spec.type == weapon::WeaponType::k_grapple ||
            spec.type == weapon::WeaponType::k_protector ||
            spec.type == weapon::WeaponType::k_flag_throw ||
            spec.behavior == weapon::ImpactBehavior::k_placed) {
            continue;
        }
        EXPECT_GE(spec.firing.pellets, 1) << spec.display_name;
    }
}

// Pellets == 0 is the documented marker (weapon::WeaponDescription's own doc
// comment) that this row never spawns a projectile at all -- resolveMeleeHits
// and melee_table.hpp own the melee slot's actual effect instead.
TEST(WeaponTableTest, MeleeRowHasZeroPelletsMarkingItAsNonSpawning) {
    EXPECT_EQ(weapon::describe(weapon::WeaponType::k_sword).firing.pellets, 0);
}

// --- firingPropertiesForWeapon: one-line table reads. ---

TEST(WeaponLookupTest, FiringPropertiesReadTheTable) {
    WeaponFiringProperties const firing = firingPropertiesForWeapon(weapon::WeaponType::k_mortar);
    EXPECT_EQ(firing.fire_cooldown, weapon::describe(weapon::WeaponType::k_mortar).cooldown);
    EXPECT_DOUBLE_EQ(firing.launch_speed_mm_per_second,
                     launchSpeedMmPerSecond(weapon::WeaponType::k_mortar));
}

// --- The arm: a weapon::WeaponType that is never in a slot -- melee
// category (every suit satisfies it) so it needs no slot of its own, throws a
// grenade. Its cooldown/launch-speed are hand-tuned invented numbers and
// deliberately not pinned here, unlike the size-variant rows above. ---

TEST(ArmThrowTest, IdentifiesAsTheArmWeaponTypeAndFiresGrenades) {
    weapon::WeaponDescription const& arm = weapon::describe(weapon::k_default_arm_throw);
    EXPECT_EQ(arm.category, weapon::WeaponCategoryType::k_arm);
    EXPECT_EQ(weapon::projectile(arm.type), weapon::ProjectileType::k_grenade);
    EXPECT_GT(arm.cooldown, 0 * ns);
}

// Backlog: "less force" than the grenade launcher -- a relation on the two
// weapons' own rows, not either one's literal number.
TEST(ArmThrowTest, LaunchSpeedIsSlowerThanTheGrenadeLauncherSItSharesAProjectileWith) {
    EXPECT_LT(launchSpeedMmPerSecond(weapon::k_default_arm_throw),
              launchSpeedMmPerSecond(weapon::WeaponType::k_grenade_launcher_s));
}

}  // namespace
}  // namespace unbound
