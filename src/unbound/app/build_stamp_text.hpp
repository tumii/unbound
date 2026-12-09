/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "unbound/common/file_kinds.hpp"

namespace unbound::app {

/// \brief The HUD stamp's first line, `<version>_<commit>_<os>`.
/// \detail `version + "_" + commit + "_" + os`, all copied unchanged (empty ones included:
///   ("", "", "") -> "__"). Examples: ("2650A", "4e086536", "lnx") -> "2650A_4e086536_lnx";
///   ("2650A", "unknown", "win") -> "2650A_unknown_win". Pure.
[[nodiscard]] inline std::string buildStampLine(std::string_view version, std::string_view commit,
                                                std::string_view os) {
    std::string line;
    line.append(version).append("_").append(commit).append("_").append(os);
    return line;
}

/// \brief The HUD stamp's second line, `<stem>_<mode>`: the map's full stem and the mode.
/// \detail `stem` is `map_name` after its last '/' or '\\' (all of it without one), with a
///   trailing ".map.ubd" removed, then a leading "ubdev_" removed, else a leading "ubd_" removed
///   (only one prefix, only at the start). The stem is never shortened, whatever its length. The
///   result is the non-empty ones of `stem` and `mode_name` joined by "_" ("" when both are
///   empty); `mode_name` is copied unchanged. Examples: ("maps/raindance_t2.map.ubd", "ctf") ->
///   "raindance_t2_ctf"; ("maps\\ubd_drop.map.ubd", "") -> "drop";
///   ("maps/ubdev_rock_garden.map.ubd", "roam") -> "rock_garden_roam";
///   ("maps/dangerous_crossing_t1.map.ubd", "duel") -> "dangerous_crossing_t1_duel";
///   ("maps/ubd_.map.ubd", "") -> ""; ("", "tdm") -> "tdm";
///   ("a.map.ubdx", "") -> "a.map.ubdx". Pure.
[[nodiscard]] inline std::string buildStampMapLine(std::string_view map_name,
                                                   std::string_view mode_name) {
    std::string_view stem = mapStemOfPath(map_name);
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
