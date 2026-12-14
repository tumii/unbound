/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_replay.hpp"

#include <chrono>
#include <cstdio>
#include <exception>
#include <optional>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/world/chat.hpp"

namespace unbound {

std::int64_t nowUnixSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string runReplayRequest(replay::RecordingSession& replay, ReplayRequestKind kind) {
    std::string line;
    if (kind == ReplayRequestKind::k_save_ring) {
        try {
            line = "saved " + replay.saveRing(nowUnixSeconds());
        } catch (std::exception const& e) {
            line = e.what();
        }
    } else if (std::optional<std::string> const saved = replay.stop()) {
        line = "saved " + *saved;
    } else {
        try {
            line = "recording to " + replay.start(std::nullopt, nowUnixSeconds());
        } catch (std::exception const& e) {
            line = std::string("recording failed: ") + e.what();
        }
    }
    return sanitizeChatText(line);
}

std::string runRecordCommand(replay::RecordingSession& replay, RecordCommand const& command) {
    std::string line;
    if (command.action == RecordCommand::Action::k_start) {
        try {
            line = "recording to " + replay.start(command.fidelity, nowUnixSeconds());
        } catch (std::exception const& e) {
            line = std::string("recording failed: ") + e.what();
        }
    } else if (std::optional<std::string> const saved = replay.stop()) {
        line = "saved " + *saved;
    }
    return line.empty() ? line : sanitizeChatText(line);
}

ChatLine clientReplayKeyLine(replay::RecordingSession& replay, ReplayRequestKind kind,
                             bool map_begun) {
    std::string text = map_begun ? runReplayRequest(replay, kind) : "no map announced yet";
    return ChatLine{k_server_chat_agent_id, ChatScope::k_all, std::move(text)};
}

void setClientReplayViewer(replay::RecordingSession& replay, std::uint64_t local_id) {
    if (local_id == k_unspawned_agent_id) {
        replay.clearClientViewer();
    } else {
        replay.clientViewer(local_id);
    }
}

void beginReplayMap(replay::RecordingSession& replay, std::string const& stem,
                    char const* log_tag) {
    try {
        replay.beginMap(stem, nowUnixSeconds());
    } catch (std::exception const& e) {
        std::printf("[%s] recording failed: %s\n", log_tag, e.what());
    }
}

void restartReplayMap(replay::RecordingSession& replay, std::string const& stem,
                      char const* log_tag) {
    try {
        replay.restartMap(stem, nowUnixSeconds());
    } catch (std::exception const& e) {
        std::printf("[%s] recording failed: %s\n", log_tag, e.what());
    }
}

}  // namespace unbound
