#pragma once

#include <cmath>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"

// What a round demands of a body it hits without bouncing, shared by the simulation kernel
// (projectile.cpp's projectileImpactDamage) and the time-to-kill model (weapon_ttk.hpp's
// directHit).
namespace unbound {
inline namespace game {

/// \brief Hitpoints a non-bouncing direct hit by a round of `w` demands at `relative_speed`, before
///   any suit reduction.
/// \pre `w` is a valid `weapon::WeaponType`; `relative_speed >= 0`.
/// \detail A row with `firing.hit_impulse > 0` and `launch_speed > 0` is penetrating:
///   `llround(penetratingHitpoints(hit_impulse * relative_speed / launch_speed))`. Every other row
///   is blunt: `llround(bluntHitpoints(body mass * relative_speed))`, the body being
///   `weapon::describe(weapon::projectile(w))`. 0 at `relative_speed == 0`, and 0 for a row whose
///   body has no mass. There is no minimum. Non-decreasing in `relative_speed`. Pure.
/// \todo ISSUE 26-11-03-02 Decide: shuriken L one-shots a fresh light at almost any closing speed
[[nodiscard]] inline std::int32_t directImpactHitpoints(weapon::WeaponType w,
                                                        Speed relative_speed) {
    weapon::WeaponDescription const& description = weapon::describe(w);
    double const launch_mm_s =
        static_cast<double>(description.launch_speed.numerical_value_in(mm / s));
    bool const penetrating = description.firing.hit_impulse > MomentumF64{} && launch_mm_s > 0.0;
    double const hitpoints =
        penetrating
            ? penetratingHitpoints(description.firing.hit_impulse *
                                   (relative_speed.numerical_value_in(mm / s) / launch_mm_s))
            : bluntHitpoints(
                  MomentumF64{weapon::describe(weapon::projectile(w)).mass * relative_speed});
    return static_cast<std::int32_t>(std::llround(hitpoints));
}

}  // namespace game
}  // namespace unbound
