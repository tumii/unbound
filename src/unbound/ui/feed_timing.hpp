/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The one schedule the chat log and the event log fade on. Plain data, no dependencies.
namespace unbound::ui {

/// \brief How long a chat or event-log line stays fully opaque after it arrives, in seconds.
inline constexpr double k_feed_line_hold_s = 12.0;
/// \brief How long a chat or event-log line then takes to fade to nothing, in seconds.
inline constexpr double k_feed_line_fade_s = 3.0;

}  // namespace unbound::ui
