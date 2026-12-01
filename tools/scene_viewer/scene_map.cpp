/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_map.hpp"

#include <string_view>

#include "src/unbound/platform/paths.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/viewer_stage.hpp"

namespace unbound::tools {

/// \brief The four `--map` cases of the header.
GameMap resolveSceneMap(std::string const& map_name) {
    if (map_name.empty()) return viewerStageMap();
    if (map_name == "flat") return flatGroundMap(k_scene_flat_half_cells);
    // ISSUE 26-11-28-15 The map file extension is spelled in several places
    if (std::string_view(map_name).ends_with(".ubdmap")) return loadMap(map_name);
    return loadMap(platform::resolveRuntimePath("maps/" + map_name + ".ubdmap"));
}

}  // namespace unbound::tools
