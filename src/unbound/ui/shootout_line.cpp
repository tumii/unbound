/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/shootout_line.hpp"

#include <algorithm>

namespace unbound::ui {

std::int64_t shootoutLinePosition(
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& lines, std::uint8_t team,
    std::uint64_t agent_id) {
    if (team >= lines.size()) return 0;
    std::vector<std::uint64_t> const& line = lines[team];
    auto const it = std::find(line.begin(), line.end(), agent_id);
    if (it == line.end()) return 0;
    return static_cast<std::int64_t>(it - line.begin()) + 1;
}

std::string shootoutLineText(std::string_view team_name, std::span<std::string const> names) {
    std::string text(team_name);
    text += ": ";
    if (names.empty()) {
        text += '-';
        return text;
    }
    std::size_t const shown = std::min(names.size(), k_shootout_strip_names);
    for (std::size_t i = 0; i < shown; ++i) {
        if (i != 0) text += " > ";
        text += names[i];
    }
    if (names.size() > shown) {
        text += " +";
        text += std::to_string(names.size() - shown);
    }
    return text;
}

}  // namespace unbound::ui
