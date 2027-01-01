/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

namespace unbound {

/// \brief The flag layouts a map offers to modes: `one_flag`, a single team-0 (MERC) flag
///   (the rabbit and ftdm presets); `two_flag`, one flag per team 1 and 2 (ctf). Both false: no
///   flag mode. Authored as the manifest's "modes" list ("one_flag", "two_flag").
/// \detail The bake guarantees that a set `one_flag` comes with a team-0 flag stand that links no
///   zone and a set `two_flag` with a team-1 and a team-2 flag stand; a stand alone does not set a
///   mode.
struct MapFlagModes {
    bool one_flag = false;
    bool two_flag = false;
    [[nodiscard]] bool operator==(MapFlagModes const&) const = default;
};

/// \brief The file byte of `modes`: bit 0 one_flag, bit 1 two_flag, other bits 0. Pure.
[[nodiscard]] constexpr std::uint8_t flagModesByte(MapFlagModes modes) {
    return static_cast<std::uint8_t>((modes.one_flag ? 1U : 0U) | (modes.two_flag ? 2U : 0U));
}

/// \brief The modes `byte` encodes, or nullopt when any bit above bit 1 is set. Pure.
/// \detail flagModesFromByte(flagModesByte(m)) == m for all four values of m.
[[nodiscard]] constexpr std::optional<MapFlagModes> flagModesFromByte(std::uint8_t byte) {
    if ((byte & ~3U) != 0U) {
        return std::nullopt;
    }
    return MapFlagModes{.one_flag = (byte & 1U) != 0U, .two_flag = (byte & 2U) != 0U};
}

}  // namespace unbound
