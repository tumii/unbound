/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "unbound/state/spectator_list.hpp"

// The spectators group of the Tab scoreboard as text: its label, its lines of names and how many
// rows it takes. Pure and ImGui-free; render/hud_common draws it.
namespace unbound::ui {

/// \brief Names in one line of the open group.
inline constexpr std::size_t k_spectator_names_per_line = 3;
/// \brief The most lines the open group shows under its label.
inline constexpr std::size_t k_spectator_max_lines = 6;

/// \brief The group's first line: "+ Spectators: <total>" closed, "- Spectators: <total>" open.
///   Pure.
[[nodiscard]] inline std::string spectatorGroupLabel(std::uint8_t total, bool open) {
    return std::string(open ? "- " : "+ ") + "Spectators: " + std::to_string(total);
}

/// \brief The open group's cells, line by line. Pure.
/// \detail With cells = k_spectator_names_per_line * k_spectator_max_lines: when `list.total` is at
///   most `cells` and every one of them is named (names.size() == total), all names in order.
///   Otherwise the first min(names.size(), cells - 1) names, then one cell
///   "+<total - names shown> more". Every line but the last has k_spectator_names_per_line cells;
///   no line is empty. `total` 0: no lines. Names are copied byte for byte.
/// \pre list.names.size() <= list.total.
[[nodiscard]] inline std::vector<std::vector<std::string>> spectatorGroupLines(
    SpectatorList const& list) {
    constexpr std::size_t k_cells = k_spectator_names_per_line * k_spectator_max_lines;
    std::size_t const total = list.total;
    bool const everyone_fits = total <= k_cells && list.names.size() == total;
    std::size_t const shown = everyone_fits ? total : std::min(list.names.size(), k_cells - 1);

    std::vector<std::vector<std::string>> lines;
    auto const add_cell = [&lines](std::string cell) {
        if (lines.empty() || lines.back().size() == k_spectator_names_per_line) {
            lines.emplace_back();
        }
        lines.back().push_back(std::move(cell));
    };
    for (std::size_t i = 0; i < shown; ++i) add_cell(list.names[i]);
    if (!everyone_fits) add_cell("+" + std::to_string(total - shown) + " more");
    return lines;
}

/// \brief How many text rows the group takes: 0 when `list.total` is 0, 1 closed,
///   1 + spectatorGroupLines(list).size() open. Pure.
/// \pre as spectatorGroupLines.
[[nodiscard]] inline std::size_t spectatorGroupRows(SpectatorList const& list, bool open) {
    if (list.total == 0) return 0;
    return open ? 1 + spectatorGroupLines(list).size() : 1;
}

}  // namespace unbound::ui
