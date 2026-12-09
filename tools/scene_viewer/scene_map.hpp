/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>

#include "src/unbound/world/map_data.hpp"

namespace unbound::tools {

/// \brief The half width of `--map flat` in 2 m cells: holds a 50 m line-up and a stream of rounds.
inline constexpr int k_scene_flat_half_cells = 100;
/// \brief The map a scene runs on, from `SceneScript::map_name` (`--map`), shared by scene_viewer
///   and scene_trace.
/// \detail Four cases, in this order:
///   - empty (no `--map`): the viewers' stage, `viewerStageMap()`;
///   - `"flat"`: `flatGroundMap(k_scene_flat_half_cells)`, the 400 m floor at z = 0 mm;
///   - a name ending in `.map.ubd`: that file loaded as-is with `loadMap` (no `maps/` prefix, no
///     `resolveRuntimePath`);
///   - any other name: `loadMap(platform::resolveRuntimePath("maps/" + map_name + ".map.ubd"))`.
///   Reads files only in the last two cases; `loadMap` throws `std::runtime_error` when the file
///   is missing or unreadable.
[[nodiscard]] GameMap resolveSceneMap(std::string const& map_name);

}  // namespace unbound::tools
