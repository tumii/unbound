/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/command_grammar.hpp"

#include <algorithm>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/offered_modes.hpp"
#include "unbound/game/rule_settings.hpp"

namespace unbound {

CommandWord const* findCommandWord(std::string_view name) {
    auto const found = std::ranges::find(k_command_words, name, &CommandWord::name);
    return found == k_command_words.end() ? nullptr : &*found;
}

std::vector<std::string> commandModeNames() {
    std::vector<std::string> names;
    for (ModeKind const kind : k_all_mode_kinds) {
        if (isOfferedMode(kind)) names.emplace_back(modeName(kind));
    }
    for (ModePreset const& preset : k_mode_presets) {
        if (isOfferedMode(preset.kind)) names.emplace_back(preset.name);
    }
    return names;
}

}  // namespace unbound
