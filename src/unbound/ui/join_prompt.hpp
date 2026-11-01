#pragma once

// ISSUE 26-11-01-05 k_loadout_screen_key_hint is read by no production code.

// The join funnel's key hints and spawn-pick refusal texts: the words the spawn screen's panels
// (ui/funnel_panels.hpp) and the picker print, named once so they never advertise different keys.
// The loadout-screen hint is read only by the test that pins it to the schema default.
// Pure constants -- no ImGui, no window.
namespace unbound::ui {

/// The spectate key, named on the team panel's Spectate button.
inline constexpr char const* k_spectate_key_hint = "F8";
/// \brief The key that opens the full loadout editor (app/loadout_screen.hpp): the shipped default
///   of bind_loadout_screen, which app/loadout_screen_default_key_test.cc pins it to.
inline constexpr char const* k_loadout_screen_key_hint = "L";
/// \brief The auto-join key (F5 / the Auto button), named on the team panel.
inline constexpr char const* k_auto_team_key_hint = "F5";

/// \brief What the picker says when it REFUSES a spawn pick: the map declares
///   zones for this player's team and the point clicked is not in one, so no pick
///   is placed at all (rules/spawn_select.hpp's spawnPickAllowed is the rule).
/// \detail Worded once, here, with the funnel's other texts.
inline constexpr char const* k_spawn_zone_refusal_text =
    "you must select a spawn within your team's spawnzone";

/// \brief What the picker says when it refuses a spawn pick for lying within
///   `spawn_reservation_distance_m` of a same-team reservation
///   (rules/spawn_select.hpp's reservationBlocks).
inline constexpr char const* k_spawn_reserved_refusal_text =
    "too close to a teammate's chosen spawn point";

/// \brief What the picker says when it refuses a spawn pick for lying outside
///   `effectivePlayBounds` (rules/spawn_select.hpp's spawnPickRefusal, checked first).
inline constexpr char const* k_spawn_bounds_refusal_text =
    "Pick a point inside the yellow boundary.";

}  // namespace unbound::ui
