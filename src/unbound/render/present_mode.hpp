/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound::render {

/// \brief How the swapchain presents frames: kept free of SDL so the choice is testable.
enum class PresentMode : std::uint8_t {
    k_vsync,     ///< waits for the display's vertical blank; always available
    k_mailbox,   ///< newest frame replaces the queued one at vertical blank: no tearing, no wait
    k_immediate  ///< presents at once: may tear, no wait
};

/// \brief The present mode for the player's `vsync` choice and what the driver supports.
/// \detail `vsync` true -> k_vsync whatever is supported. `vsync` false -> k_mailbox when
///   `mailbox_supported`, else k_immediate when `immediate_supported`, else k_vsync (the
///   always-available fallback). Pure, constexpr.
[[nodiscard]] constexpr PresentMode presentModeFor(bool vsync, bool mailbox_supported,
                                                   bool immediate_supported) {
    if (vsync) {
        return PresentMode::k_vsync;
    }
    if (mailbox_supported) {
        return PresentMode::k_mailbox;
    }
    if (immediate_supported) {
        return PresentMode::k_immediate;
    }
    return PresentMode::k_vsync;
}

}  // namespace unbound::render
