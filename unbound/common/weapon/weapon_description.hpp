#pragma once

#include <optional>     // for optional
#include <string_view>  // for string_view

#include "unbound/common/color.hpp"                        // for Color
#include "unbound/common/fundamental_types.hpp"            // for U8, I32
#include "unbound/common/units.hpp"                        // for NanosecondI64, PercentI32, ...
#include "unbound/common/weapon/damage_profile.hpp"        // for DamageProfile
#include "unbound/common/weapon/impact_behavior.hpp"       // for ImpactBehavior
#include "unbound/common/weapon/payload_type.hpp"          // for PayloadType
#include "unbound/common/weapon/projectile_type.hpp"       // for ProjectileType
#include "unbound/common/weapon/weapon_category_type.hpp"  // for WeaponCategoryType
#include "unbound/common/weapon/weapon_type.hpp"           // for WeaponType

namespace unbound {
inline namespace common {
namespace weapon {

/// @brief Lifetime of an object that stays until removed (deployables, mines)
inline constexpr NanosecondI64 k_infinite_lifetime = -1 * ns;

/// @brief Static properties of one \ref WeaponType
/// @details A weapon is one fixed combination of projectile, impact behavior and payload. Data
///          only some weapons have lives in extension tables (\ref Melee, \ref Explosion,
///          \ref Magazine, \ref Fuse), looked up with <tt>extension<Ext>(type)</tt>.
struct WeaponDescription {
    /// @brief How the weapon fires
    struct Firing {
        bool automatic = false;  ///< keeps firing while the trigger is held
        U8 pellets = 1;          ///< projectiles per shot; 0 spawns none (melee, placed items)
        /// @brief Momentum a penetrating direct hit delivers when it strikes at `launch_speed`
        ///        relative to its target; scales linearly with the relative speed. 0 for every
        ///        exploding row except the explosive-tip crossbows (checked in explosion.hpp) and
        ///        for every row that fires nothing: a round of such a row that despawns on an agent
        ///        pushes nothing and deals the blunt damage of its round's mass (`roundMass`,
        ///        round_mass.hpp) and relative speed (directImpactHitpoints in
        ///        game/direct_hit.hpp).
        MomentumF64 hit_impulse = 0.0 * kg * mm / s;
        /// @brief The yield of a direct hit: flat hitpoints one round of this row deals when it
        ///        ends its flight on a target, on top of the push part of the contact (the contact
        ///        rule, unbound/game/contact.hpp). >= 0; > 0 only on rows that launch rounds
        ///        (checked in weapons.hpp). 0 for rows whose rounds only push (discs, grenades,
        ///        the mortar, the ball) and for rows that fire nothing.
        double hit_yield = 0.0;
        DamageProfile profile = DamageProfile::k_none;
    };

    WeaponType type;                ///< key; must equal the entry's index in \ref k_weapons
    std::string_view name;          ///< lowercase snake_case, as spelled in config files
    std::string_view display_name;  ///< what a player reads
    std::string_view family;        ///< name without size suffix (crosshair `family:` selector)
    WeaponCategoryType category;
    ProjectileType projectile;  ///< what flies (\ref ProjectileType::k_none for melee)
    ImpactBehavior behavior;    ///< how it reacts to contact
    PayloadType payload;        ///< what a hit does
    NanosecondI64 cooldown;     ///< between two shots (melee: between two swings)
    MilliMeterPerSecondI32 launch_speed = 0 * mm / s;  ///< 0 when nothing flies
    NanosecondI64 lifetime;  ///< of what the weapon puts into the world; 0 when nothing spawns,
                             ///< \ref k_infinite_lifetime for what stays until removed
    Firing firing{};
    /// @brief The weapon's own colour, used by \ref color(WeaponType) instead of the projectile and
    ///        payload rule; `std::nullopt` (the rule applies) for every row but the sword.
    std::optional<Color> color = std::nullopt;
};

}  // namespace weapon
}  // namespace common
}  // namespace unbound
