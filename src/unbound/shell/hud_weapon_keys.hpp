/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

/// \brief Reads `config`'s bindings into a `HudKeyLabels` (the `keymap` HUD element's key names).
/// \detail A binding's label is its primary name, else its secondary, else empty (unbound). Each
///   cap takes the label of the first BOUND binding in its list, most specialized first (an
///   elemental before a two-action composite before `bind_up_jump_jet`): `up` = `bind_up`,
///   `bind_up_jump`, `bind_up_jet`, `bind_up_jump_jet`; `jump` = `bind_jump`, `bind_up_jump`,
///   `bind_up_jump_jet`;
///   `down` = `bind_down`, `bind_ski_down`; `ski` = `bind_ski`, `bind_ski_down`; `jet` =
///   `bind_jet`, `bind_up_jet`, `bind_up_jump_jet`; empty when none of its list is bound.
///   `move_left/move_right/ move_forward/move_back/fire/reload/mark` are the labels of
///   `bind_move_left/move_right/ move_forward/move_back/fire/reload/marker_laser`. A set bound only
///   through a composite shows that key on every cap the composite feeds. `bind_attach` is not
///   read. Pure.
[[nodiscard]] HudKeyLabels hudKeyLabels(GameConfig const& config);

/// \brief Reads `config`'s bindings into a `ui::TutorialKeyNames` (the tutorial panel's
///   placeholder substitution table).
/// \detail `up` = `hudKeyLabels(config).jump` (the tutorial's `{up}` is the jump key), `down` =
///   `hudKeyLabels(config).ski` (`{down}` is the ski key), `jet` = `hudKeyLabels(config).jet`;
///   `left/right/fire/forward` take `bind_move_left/move_right/fire/move_forward`, `slot1`/`slot2`
///   `bind_weapon_slot_1/2`, `respawn` `bind_respawn`, `side_view` `bind_toggle_slice_view`,
///   `toggle_view` `bind_toggle_view`, `chat` `bind_chat`, `throw_grenade` `bind_throw`, `melee`
///   `bind_melee`, `map` `bind_map`, `loadout` `bind_loadout_screen`, `marker_laser`
///   `bind_marker_laser` (each primary, else secondary, else empty). Pure.
[[nodiscard]] ui::TutorialKeyNames tutorialKeyNames(GameConfig const& config);

}  // namespace unbound::app
