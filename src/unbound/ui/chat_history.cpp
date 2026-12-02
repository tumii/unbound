/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/chat_history.hpp"

namespace unbound::ui {

void recordSentLine(ChatHistory& history, std::string_view line) {
    history.browsing.reset();
    if (line.empty()) {
        return;
    }
    history.sent.emplace_back(line);
    if (history.sent.size() > k_chat_history_capacity) {
        history.sent.erase(history.sent.begin());
    }
}

std::string historyOlder(ChatHistory& history, std::string_view current) {
    if (history.sent.empty()) {
        return std::string{current};
    }
    if (!history.browsing) {
        history.draft = std::string{current};
        history.browsing = history.sent.size() - 1;
    } else if (*history.browsing > 0) {
        --*history.browsing;
    }
    return history.sent[*history.browsing];
}

std::string historyNewer(ChatHistory& history, std::string_view current) {
    if (!history.browsing) {
        return std::string{current};
    }
    if (*history.browsing + 1 < history.sent.size()) {
        ++*history.browsing;
        return history.sent[*history.browsing];
    }
    history.browsing.reset();
    return history.draft;
}

void endBrowsing(ChatHistory& history) { history.browsing.reset(); }

}  // namespace unbound::ui
