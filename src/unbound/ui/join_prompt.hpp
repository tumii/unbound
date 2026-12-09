/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The join funnel's spawn-pick refusal texts: the words the picker prints, named once.
// The spawn screen's digit keys live in ui/funnel_keys.hpp.
// Pure constants -- no ImGui, no window.
namespace unbound::ui {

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
