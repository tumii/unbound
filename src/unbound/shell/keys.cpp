/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/keys.hpp"

namespace unbound::shell {

bool matches(ResolvedKey const& binding, KeyCode key) {
    if (key == k_key_unknown) return false;
    return key == binding.keys[0] || key == binding.keys[1];
}

bool matchesButton(ResolvedKey const& binding, MouseButton button) {
    return (binding.mouse_mask & buttonMask(button)) != 0;
}

std::optional<char> voiceMenuKeyOf(KeyCode key,
                                   std::array<ResolvedKey, ui::k_voice_grid_size> const& grid) {
    for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
        if (matches(grid[i], key)) return ui::k_voice_grid_letters[i];
    }
    if (key >= k_key_1 && key <= k_key_9) return static_cast<char>('1' + (key - k_key_1));
    if (key == k_key_0) return '0';
    if (key == k_key_y) return 'Y';
    if (key == k_key_n) return 'N';
    return std::nullopt;
}

}  // namespace unbound::shell
