/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "src/unbound/world/map_catalog.hpp"

namespace unbound::app {

/// \brief The HUD stamp's first line, `<commit>_<os>`.
/// \detail `commit + "_" + os`, both copied unchanged (empty ones included: ("", "") -> "_").
///   Examples: ("4e086536", "lnx") -> "4e086536_lnx"; ("unknown", "win") -> "unknown_win". Pure.
[[nodiscard]] inline std::string buildStampLine(std::string_view commit, std::string_view os) {
    std::string line;
    line.append(commit).append("_").append(os);
    return line;
}

/// \brief The HUD stamp's second line, `<stem>_<mode>`: the map's full stem and the mode.
/// \detail `stem` is `map_name` after its last '/' or '\\' (all of it without one), with a
///   trailing ".ubdmap" removed, then a leading "ubdev_" removed, else a leading "ubd_" removed
///   (only one prefix, only at the start). The stem is never shortened, whatever its length. The
///   result is the non-empty ones of `stem` and `mode_name` joined by "_" ("" when both are
///   empty); `mode_name` is copied unchanged. Examples: ("maps/raindance_t2.ubdmap", "ctf") ->
///   "raindance_t2_ctf"; ("maps\\ubd_drop.ubdmap", "") -> "drop"; ("maps/ubdev_rock_garden.ubdmap",
///   "roam") -> "rock_garden_roam"; ("maps/dangerous_crossing_t1.ubdmap", "duel") ->
///   "dangerous_crossing_t1_duel"; ("maps/ubd_.ubdmap", "") -> ""; ("", "tdm") -> "tdm";
///   ("a.ubdmapx", "") -> "a.ubdmapx". Pure.
[[nodiscard]] inline std::string buildStampMapLine(std::string_view map_name,
                                                   std::string_view mode_name) {
    std::string_view stem = map_name;
    std::size_t const slash = stem.find_last_of("/\\");
    if (slash != std::string_view::npos) stem.remove_prefix(slash + 1);
    if (stem.ends_with(k_map_file_extension)) stem.remove_suffix(k_map_file_extension.size());
    constexpr std::string_view k_dev_prefix = "ubdev_";
    constexpr std::string_view k_original_prefix = "ubd_";
    if (stem.starts_with(k_dev_prefix)) {
        stem.remove_prefix(k_dev_prefix.size());
    } else if (stem.starts_with(k_original_prefix)) {
        stem.remove_prefix(k_original_prefix.size());
    }
    std::string line(stem);
    if (!stem.empty() && !mode_name.empty()) line.append("_");
    line.append(mode_name);
    return line;
}

}  // namespace unbound::app
