#pragma once

#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/tutorial_view.hpp"

// Key-label bridges between the `input` config domain's bindings (plain scancode-name strings,
// so `config` stays free of a `render`/`ui` dependency) and the labels
// render/view_state.hpp's HudWeaponKeyLabels/HudKeyLabels and ui/tutorial_view.hpp's
// TutorialKeyNames need. Lives in `app` because it is the first module that already depends on
// both sides.
namespace unbound::app {

/// \brief The display name of `binding`'s first key: `Binding::primary`, or `Binding::secondary`
///   when `primary` is empty; "" when both are (unbound). Pure.
[[nodiscard]] std::string bindingKeyLabel(GameConfig::Binding const& binding);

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

/// \brief Reads `config`'s movement/jet/ski/attach/fire bindings into a `HudKeyLabels` (the
///   `keymap` HUD element's key-name row).
/// \detail `move_left/move_right/move_forward/move_back/attach/fire` are each that binding's
///   primary name, else secondary, else empty (unbound). `jump` prefers the composite
///   `bind_up_jump`, falling back to the elemental `bind_jump`, and finally to `bind_up_jump_jet`
///   when both are empty; `ski` is the `bind_up_jump`-style two-level rule over
///   `bind_ski_down`/`bind_ski` (no `bind_up_jump_jet` fallback). `jet` reads `bind_jet`, falling
///   back to `bind_up_jump_jet` when `bind_jet`'s primary AND secondary are both empty -- so a
///   player who binds only `bind_up_jump_jet` (the one composite that includes jet) sees the same
///   key under both the UP and JET caps. Pure.
[[nodiscard]] HudKeyLabels hudKeyLabels(GameConfig const& config);

/// \brief Reads `config`'s bindings into a `ui::TutorialKeyNames` (the tutorial panel's
///   placeholder substitution table).
/// \detail `left/right/fire/forward` take `bind_move_left/move_right/fire/move_forward`
///   directly (primary, else secondary); `jet` takes `bind_jet`, else `bind_up_jump_jet`'s label
///   (the rule of `hudKeyLabels`'s `jet`); `up`/`down` use the same composite-then-elemental rule
///   as `hudKeyLabels`'s `jump`/`ski`; `slot1`/`slot2` take `bind_weapon_slot_1/2`; `respawn` takes
///   `bind_respawn`; `side_view` takes `bind_toggle_slice_view`; `toggle_view` takes
///   `bind_toggle_view`; `chat` takes `bind_chat`; `throw_grenade` takes `bind_throw`; `melee`
///   takes `bind_melee`; `map` takes `bind_map`; `loadout` takes
///   `bind_loadout_screen`. Pure.
[[nodiscard]] ui::TutorialKeyNames tutorialKeyNames(GameConfig const& config);

}  // namespace unbound::app
