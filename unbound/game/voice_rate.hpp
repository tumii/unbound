/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "unbound/game/voice_line.hpp"

namespace unbound {
inline namespace game {

/// \brief How long (ns) the speaker of `state` must wait at `now_ns` before a line is admitted;
///   0 when one is admitted now.
/// \detail An entry t is in the window when t <= now_ns and now_ns - t < k_voice_rate_window_ns
///   (an entry later than now_ns is expired: the world clock restarted). Fewer than
///   k_voice_rate_max_lines entries in the window: 0. Otherwise the oldest of the in-window
///   entries t0 gives t0 + k_voice_rate_window_ns - now_ns (> 0). Pure.
[[nodiscard]] inline std::int64_t voiceRateWaitNs(VoiceRateState const& state,
                                                  std::int64_t now_ns) {
    std::size_t in_window = 0;
    std::int64_t oldest = now_ns;
    for (std::int64_t const said_at : state.said_at_ns) {
        if (said_at > now_ns || now_ns - said_at >= k_voice_rate_window_ns) continue;
        ++in_window;
        oldest = std::min(oldest, said_at);
    }
    if (in_window < k_voice_rate_max_lines) return 0;
    return oldest + k_voice_rate_window_ns - now_ns;
}

/// \brief Records a line admitted at `now_ns`: drops every entry outside the window (as in
///   voiceRateWaitNs), appends now_ns, then keeps only the newest k_voice_rate_max_lines.
/// \pre voiceRateWaitNs(state, now_ns) == 0 (the caller admits only then).
inline void recordVoiceLine(VoiceRateState& state, std::int64_t now_ns) {
    std::erase_if(state.said_at_ns, [now_ns](std::int64_t said_at) {
        return said_at > now_ns || now_ns - said_at >= k_voice_rate_window_ns;
    });
    state.said_at_ns.push_back(now_ns);
    if (state.said_at_ns.size() > k_voice_rate_max_lines) {
        state.said_at_ns.erase(
            state.said_at_ns.begin(),
            state.said_at_ns.end() - static_cast<std::ptrdiff_t>(k_voice_rate_max_lines));
    }
}

}  // namespace game
}  // namespace unbound
