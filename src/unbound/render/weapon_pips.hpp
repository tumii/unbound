#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/state.hpp"

// PLAN-night4-weapon-pips-pistol-magazine: a weapon row with a discrete round count (a magazine
// weapon, or the shotgun's fixed two-shell chamber) draws one pip per round instead of gluing a
// "<rounds>/<capacity>" string to the row name -- the same "reload bar as pips" language the arm
// row's grenade pouch already uses (render/hud.hpp's grenadePipFills). Pure leaf, no ImGui: deps
// physics:types only, so it is testable without a GPU. hud.cpp is the one caller.
//
// PLAN-prenet-visual-fixes: a reloading magazine row used to sweep its existing pips left to right
// with the reload's own progress, which read identically to a partly-spent (not reloading) row at
// the same fraction (ISSUES "Night4 leftovers" (a), "a reloading row and a partly spent row look
// alike"). weaponRowPipFills' reloading case now returns the SAME fills as not reloading (the
// magazine's currently loaded rounds, unchanged by the reload in progress); weaponRowReloadOverlay
// below carries the reload's own progress instead, as a translucent bar the caller draws OVER the
// whole pip row (the same look the arm row's own charge/cooldown overlay already uses) -- keeping
// "how many rounds are loaded" and "how far along the reload is" as two separately legible
// quantities instead of conflating them into one pip sweep.
namespace unbound::render {

/// \brief The most pips a weapon row draws before falling back to the plain reload bar; the
///   pistol's own 12-round magazine (PLAN-night4-weapon-pips-pistol-magazine, developer 2026-09-20)
///   sets it.
inline constexpr std::uint8_t k_weapon_row_max_pips = 12;

/// \brief Pip fill fractions for inventory slot `slot` of `state`, left to right, every value in
///   [0, 1].
/// \detail Size: the equipped weapon has a magazine (`hasMagazine`) -> its `magazine` capacity;
///   `weapon::WeaponType::k_shotgun` -> 2; anything else, and any magazine larger than
///   `k_weapon_row_max_pips`, -> an empty vector (the caller draws the plain reload bar).
///   Magazine, reloading or not: the first `magazine_rounds[slot]` pips are 1.0, the rest 0.0 --
///   the reload's progress is NOT in the pips, it is `weaponRowReloadOverlay`. Shotgun: both pips
///   read `clamp(1 - slot_cooldown_remaining[slot] / fire_cooldown, 0, 1)` (unchanged).
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`.
[[nodiscard]] std::vector<float> weaponRowPipFills(PlayerState const& state, InventorySlot slot);

/// \brief The reload progress a weapon row draws as a translucent bar OVER its pip row, or
///   `std::nullopt` when there is nothing to overlay.
/// \detail A value in [0, 1], `1 - magazine_reload_remaining[slot] / magazine_reload`, exactly
///   when all of: the slot's weapon `hasMagazine`, its magazine is at most
///   `k_weapon_row_max_pips` (i.e. `weaponRowPipFills` is non-empty for it), and
///   `magazine_reload_remaining[slot] > 0`. `std::nullopt` for: a magazine weapon that is not
///   reloading, a magazine too large for pips (its plain bar already shows the reload via
///   `weaponRowFill`), the shotgun (its two pips carry its own reload), every non-magazine
///   weapon and an empty slot. Pure.
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`.
[[nodiscard]] std::optional<float> weaponRowReloadOverlay(PlayerState const& state,
                                                          InventorySlot slot);

}  // namespace unbound::render
