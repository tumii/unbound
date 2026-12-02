/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/time_scale.hpp"

namespace unbound::shell {

/// \brief The cross-thread requests of one frame. Each set field is published once, at the end
///   of the frame, to its session channel; an unset field publishes nothing.
struct ShellRequests {
    std::optional<RespawnRequest> respawn;
    std::optional<TeamRequest> team;
    std::optional<SuicideRequest> suicide;
    std::optional<IdentityRequest> identity;
    std::optional<ChatRequest> chat;
    std::optional<VoiceRequest> voice;
    std::optional<PollActionRequest> poll;
    std::optional<ReplayRequest> replay;
    std::optional<PlaybackCommand> playback;
    std::optional<SpawnReleaseRequest> spawn_release;
    std::optional<KillCamRequest> killcam;
    std::optional<ConstraintRequest> constraint;
    /// The new development time scale, set only on a frame that changed it (carries no id).
    std::optional<app::TimeScale> time_scale;
};

/// \brief The request id counters, one per request kind, each starting at 1 (id 0 means "never
///   requested" to the session threads, so it is never issued).
struct RequestState {
    std::uint64_t next_respawn = 1;
    std::uint64_t next_team = 1;
    std::uint64_t next_suicide = 1;
    std::uint64_t next_identity = 1;
    std::uint64_t next_chat = 1;
    std::uint64_t next_voice = 1;
    std::uint64_t next_poll = 1;
    std::uint64_t next_replay = 1;
    std::uint64_t next_playback = 1;
    std::uint64_t next_spawn_release = 1;
    std::uint64_t next_killcam = 1;
    std::uint64_t next_constraint = 1;
};

/// \brief Stamps `request` with the respawn kind's next id, advances that counter by one and
///   stores the stamped request in `out.respawn`.
/// \detail Whatever `request.request_id` held is overwritten. A second issue of the same kind
///   before `out` is published replaces the first (latest wins, as the session channel itself
///   does); both ids are consumed. Kinds never share a counter. The same holds for every overload
///   below, each on its own kind's counter and field.
void issue(RequestState& ids, ShellRequests& out, RespawnRequest request);
/// \brief Issues a team request on `ids.next_team` into `out.team` (see the RespawnRequest
///   overload).
void issue(RequestState& ids, ShellRequests& out, TeamRequest request);
/// \brief Issues a suicide request on `ids.next_suicide` into `out.suicide` (see the
///   RespawnRequest overload).
void issue(RequestState& ids, ShellRequests& out, SuicideRequest request);
/// \brief Issues an identity request on `ids.next_identity` into `out.identity` (see the
///   RespawnRequest overload).
void issue(RequestState& ids, ShellRequests& out, IdentityRequest request);
/// \brief Issues a chat request on `ids.next_chat` into `out.chat` (see the RespawnRequest
///   overload).
void issue(RequestState& ids, ShellRequests& out, ChatRequest request);
/// \brief Issues a voice request on `ids.next_voice` into `out.voice` (see the RespawnRequest
///   overload).
void issue(RequestState& ids, ShellRequests& out, VoiceRequest request);
/// \brief Issues a poll action on `ids.next_poll` into `out.poll` (see the RespawnRequest
///   overload).
void issue(RequestState& ids, ShellRequests& out, PollActionRequest request);
/// \brief Issues a replay request on `ids.next_replay` into `out.replay` (see the RespawnRequest
///   overload).
void issue(RequestState& ids, ShellRequests& out, ReplayRequest request);
/// \brief Issues a playback command on `ids.next_playback` into `out.playback` (see the
///   RespawnRequest overload).
void issue(RequestState& ids, ShellRequests& out, PlaybackCommand request);
/// \brief Issues a spawn release on `ids.next_spawn_release` into `out.spawn_release` (see the
///   RespawnRequest overload).
void issue(RequestState& ids, ShellRequests& out, SpawnReleaseRequest request);
/// \brief Issues a kill-cam request on `ids.next_killcam` into `out.killcam` (see the
///   RespawnRequest overload).
void issue(RequestState& ids, ShellRequests& out, KillCamRequest request);
/// \brief Issues a constraint request on `ids.next_constraint` into `out.constraint` (see the
///   RespawnRequest overload).
void issue(RequestState& ids, ShellRequests& out, ConstraintRequest request);

}  // namespace unbound::shell
