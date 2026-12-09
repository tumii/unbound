/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/world/map_flag_modes.hpp"

namespace unbound {

/// \brief Sorted, unique stems of every regular `*.map.ubd` file directly in `dir`; empty when the
///   directory does not exist or cannot be read.
/// \detail Not pure (reads the filesystem). A subdirectory whose own name happens to end in
///   `.map.ubd` is not a regular file and is skipped; a file whose name only contains the suffix
///   (`x.map.ubd.bak`) or ends in another one is not listed, and neither is a file named only the
///   suffix (`.map.ubd`, an empty stem). Callers discover once at session startup and keep the
///   returned vector -- never per-command I/O.
[[nodiscard]] std::vector<std::string> discoverMapNames(std::string const& dir);

/// \brief The file in a maps directory that lists the internal-testing-only map stems.
inline constexpr std::string_view k_internal_maps_file_name = "internal_maps.txt";

/// \brief The maps a session may offer: `all` discovered, `listed` the ones players see.
struct MapCatalog {
    std::vector<std::string> listed;  ///< `all` minus the internal stems, sorted ascending
    std::vector<std::string> all;     ///< every discovered stem, sorted ascending, unique
    /// The flag modes of each stem of `all` whose file head reads (discoverMapCatalog); a stem
    /// without an entry is unknown. makeMapCatalog leaves it empty.
    std::map<std::string, MapFlagModes, std::less<>> flag_modes;
};

/// \brief The stems an internal-maps manifest names, in first-occurrence order, duplicates
///   dropped. Pure.
/// \detail Lines end at '\n'. On each line, '#' and everything after it is a comment; the rest is
///   trimmed of ASCII whitespace (space, '\t', '\r', '\v', '\f'; so a trailing '\r' goes too);
///   an empty remainder is skipped, any other remainder is one stem, kept byte for byte (inner
///   spaces included). Empty text gives no stems.
[[nodiscard]] std::vector<std::string> parseInternalMapList(std::string_view text);

/// \brief The catalogue of `all_names` with `internal` taken out of the listed maps. Pure.
/// \detail `all` is `all_names` sorted ascending with duplicates removed; `listed` is `all`
///   without every name equal (byte for byte) to an entry of `internal`, order kept. An internal
///   entry that names no map has no effect.
[[nodiscard]] MapCatalog makeMapCatalog(std::vector<std::string> all_names,
                                        std::span<std::string const> internal);

/// \brief makeMapCatalog(discoverMapNames(dir),
/// parseInternalMapList(<dir>/k_internal_maps_file_name)).
/// \detail Not pure (reads the filesystem). A manifest that is missing, not a regular file or
///   unreadable counts as empty, so `listed == all`; a missing `dir` gives both empty.
///   `flag_modes` holds loadMapFlagModes(<dir>/<stem>.map.ubd) for every stem of `all` whose
///   head reads; a stem whose file throws has no entry. Callers discover once at session
///   startup, as for discoverMapNames.
[[nodiscard]] MapCatalog discoverMapCatalog(std::string const& dir);

}  // namespace unbound
