#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace unbound::app {

/// \brief The HUD stamp's first line, `<commit>_<os> <map>_<mode>`.
/// \detail `stem` is `map_name` after its last '/' or '\\' (all of it without one), with a
///   trailing ".ubdmap" removed, then a leading "ubdev_" removed, else a leading "ubd_" removed
///   (only one prefix, only at the start). A stem of at most 8 bytes is used whole; a longer one
///   is replaced by its first 5 bytes followed by its last 3 bytes (so it is always 8 bytes). The
///   result is `commit + "_" + os`, then, when `stem` or `mode_name` is non-empty, a space and the
///   non-empty ones of `stem` and `mode_name` joined by "_". Examples: ("4e086536", "lnx",
///   "maps/raindance_t2.ubdmap", "ctf") -> "4e086536_lnx raind_t2_ctf"; ("4e086536", "win",
///   "maps\\ubd_drop.ubdmap", "") -> "4e086536_win drop"; ("4e086536", "lnx",
///   "maps/ubd_rabbit_hole.ubdmap", "ffa") -> "4e086536_lnx rabbiole_ffa"; ("4e086536", "lnx",
///   "maps/ubdev_testbed.ubdmap", "roam") -> "4e086536_lnx testbed_roam"; ("4e086536", "lnx",
///   "maps/ubd_.ubdmap", "") -> "4e086536_lnx"; ("4e086536", "lnx", "", "tdm") ->
///   "4e086536_lnx tdm". `commit`, `os` and `mode_name` are copied unchanged. Pure.
[[nodiscard]] inline std::string buildStampLine(std::string_view commit, std::string_view os,
                                                std::string_view map_name,
                                                std::string_view mode_name) {
    std::string_view stem = map_name;
    std::size_t const slash = stem.find_last_of("/\\");
    if (slash != std::string_view::npos) stem.remove_prefix(slash + 1);
    constexpr std::string_view k_ext = ".ubdmap";
    if (stem.ends_with(k_ext)) stem.remove_suffix(k_ext.size());
    constexpr std::string_view k_dev_prefix = "ubdev_";
    constexpr std::string_view k_original_prefix = "ubd_";
    if (stem.starts_with(k_dev_prefix)) {
        stem.remove_prefix(k_dev_prefix.size());
    } else if (stem.starts_with(k_original_prefix)) {
        stem.remove_prefix(k_original_prefix.size());
    }
    constexpr std::size_t k_stem_head = 5;
    constexpr std::size_t k_stem_tail = 3;
    std::string stem_text(stem);
    if (stem.size() > k_stem_head + k_stem_tail) {
        stem_text =
            std::string(stem.substr(0, k_stem_head)).append(stem.substr(stem.size() - k_stem_tail));
    }
    std::string line;
    line.append(commit).append("_").append(os);
    if (stem_text.empty() && mode_name.empty()) return line;
    line.append(" ").append(stem_text);
    if (!stem_text.empty() && !mode_name.empty()) line.append("_");
    line.append(mode_name);
    return line;
}

}  // namespace unbound::app
