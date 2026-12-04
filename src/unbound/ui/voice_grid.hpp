/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <optional>

namespace unbound::ui {

/// \brief Number of voice-grid keys: 3 rows of 5.
inline constexpr std::size_t k_voice_grid_size = 15;
/// \brief Keys per grid row.
inline constexpr std::size_t k_voice_grid_columns = 5;

/// \brief The voice menu's canonical letter of each grid position, index row * 5 + column:
///   top row "QWERT", middle "ASDFG", bottom "ZXCVB" (the default key of each position).
inline constexpr std::array<char, k_voice_grid_size> k_voice_grid_letters{
    'Q', 'W', 'E', 'R', 'T', 'A', 'S', 'D', 'F', 'G', 'Z', 'X', 'C', 'V', 'B'};

/// \brief The grid index of canonical letter `letter`, the i with k_voice_grid_letters[i] ==
///   letter; nullopt for any char not in k_voice_grid_letters (digits, 'Y', 'N', lowercase,
///   '\0'). Pure.
[[nodiscard]] constexpr std::optional<std::size_t> voiceGridIndex(char letter) {
    for (std::size_t i = 0; i < k_voice_grid_size; ++i) {
        if (k_voice_grid_letters[i] == letter) return i;
    }
    return std::nullopt;
}

}  // namespace unbound::ui
