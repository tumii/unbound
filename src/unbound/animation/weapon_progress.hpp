#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/speed_lance.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// How far the slot swap, the melee swing and its put-back have run, for the drawn weapon and the
// posed arms
// (split out of weapon_motion.hpp so the arm pose reads them without
// the weapon motion). Pure, a function of state (plus a caller-supplied time) alone.
namespace unbound {

/// \brief Fraction of the CURRENT slot's draw elapsed at `now`: 1 when
///   `state.live.slots.switched_at` is empty; otherwise `clamp((now - switched_at) / d, 0, 1)` with
///   `d = slotSwitchDuration( state.spawn.suit_type, state.spawn.loadout.weapons,
///   state.live.slots.current)` (game/loadout.hpp): the side-arm carrier's fraction of the suit's
///   `slot_switch_duration`, rounded up to a whole switch granule, when the slot switched TO is
///   carried by the side-arm carrier; `k_robot_arm_draw_duration` for the occupied arm slot and the
///   large carrier's slot; the suit's `slot_switch_duration` otherwise. Monotonically
///   non-decreasing in `now`; 0 at `now == switched_at`.
/// \detail It reaches 1 at the first tick at or after `switched_at + d`, when the switch part of
///   the gate (physics `step`, `AgentSlots::cooldown_remaining`) lifts, so the weapon arrives at
///   its firing position as the switch gate admits a fire of the new slot. A larger pending fire
///   cooldown or a melee slot can keep the gate closed longer. `d` is read from the loadout at
///   `now`, the gate's from the switch tick; they are equal unless the loadout changes mid-switch.
///   Only rules that pose the current slot read it; the
///   just-left previous slot's put-away runs on `slotStowProgress`.
/// \pre `now >= *state.live.slots.switched_at` when set.
[[nodiscard]] inline double slotSwitchProgress(PlayerState const& state, TickPoint now) {
    if (!state.live.slots.switched_at.has_value()) return 1.0;
    double const elapsed_ns = static_cast<double>(toNanos(now - *state.live.slots.switched_at));
    double const duration_ns = static_cast<double>(
        toNanos(slotSwitchDuration(state.spawn.suit_type, state.spawn.loadout.weapons,
                                   static_cast<InventorySlot>(state.live.slots.current))));
    return std::clamp(elapsed_ns / duration_ns, 0.0, 1.0);
}

/// \brief Fraction of the just-left PREVIOUS slot's put-away elapsed at `now`: 1 when
///   `state.live.slots.switched_at` is empty; otherwise `clamp((now - switched_at) / d, 0, 1)` with
///   `d = k_robot_arm_draw_duration` when `carrierClass(state.spawn.suit_type,
///   state.spawn.loadout.weapons, presentation.previous_slot)` is `k_arm` or `k_large` (a
///   robot-carried gun's stow is its 400 ms ready played backwards), else `d =
///   suit::describe(state.spawn.suit_type).slot_switch_duration` (stowing the actual weapon is
///   played with normal speed). Presentation only.
/// \detail Equals `slotSwitchProgress` whenever both slots' durations agree (in particular a
///   direct switch between the heavy's large slot and the arm slot, which run in lockstep); ahead
///   of it for a hand-held put-away during a draw to a robot-carried slot, behind it for a switch
///   to the side-arm carrier (a short draw). Monotonically non-decreasing in `now`; 0 at `now ==
///   switched_at`. Pure.
/// \pre `now >= *state.live.slots.switched_at` when set; `presentation.previous_slot <
///   k_inventory_slot_count`.
[[nodiscard]] inline double slotStowProgress(PlayerState const& state,
                                             AgentPresentation const& presentation, TickPoint now) {
    if (!state.live.slots.switched_at.has_value()) return 1.0;
    double const elapsed_ns = static_cast<double>(toNanos(now - *state.live.slots.switched_at));
    weapon::WeaponCategoryType const carrier =
        carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                     static_cast<InventorySlot>(presentation.previous_slot));
    bool const robot_carried = carrier == weapon::WeaponCategoryType::k_arm ||
                               carrier == weapon::WeaponCategoryType::k_large;
    double const duration_ns = static_cast<double>(
        toNanos(robot_carried ? k_robot_arm_draw_duration
                              : suit::describe(state.spawn.suit_type).slot_switch_duration));
    return std::clamp(elapsed_ns / duration_ns, 0.0, 1.0);
}

/// \brief Whether `state`'s speed lance is held out: `state.live.melee.deployed` and the melee
///   slot's weapon `holdsToDeploy` (game/speed_lance.hpp). False for every swung melee weapon,
///   whatever `deployed` says. Pure.
[[nodiscard]] inline bool speedLanceOut(PlayerState const& state) {
    return state.live.melee.deployed &&
           holdsToDeploy(
               state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
}

/// \brief Progress of the melee swing in flight or fading, per the "Melee swing" section:
///   `nullopt` when `state.live.melee.cooldown_remaining <= 0` or when the melee slot's weapon
///   `holdsToDeploy` (the speed lance is held out, never swung: no grab, arc, trail or put-back,
///   whatever its cooldown), else `clamp((cooldown - remaining) / swing, 0, 1)` with
///   `cooldown`/`swing` from `meleeOf` of the weapon in the melee slot.
[[nodiscard]] inline std::optional<double> meleeSwingProgress(PlayerState const& state) {
    if (state.live.melee.cooldown_remaining <= 0 * ns) return std::nullopt;
    weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    if (holdsToDeploy(melee_weapon)) return std::nullopt;
    weapon::Melee const& spec = meleeOf(melee_weapon);
    if (spec.swing <= 0 * ns) return std::nullopt;
    NanosecondI64 const elapsed = meleeCooldown(melee_weapon) - state.live.melee.cooldown_remaining;
    double const progress =
        static_cast<double>(toNanos(elapsed)) / static_cast<double>(toNanos(spec.swing));
    return std::clamp(progress, 0.0, 1.0);
}

/// \brief Share of the melee swing the left hand takes to grab the grip off its rail: 1/10 (25 ms
///   of the 250 ms swing); the arc runs over the rest.
inline constexpr double k_melee_grab_end = 1.0 / 10.0;

/// \brief How long the left hand takes to put the grip back after the swing: 50 ms, inside every
///   melee weapon's cooldown tail (`meleeCooldown(w) - meleeOf(w).swing >= k_melee_stow_duration`
///   for `k_melee`, `k_shock_lance` and `k_speed_lance`, static_asserted).
inline constexpr NanosecondI64 k_melee_stow_duration = 50'000'000 * ns;

static_assert(meleeCooldown(weapon::WeaponType::k_melee) -
                          meleeOf(weapon::WeaponType::k_melee).swing >=
                      k_melee_stow_duration &&
                  meleeCooldown(weapon::WeaponType::k_shock_lance) -
                          meleeOf(weapon::WeaponType::k_shock_lance).swing >=
                      k_melee_stow_duration &&
                  meleeCooldown(weapon::WeaponType::k_speed_lance) -
                          meleeOf(weapon::WeaponType::k_speed_lance).swing >=
                      k_melee_stow_duration,
              "the put-back fits every melee weapon's cooldown tail");

/// \brief The arc's progress at swing progress `q`: `clamp((q - k_melee_grab_end) / (1 -
///   k_melee_grab_end), 0, 1)`: 0 through the grab, 1 at `q = 1`, linear between. Pure.
[[nodiscard]] constexpr double meleeArcProgress(double q) {
    return std::clamp((q - k_melee_grab_end) / (1.0 - k_melee_grab_end), 0.0, 1.0);
}

/// \brief The put-back's progress: `nullopt` when `state.live.melee.cooldown_remaining <= 0`,
///   when `meleeOf(w).swing <= 0`, when `w` `holdsToDeploy`, or while the swing runs (`elapsed <
///   swing`); otherwise `clamp((elapsed - swing) / k_melee_stow_duration, 0, 1)`, with `elapsed =
///   meleeCooldown(w) - cooldown_remaining` and `w` the melee slot's occupant. So at `elapsed ==
///   swing` it is 0 while `meleeSwingProgress` is 1. Pure.
[[nodiscard]] inline std::optional<double> meleeStowProgress(PlayerState const& state) {
    if (state.live.melee.cooldown_remaining <= 0 * ns) return std::nullopt;
    weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    if (holdsToDeploy(melee_weapon)) return std::nullopt;
    weapon::Melee const& spec = meleeOf(melee_weapon);
    if (spec.swing <= 0 * ns) return std::nullopt;
    NanosecondI64 const elapsed = meleeCooldown(melee_weapon) - state.live.melee.cooldown_remaining;
    if (elapsed < spec.swing) return std::nullopt;
    double const progress = static_cast<double>(toNanos(elapsed - spec.swing)) /
                            static_cast<double>(toNanos(k_melee_stow_duration));
    return std::clamp(progress, 0.0, 1.0);
}

/// \brief Which placeholder reload animation plays: the pistol's
///   magazine change or the shotgun's break after every shot.
enum class ReloadKind : std::uint8_t { k_pistol_magazine, k_shotgun_break };

/// \brief A reload animation and how far it has run, `progress` in [0, 1].
struct ReloadMotion {
    ReloadKind kind = ReloadKind::k_pistol_magazine;
    double progress = 0.0;
};

/// \brief The current slot's reload animation at `now`, when its switch is complete
///   (`slotSwitchProgress(state, now) >= 1`). With `s = state.live.slots.current` and `w` the
///   weapon in it: `w == k_pistol` with `R = magazineReload(k_pistol) > 0` and
///   `slots.magazine_reload_remaining[s] > 0` -> `{k_pistol_magazine, clamp(1 - remaining / R, 0,
///   1)}`; `w == k_shotgun` with `C = weapon::describe(k_shotgun).cooldown > 0` and
///   `slots.cooldown_remaining[s] > 0` -> `{k_shotgun_break, clamp(1 - remaining / C, 0, 1)}`
///   (clamped because a switch may leave the cooldown above `C`, giving 0); `nullopt` otherwise
///   (any other weapon, no timer running, a switch in progress, an empty slot). Keyed on the
///   weapon type, not the carrier; only the current slot ever animates. `nullopt` while
///   `speedLanceOut(state)` (both hands are on the lance), whatever the timers. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `now >= *state.live.slots.switched_at`
///   when set.
[[nodiscard]] inline std::optional<ReloadMotion> reloadMotion(PlayerState const& state,
                                                              TickPoint now) {
    if (speedLanceOut(state)) return std::nullopt;
    if (slotSwitchProgress(state, now) < 1.0) return std::nullopt;
    std::size_t const slot = state.live.slots.current;
    weapon::WeaponType const held = state.spawn.loadout.weapons[slot];
    auto const fraction = [](NanosecondI64 remaining, NanosecondI64 total) {
        return std::clamp(
            1.0 - (static_cast<double>(toNanos(remaining)) / static_cast<double>(toNanos(total))),
            0.0, 1.0);
    };
    if (held == weapon::WeaponType::k_pistol) {
        NanosecondI64 const reload = magazineReload(held);
        NanosecondI64 const remaining = state.live.slots.magazine_reload_remaining[slot];
        if (reload <= 0 * ns || remaining <= 0 * ns) return std::nullopt;
        return ReloadMotion{ReloadKind::k_pistol_magazine, fraction(remaining, reload)};
    }
    if (held == weapon::WeaponType::k_shotgun) {
        NanosecondI64 const cooldown = weapon::describe(held).cooldown;
        NanosecondI64 const remaining = state.live.slots.cooldown_remaining[slot];
        if (cooldown <= 0 * ns || remaining <= 0 * ns) return std::nullopt;
        return ReloadMotion{ReloadKind::k_shotgun_break, fraction(remaining, cooldown)};
    }
    return std::nullopt;
}

}  // namespace unbound
