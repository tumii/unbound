#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/state.hpp"

// PLAN-night4-weapon-pips-pistol-magazine: a weapon row with a discrete round count (a magazine
// weapon, or the shotgun's fixed two-shell chamber) draws one pip per round instead of gluing a
// "<rounds>/<capacity>" string to the row name -- the same "reload bar as pips" language the arm
// row's grenade pouch already uses (render/hud.hpp's grenadePipFills). Pure leaf, no ImGui: deps
// physics:types only, so it is testable without a GPU. hud.cpp is the one caller.
namespace unbound::render {

/// \brief The most pips a weapon row draws before falling back to the plain reload bar; the
///   pistol's own 12-round magazine (PLAN-night4-weapon-pips-pistol-magazine, developer 2026-09-20)
///   sets it.
inline constexpr std::uint8_t k_weapon_row_max_pips = 12;

/// \brief Pip fill fractions for inventory slot `slot` of `state`, left to right, every value in
///   [0, 1].
/// \detail Size: the equipped weapon has a magazine (`hasMagazine`) -> its `magazine` capacity;
///   `WeaponType::k_shotgun` -> 2; anything else, and any magazine larger than
///   `k_weapon_row_max_pips`, -> an empty vector (the caller falls back to drawing the plain
///   reload bar instead). Magazine, not reloading (`magazine_reload_remaining[slot] <= 0`): the
///   first `magazine_rounds[slot]` pips are 1.0, the rest 0.0. Magazine, reloading: every pip
///   shares the reload progress `p = 1 - magazine_reload_remaining[slot] / magazine_reload`, laid
///   out so pip `i` (0-based) reads `clamp(p * magazine - i, 0, 1)` -- the pips fill left to
///   right as the reload advances. Shotgun: both pips read
///   `clamp(1 - slot_cooldown_remaining[slot] / fire_cooldown, 0, 1)` (1.0 once the cooldown has
///   fully decayed).
/// \pre `slot` indexes a valid inventory slot (`static_cast<std::size_t>(slot) <
///   k_inventory_slot_count`).
[[nodiscard]] std::vector<float> weaponRowPipFills(PlayerState const& state, InventorySlot slot);

}  // namespace unbound::render
