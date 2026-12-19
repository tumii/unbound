/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// Where the left hand steadies a hand-held gun: one view-pitch interval per suit and gun,
// computed by `tools/arm_layout` (`search --steady`) against the held-arm model on the suit's own
// holds and pasted here. Compile-time data; nothing checks a collision at run time. The search
// includes the held-arm model's breast check (`HeldArmViolationKind::k_bust`), so the left hand
// lets go where a female support arm would sink into the breasts.
namespace unbound {

/// \brief A closed view-pitch interval in whole degrees, `[min_deg, max_deg]`; empty when
///   `min_deg > max_deg`.
struct SteadyPitchInterval {
    std::int16_t min_deg;
    std::int16_t max_deg;
    constexpr bool operator==(SteadyPitchInterval const&) const = default;
};

/// \brief The empty interval.
inline constexpr SteadyPitchInterval k_no_steady_pitch{.min_deg = 1, .max_deg = 0};

/// \brief One row of `k_steady_pitch_intervals`.
struct SteadyPitchEntry {
    suit::SuitType suit;
    weapon::WeaponType weapon;
    SteadyPitchInterval interval;
};

/// \brief The searched intervals (`search --suit <suit> --steady`): per suit, the guns that suit's
///   own side-arm, small and medium carriers hold; on a side-arm carrier the interval is where the
///   left hand supports the right (`HandHold::k_support`), on small and medium where it steadies
///   the gun. A gun not listed has `k_no_steady_pitch` (held one-handed). An entry holds for every
///   carrier that holds the weapon (`k_side_arm`, `k_small` and `k_medium` alike), so the search
///   clears it on all of them. A non-empty interval contains level aim with
///   `k_steady_release_pitch_band` to spare on each side (`steadyPitchWeight(interval, 0) == 1`).
///   The heavy holds its thin hand-held guns (pistol, shotgun, ball launcher, impaler S, thumper,
///   grenade launcher S) one-handed at every pitch by design: `k_no_steady_pitch`.
inline constexpr std::array<SteadyPitchEntry, 51> k_steady_pitch_intervals{{
    {suit::SuitType::k_light, weapon::WeaponType::k_chaingun_s, {.min_deg = -50, .max_deg = 70}},
    {suit::SuitType::k_light,
     weapon::WeaponType::k_disc_launcher_s,
     {.min_deg = -60, .max_deg = 75}},
    {suit::SuitType::k_light,
     weapon::WeaponType::k_shuriken_launcher_s,
     {.min_deg = -55, .max_deg = 75}},
    {suit::SuitType::k_light, weapon::WeaponType::k_impaler_s, {.min_deg = -40, .max_deg = 40}},
    {suit::SuitType::k_light, weapon::WeaponType::k_imploder_s, {.min_deg = -50, .max_deg = 75}},
    {suit::SuitType::k_light,
     weapon::WeaponType::k_grenade_launcher_s,
     {.min_deg = -50, .max_deg = 70}},
    {suit::SuitType::k_light, weapon::WeaponType::k_pistol, {.min_deg = -40, .max_deg = 80}},
    {suit::SuitType::k_light, weapon::WeaponType::k_revolver, {.min_deg = -70, .max_deg = 80}},
    {suit::SuitType::k_light, weapon::WeaponType::k_shotgun, {.min_deg = -70, .max_deg = 80}},
    {suit::SuitType::k_light, weapon::WeaponType::k_thumper, {.min_deg = -70, .max_deg = 85}},
    {suit::SuitType::k_light, weapon::WeaponType::k_ball_launcher, {.min_deg = -70, .max_deg = 80}},
    {suit::SuitType::k_light, weapon::WeaponType::k_impaler_xs, {.min_deg = -40, .max_deg = 80}},
    {suit::SuitType::k_light, weapon::WeaponType::k_imploder_xs, {.min_deg = -70, .max_deg = 80}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_chaingun_s, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_chaingun_m, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_disc_launcher_s,
     {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_disc_launcher_m,
     {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_shuriken_launcher_s,
     {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_shuriken_launcher_m,
     {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_s, {.min_deg = -40, .max_deg = 40}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_m, {.min_deg = -40, .max_deg = 40}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_imploder_s, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_imploder_m, {.min_deg = -80, .max_deg = 50}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_grenade_launcher_s,
     {.min_deg = -85, .max_deg = 50}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_grenade_launcher_m,
     {.min_deg = -80, .max_deg = 50}},
    // ISSUE 26-11-30-10 Medium side-arm support rows below -40 have no effect
    {suit::SuitType::k_medium, weapon::WeaponType::k_pistol, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_revolver, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_shotgun, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_thumper, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_ball_launcher,
     {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_xs, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_imploder_xs, {.min_deg = -89, .max_deg = 50}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_chaingun_s, {.min_deg = -35, .max_deg = 40}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_chaingun_m, {.min_deg = -35, .max_deg = 40}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_disc_launcher_s,
     {.min_deg = -45, .max_deg = 45}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_disc_launcher_m,
     {.min_deg = -45, .max_deg = 40}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_shuriken_launcher_s,
     {.min_deg = -40, .max_deg = 40}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_shuriken_launcher_m,
     {.min_deg = -40, .max_deg = 40}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_s, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_m, {.min_deg = -30, .max_deg = 35}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_imploder_s, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_imploder_m, {.min_deg = -30, .max_deg = 35}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_grenade_launcher_s,
     {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_grenade_launcher_m,
     {.min_deg = -30, .max_deg = 40}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_pistol, {.min_deg = -35, .max_deg = 35}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_revolver, {.min_deg = -35, .max_deg = 35}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_shotgun, {.min_deg = -35, .max_deg = 35}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_thumper, {.min_deg = -35, .max_deg = 35}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_ball_launcher, {.min_deg = -35, .max_deg = 35}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_xs, {.min_deg = -35, .max_deg = 35}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_imploder_xs, {.min_deg = -35, .max_deg = 35}},
}};

/// \brief The steady interval of `weapon` on `suit`: its entry of `k_steady_pitch_intervals`, or
///   `k_no_steady_pitch` when it has none. Pure.
[[nodiscard]] constexpr SteadyPitchInterval steadyPitchInterval(suit::SuitType suit,
                                                                weapon::WeaponType weapon) {
    for (SteadyPitchEntry const& entry : k_steady_pitch_intervals) {
        if (entry.suit == suit && entry.weapon == weapon) return entry.interval;
    }
    return k_no_steady_pitch;
}

}  // namespace unbound
