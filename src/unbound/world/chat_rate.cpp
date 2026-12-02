/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/chat_rate.hpp"

#include <algorithm>
#include <cassert>

namespace unbound {

std::int64_t chatCooldownRemainingNs(ChatCooldown const& state, std::int64_t now_ns) {
    if (!state.last_line_ns) return 0;
    return std::max<std::int64_t>(0, *state.last_line_ns + state.cooldown_ns - now_ns);
}

bool tryChatLine(ChatCooldown& state, std::int64_t now_ns, std::int64_t tolerance_ns) {
    assert(tolerance_ns >= 0);
    if (!state.last_line_ns) {
        state.last_line_ns = now_ns;
        state.cooldown_ns = k_chat_base_cooldown_ns;
        return true;
    }
    std::int64_t const cooldown = state.cooldown_ns;
    std::int64_t const elapsed =
        std::max<std::int64_t>(0, now_ns - *state.last_line_ns) + tolerance_ns;
    if (elapsed < cooldown) return false;
    state.cooldown_ns = elapsed < 2 * cooldown ? std::min(2 * cooldown, k_chat_max_cooldown_ns)
                                               : k_chat_base_cooldown_ns;
    state.last_line_ns = now_ns;
    return true;
}

}  // namespace unbound
