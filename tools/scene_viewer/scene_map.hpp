#pragma once

#include <string>

#include "src/unbound/world/map_data.hpp"

namespace unbound::tools {

/// \todo ISSUE 26-10-19-12 Scene scripts on the viewer stage
/// \brief The map a scene runs on, from `SceneScript::map_name` (`--map`), shared by scene_viewer
///   and scene_trace.
/// \detail Four cases, in this order:
///   - empty (no `--map`): the viewers' stage, `viewerStageMap()`;
///   - `"flat"`: the flat test-fixture plane, `testing::flatFloor()`;
///   - a name ending in `.fpsmap`: that file loaded as-is with `loadMap` (no `maps/` prefix, no
///     `resolveRuntimePath`);
///   - any other name: `loadMap(platform::resolveRuntimePath("maps/" + map_name + ".fpsmap"))`.
///   Reads files only in the last two cases; `loadMap` throws `std::runtime_error` when the file
///   is missing or unreadable.
[[nodiscard]] GameMap resolveSceneMap(std::string const& map_name);

}  // namespace unbound::tools
