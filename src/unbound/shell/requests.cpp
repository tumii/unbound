/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/requests.hpp"

#include <utility>

namespace unbound::shell {

namespace {

/// \brief Stamps `request` with `*counter`, advances the counter and stores it in `slot`.
template <typename Request>
void stampInto(std::uint64_t* counter, std::optional<Request>* slot, Request request) {
    request.request_id = (*counter)++;
    *slot = std::move(request);
}

}  // namespace

void issue(RequestState& ids, ShellRequests& out, RespawnRequest request) {
    stampInto(&ids.next_respawn, &out.respawn, std::move(request));
}

void issue(RequestState& ids, ShellRequests& out, TeamRequest request) {
    stampInto(&ids.next_team, &out.team, request);
}

void issue(RequestState& ids, ShellRequests& out, SuicideRequest request) {
    stampInto(&ids.next_suicide, &out.suicide, request);
}

void issue(RequestState& ids, ShellRequests& out, IdentityRequest request) {
    stampInto(&ids.next_identity, &out.identity, std::move(request));
}

void issue(RequestState& ids, ShellRequests& out, ChatRequest request) {
    stampInto(&ids.next_chat, &out.chat, std::move(request));
}

void issue(RequestState& ids, ShellRequests& out, VoiceRequest request) {
    stampInto(&ids.next_voice, &out.voice, request);
}

void issue(RequestState& ids, ShellRequests& out, PollActionRequest request) {
    stampInto(&ids.next_poll, &out.poll, request);
}

void issue(RequestState& ids, ShellRequests& out, ReplayRequest request) {
    stampInto(&ids.next_replay, &out.replay, request);
}

void issue(RequestState& ids, ShellRequests& out, PlaybackCommand request) {
    stampInto(&ids.next_playback, &out.playback, request);
}

void issue(RequestState& ids, ShellRequests& out, SpawnReleaseRequest request) {
    stampInto(&ids.next_spawn_release, &out.spawn_release, request);
}

void issue(RequestState& ids, ShellRequests& out, KillCamRequest request) {
    stampInto(&ids.next_killcam, &out.killcam, request);
}

void issue(RequestState& ids, ShellRequests& out, ConstraintRequest request) {
    stampInto(&ids.next_constraint, &out.constraint, request);
}

}  // namespace unbound::shell
