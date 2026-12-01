/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The chat field's sent-line history: Up and Down walk the lines this client sent, the unsent
// draft is kept while browsing. Pure.
namespace unbound::ui {

/// \brief How many sent lines the chat field remembers.
inline constexpr std::size_t k_chat_history_capacity = 32;

/// \brief The lines this client sent from its chat field, oldest first, and the Up/Down
///   browsing position.
struct ChatHistory {
    std::vector<std::string> sent;        ///< oldest first, at most k_chat_history_capacity
    std::optional<std::size_t> browsing;  ///< index into `sent` the field shows; unset: editing
    std::string draft;                    ///< the field's text when browsing began
};

/// \brief Records `line` as the newest sent line and ends browsing.
/// \detail An empty `line` is not recorded (browsing still ends). Any other line is appended, also
///   when it equals the newest one; beyond k_chat_history_capacity the oldest line is dropped.
void recordSentLine(ChatHistory& history, std::string_view line);

/// \brief Up: the text the field shows after the key, given its text `current` now.
/// \detail `sent` empty: `current`, nothing changes. Not browsing: `draft = current`, browsing
///   becomes the newest index, that line is returned. Browsing at index i > 0: i - 1 (the line
///   sent before). At index 0: stays there and returns sent[0]. A recalled line edited in the
///   field is not stored: leaving it and coming back shows the line as sent.
[[nodiscard]] std::string historyOlder(ChatHistory& history, std::string_view current);

/// \brief Down: the text the field shows after the key, given its text `current` now.
/// \detail Not browsing: `current`, nothing changes. Browsing at i below the newest index: i + 1.
///   At the newest index: browsing ends and `draft` is returned (the unsent line, possibly empty).
[[nodiscard]] std::string historyNewer(ChatHistory& history, std::string_view current);

/// \brief Ends browsing; `sent` and its order are kept (the field was opened or closed).
void endBrowsing(ChatHistory& history);

}  // namespace unbound::ui
