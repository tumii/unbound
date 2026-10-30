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
    if (std::string_view(map_name).ends_with(".fpsmap")) return loadMap(map_name);
    return loadMap(platform::resolveRuntimePath("maps/" + map_name + ".fpsmap"));
}

}  // namespace unbound::tools
