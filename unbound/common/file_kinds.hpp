/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace unbound {

/// \brief The family suffix every game file format ends in.
inline constexpr std::string_view k_ubd_suffix = ".ubd";
/// \brief A baked map file's suffix: "<stem>.map.ubd".
inline constexpr std::string_view k_map_file_suffix = ".map.ubd";
/// \brief A replay file's suffix: "<name>.replay.ubd".
inline constexpr std::string_view k_replay_file_suffix = ".replay.ubd";
/// \brief A camera track file's suffix: "<name>.track.ubd".
inline constexpr std::string_view k_track_file_suffix = ".track.ubd";

/// \brief The map file path a `map_path`-style value names.
/// \detail
///   - "" gives "".
///   - A value ending in k_map_file_suffix is returned unchanged, with or without a
///     directory, absolute or relative ("maps/ubd_drop.map.ubd", "/x/y.map.ubd", ".map.ubd").
///   - Any other value is a catalogue stem: "maps/" + value + k_map_file_suffix
///     ("ubd_drop" -> "maps/ubd_drop.map.ubd").
///   There is no special case for any other suffix: "maps/x.ubdmap" gives
///   "maps/maps/x.ubdmap.map.ubd", which names no file. Idempotent:
///   mapFilePath(mapFilePath(v)) == mapFilePath(v) for every v. Pure.
[[nodiscard]] inline std::string mapFilePath(std::string_view value) {
    if (value.empty() || value.ends_with(k_map_file_suffix)) {
        return std::string(value);
    }
    std::string path = "maps/";
    path += value;
    path += k_map_file_suffix;
    return path;
}

/// \brief The catalogue stem of a map file path: the text after the last '/' or '\\' (all of
///   `path` without either), without a trailing k_map_file_suffix.
/// \detail "maps/ubd_cave.map.ubd" -> "ubd_cave"; "maps\\ubd_drop.map.ubd" -> "ubd_drop";
///   "/abs/dir/x.map.ubd" -> "x"; "ubd_drop" -> "ubd_drop"; "" -> ""; ".map.ubd" -> "";
///   "a.map.ubdx" -> "a.map.ubdx"; "maps/x.ubdmap" -> "x.ubdmap". Only the one trailing suffix is
///   removed ("x.map.ubd.map.ubd" -> "x.map.ubd"). For every stem s that contains no '/' or '\\'
///   and does not end in k_map_file_suffix: mapStemOfPath(mapFilePath(s)) == s. The result views
///   into `path`, so it is valid as long as `path`'s storage is. Pure.
[[nodiscard]] constexpr std::string_view mapStemOfPath(std::string_view path) {
    std::size_t const slash = path.find_last_of("/\\");
    std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    if (name.ends_with(k_map_file_suffix)) {
        name.remove_suffix(k_map_file_suffix.size());
    }
    return name;
}

}  // namespace unbound
