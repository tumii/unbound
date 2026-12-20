/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_death.hpp"

#include "src/unbound/shell/killcam.hpp"

namespace unbound::app {

std::optional<DeathCause> LocalDeathTracker::observe(MatchEventData const& event,
                                                     std::uint64_t local_agent) {
    std::optional<DeathCause> const cause =
        localDeathCause(event, local_agent, ego_suicide_requested);
    if (cause) {
        ++view.count;
        view.cause = *cause;
        ego_suicide_requested = false;
    }
    return cause;
}

void LocalDeathTracker::observeBody(bool has_body) {
    if (has_body && !had_body) ego_suicide_requested = false;
    had_body = has_body;
}

bool bodyStartsLife(PlayerState const& agent) {
    return !(agent.spawn.hold_until_release &&
             toNanos(agent.live.vitals.spawn_hold_remaining_ns) > 0);
}

std::optional<PendingKillCam> pendingKillCamFor(DeathCause cause, MatchEventData const& event,
                                                bool kill_cam, NanosecondI64 respawn_delay,
                                                NanosecondI64 head) {
    if (!kill_cam) return std::nullopt;
    std::optional<std::uint64_t> const viewer = killCamViewer(cause, event);
    NanosecondI64 const lead = killCamLead(respawn_delay);
    if (!viewer || toNanos(lead) <= 0) return std::nullopt;
    return PendingKillCam{*viewer, head, lead, cause, event.detail};
}

}  // namespace unbound::app
