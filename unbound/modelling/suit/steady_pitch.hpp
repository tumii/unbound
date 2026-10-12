#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

// Where the hands hold a hand-held gun: the left hand's steady, one view-pitch interval per suit
// and gun, and the right hand's grip, one top view pitch per suit and gun, each computed by
// `tools/arm_layout` (`search --steady`, `search --grip`) against the held-arm model on the suit's
// own hand mounts and pasted here. Compile-time data; nothing checks a collision at run time.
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

/// \brief The searched steady intervals (`search --suit <suit> --steady`), every hand-held gun of
///   every suit; a gun not listed has `k_no_steady_pitch`. An entry holds for every carrier that
///   holds the weapon (`k_small` and `k_medium` alike; a side-arm carrier never steadies), so the
///   search clears it on all of them. A non-empty interval contains level aim with
///   `k_steady_release_pitch_band` to spare on each side (`steadyPitchWeight(interval, 0) == 1`).
inline constexpr std::array<SteadyPitchEntry, 42> k_steady_pitch_intervals{{
    {suit::SuitType::k_light, weapon::WeaponType::k_pistol, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_light, weapon::WeaponType::k_shotgun, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_light, weapon::WeaponType::k_thumper, {.min_deg = -89, .max_deg = 35}},
    {suit::SuitType::k_light, weapon::WeaponType::k_ball_launcher, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_light, weapon::WeaponType::k_chaingun_s, {.min_deg = -89, .max_deg = 30}},
    {suit::SuitType::k_light,
     weapon::WeaponType::k_disc_launcher_s,
     {.min_deg = -89, .max_deg = 45}},
    {suit::SuitType::k_light,
     weapon::WeaponType::k_shuriken_launcher_s,
     {.min_deg = -89, .max_deg = 45}},
    {suit::SuitType::k_light, weapon::WeaponType::k_impaler_s, {.min_deg = -40, .max_deg = 35}},
    {suit::SuitType::k_light, weapon::WeaponType::k_impaler_ex_s, {.min_deg = -45, .max_deg = 35}},
    {suit::SuitType::k_light,
     weapon::WeaponType::k_grenade_launcher_s,
     {.min_deg = -89, .max_deg = 35}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_pistol, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_shotgun, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_thumper, {.min_deg = -30, .max_deg = 30}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_ball_launcher, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_chaingun_s, {.min_deg = -40, .max_deg = 30}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_chaingun_m, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_disc_launcher_s,
     {.min_deg = -85, .max_deg = 45}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_disc_launcher_m,
     {.min_deg = -85, .max_deg = 40}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_shuriken_launcher_s,
     {.min_deg = -85, .max_deg = 45}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_shuriken_launcher_m,
     {.min_deg = -85, .max_deg = 40}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_s, {.min_deg = -30, .max_deg = 25}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_m, {.min_deg = -30, .max_deg = 30}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_ex_s, {.min_deg = -30, .max_deg = 25}},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_ex_m, {.min_deg = -30, .max_deg = 30}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_grenade_launcher_s,
     {.min_deg = -40, .max_deg = 35}},
    {suit::SuitType::k_medium,
     weapon::WeaponType::k_grenade_launcher_m,
     {.min_deg = -40, .max_deg = 35}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_pistol, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_shotgun, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_thumper, {.min_deg = -30, .max_deg = 20}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_ball_launcher, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_chaingun_s, {.min_deg = -40, .max_deg = 25}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_chaingun_m, {.min_deg = -40, .max_deg = 25}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_disc_launcher_s,
     {.min_deg = -85, .max_deg = 45}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_disc_launcher_m,
     {.min_deg = -85, .max_deg = 40}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_shuriken_launcher_s,
     {.min_deg = -85, .max_deg = 45}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_shuriken_launcher_m,
     {.min_deg = -85, .max_deg = 40}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_s, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_m, {.min_deg = -25, .max_deg = 20}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_ex_s, {.min_deg = 1, .max_deg = 0}},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_ex_m, {.min_deg = -25, .max_deg = 20}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_grenade_launcher_s,
     {.min_deg = -35, .max_deg = 25}},
    {suit::SuitType::k_heavy,
     weapon::WeaponType::k_grenade_launcher_m,
     {.min_deg = -35, .max_deg = 25}},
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

/// \brief The view pitch (whole degrees) up to which the right hand of `suit` grips the hand-held
///   gun `weapon` fully (`k_grip_pitch_tops`); above it the grip eases off over
///   `k_steady_release_pitch_band` and stays off up to the steepest upward aim.
struct GripPitchEntry {
    suit::SuitType suit;
    weapon::WeaponType weapon;
    std::int16_t top_deg;
};

/// \brief The top used for a gun without an entry: 89, the steepest view pitch, so the right hand
///   grips at every pitch.
inline constexpr std::int16_t k_grip_everywhere_deg = 89;

/// \brief The searched grip tops (`search --suit <suit> --grip`), every hand-held gun of every
///   suit. An entry holds for every carrier that holds the weapon (`k_side_arm`, `k_small`,
///   `k_medium`), so the search clears it on all of them.
inline constexpr std::array<GripPitchEntry, 42> k_grip_pitch_tops{{
    {suit::SuitType::k_light, weapon::WeaponType::k_pistol, 75},
    {suit::SuitType::k_light, weapon::WeaponType::k_shotgun, 75},
    {suit::SuitType::k_light, weapon::WeaponType::k_thumper, 55},
    {suit::SuitType::k_light, weapon::WeaponType::k_ball_launcher, 30},
    {suit::SuitType::k_light, weapon::WeaponType::k_chaingun_s, 55},
    {suit::SuitType::k_light, weapon::WeaponType::k_disc_launcher_s, 75},
    {suit::SuitType::k_light, weapon::WeaponType::k_shuriken_launcher_s, 75},
    {suit::SuitType::k_light, weapon::WeaponType::k_impaler_s, 70},
    {suit::SuitType::k_light, weapon::WeaponType::k_impaler_ex_s, 70},
    {suit::SuitType::k_light, weapon::WeaponType::k_grenade_launcher_s, 70},
    {suit::SuitType::k_medium, weapon::WeaponType::k_pistol, 75},
    {suit::SuitType::k_medium, weapon::WeaponType::k_shotgun, 75},
    {suit::SuitType::k_medium, weapon::WeaponType::k_thumper, 55},
    {suit::SuitType::k_medium, weapon::WeaponType::k_ball_launcher, 55},
    {suit::SuitType::k_medium, weapon::WeaponType::k_chaingun_s, 55},
    {suit::SuitType::k_medium, weapon::WeaponType::k_chaingun_m, 55},
    {suit::SuitType::k_medium, weapon::WeaponType::k_disc_launcher_s, 75},
    {suit::SuitType::k_medium, weapon::WeaponType::k_disc_launcher_m, 75},
    {suit::SuitType::k_medium, weapon::WeaponType::k_shuriken_launcher_s, 75},
    {suit::SuitType::k_medium, weapon::WeaponType::k_shuriken_launcher_m, 75},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_s, 70},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_m, 55},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_ex_s, 70},
    {suit::SuitType::k_medium, weapon::WeaponType::k_impaler_ex_m, 55},
    {suit::SuitType::k_medium, weapon::WeaponType::k_grenade_launcher_s, 55},
    {suit::SuitType::k_medium, weapon::WeaponType::k_grenade_launcher_m, 55},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_pistol, 75},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_shotgun, 75},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_thumper, 55},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_ball_launcher, 55},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_chaingun_s, 55},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_chaingun_m, 55},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_disc_launcher_s, 75},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_disc_launcher_m, 70},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_shuriken_launcher_s, 75},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_shuriken_launcher_m, 70},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_s, 70},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_m, 55},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_ex_s, 70},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_impaler_ex_m, 55},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_grenade_launcher_s, 55},
    {suit::SuitType::k_heavy, weapon::WeaponType::k_grenade_launcher_m, 55},
}};

/// \brief The grip top of `weapon` on `suit`: its entry of `k_grip_pitch_tops`, or
///   `k_grip_everywhere_deg` when it has none. Pure.
[[nodiscard]] constexpr std::int16_t gripPitchTop(suit::SuitType suit, weapon::WeaponType weapon) {
    for (GripPitchEntry const& entry : k_grip_pitch_tops) {
        if (entry.suit == suit && entry.weapon == weapon) return entry.top_deg;
    }
    return k_grip_everywhere_deg;
}

}  // namespace unbound
