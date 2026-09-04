#pragma once

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/view_state.hpp"

// The bridge between the `input` config domain's weapon-slot bindings (plain scancode-name
// strings, so `config` stays free of a `render` dependency -- see docs/MAP.md) and
// render/view_state.hpp's HudWeaponKeyLabels. Lives in `app` because it is the first module that
// already depends on both.
namespace unbound::app {

/// \brief Reads `config`'s `bind_weapon_slot_1..4`/`bind_weapon_slot_melee`/`bind_weapon_slot_arm`
///   into a `HudWeaponKeyLabels`.
/// \detail Each field takes its `Binding::primary` name, or `Binding::secondary` when `primary` is
///   empty; a binding with both empty yields an empty label (unbound). Pure; call once at startup
///   and again whenever a binding changes (same lifetime as `apply_bindings` in app/main.cpp).
[[nodiscard]] HudWeaponKeyLabels hudWeaponKeyLabels(GameConfig const& config);

}  // namespace unbound::app
