/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The recording threads' replay helpers: the replay key action and its client chat line, the
// `/record` command, the map start, the client viewer and the Unix-seconds stamp.

#include <cstdint>
#include <string>

#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/world/chat.hpp"

namespace unbound {

/// \brief Whole seconds since the Unix epoch (UTC), the wall-clock stamp a replay file's header and
///   name carry; the only clock the replay code sees.
[[nodiscard]] std::int64_t nowUnixSeconds();

/// \brief Acts on one replay key press against `replay` and returns the line reporting it.
/// \detail k_toggle_recording: a running recording stops ("saved <name>"), otherwise one starts at
///   the configured fidelity ("recording to <name>", or "recording failed: <what>"). k_save_ring:
///   RecordingSession::saveRing ("saved <name>", or the thrown text alone, e.g. "replay ring is
///   off"). The line is chat-sanitized (control bytes dropped, at most k_max_chat_text_bytes).
/// \pre `replay.beginMap` was called.
[[nodiscard]] std::string runReplayRequest(replay::RecordingSession& replay,
                                           ReplayRequestKind kind);

/// \brief Runs one accepted `/record` command and returns the line reporting it.
/// \detail k_start: `replay.start(command.fidelity, nowUnixSeconds())` -> "recording to <name>", or
///   "recording failed: <what>" when that throws a std::exception. k_stop: `replay.stop()` ->
///   "saved <name>", or "" when nothing was recording. A non-empty line is chat-sanitized like
///   runReplayRequest's.
/// \pre `replay.beginMap` was called.
[[nodiscard]] std::string runRecordCommand(replay::RecordingSession& replay,
                                           RecordCommand const& command);

/// \brief A joined client's answer to one replay key press, as the local chat line it shows.
/// \detail With `map_begun`, the line is runReplayRequest(replay, kind) (a failure included, e.g.
///   "recording failed: <what>" or "replay ring is off"); without, it is "no map announced yet"
///   and `replay` is untouched. The line comes from k_server_chat_agent_id in ChatScope::k_all,
///   as the host's own replies to its replay keys and to /record do.
[[nodiscard]] ChatLine clientReplayKeyLine(replay::RecordingSession& replay, ReplayRequestKind kind,
                                           bool map_begun);

/// \brief Points the client recording's viewer at `local_id`, or clears it for the unspawned
///   sentinel (a bodiless joiner has no view to follow; the recording shows a free camera).
void setClientReplayViewer(replay::RecordingSession& replay, std::uint64_t local_id);

/// \brief `replay.beginMap(stem, nowUnixSeconds())`, logging an auto-record file that cannot be
///   created as "[<log_tag>] recording failed: <what>" instead of throwing.
/// \pre log_tag is a non-null, NUL-terminated string.
void beginReplayMap(replay::RecordingSession& replay, std::string const& stem, char const* log_tag);

/// \brief `replay.restartMap(stem, nowUnixSeconds())`, logging a file that cannot be created as
///   "[<log_tag>] recording failed: <what>" instead of throwing.
/// \pre log_tag is a non-null, NUL-terminated string.
void restartReplayMap(replay::RecordingSession& replay, std::string const& stem,
                      char const* log_tag);

}  // namespace unbound
