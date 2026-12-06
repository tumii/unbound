/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string_view>

// Which chat lines the flood cooldown judges: the one predicate the server and the client share.
namespace unbound {

/// \brief Whether the chat flood cooldown (world/chat_rate.hpp) judges the line `raw`: false for a
///   line the server runs as a command, true for every other line.
/// \detail Exactly `!isChatCommand(sanitizeChatText(raw))`: the server sanitizes a line before it
///   decides whether it is a command, so the client and the server must judge the sanitized text.
///   Classes:
///   - a command line ("/y", "\\help", "!force map drop", "  /n" with leading spaces): false;
///   - a line that is a command only after sanitizing (a control byte between the prefix and the
///     first letter, "/\x01y"): false;
///   - ordinary chat ("hi", "hi /map", "/ hi", "/1", "!!!", a lone "/"): true;
///   - an empty or whitespace-only text: true (callers drop empty lines before asking).
///   Pure.
[[nodiscard]] bool chatLineRated(std::string_view raw);

}  // namespace unbound
