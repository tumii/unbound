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

}  // namespace unbound::shell
