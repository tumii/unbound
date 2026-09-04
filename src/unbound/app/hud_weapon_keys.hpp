#pragma once

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/view_state.hpp"

// The bridge between the `input` config domain's weapon-slot bindings (plain scancode-name
// strings, so `config` stays free of a `render` dependency -- see docs/MAP.md) and
// render/view_state.hpp's HudWeaponKeyLabels. Lives in `app` because it is the first module that
// already depends on both.
namespace unbound::app {

/// \brief Reads `config`'s weapon-select and direct-use bindings into a `HudWeaponKeyLabels`.
/// \detail `slot[0..3]` take `bind_weapon_slot_1..4`: each field is that binding's
///   `Binding::primary` name, or `Binding::secondary` when `primary` is empty; both empty yields an
///   empty label (unbound). `melee` and `arm` read the DIRECT-USE bindings `bind_melee` and
///   `bind_throw` first (same primary-then-secondary rule as a slot) -- these, not
///   `bind_weapon_slot_melee`/`bind_weapon_slot_arm`, are what actually swings the blade or throws
///   the arm's item, since both slots are unbound by default and reserved for a future re-equip
///   flow. `bind_weapon_slot_melee`/`bind_weapon_slot_arm` are used only as a FALLBACK, when the
///   direct-use binding's own primary AND secondary are both empty. Pure; call once at startup and
///   again whenever a binding changes (same lifetime as `apply_bindings` in app/main.cpp).
[[nodiscard]] HudWeaponKeyLabels hudWeaponKeyLabels(GameConfig const& config);

}  // namespace unbound::app
