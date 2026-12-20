/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent.hpp"

// The session threads' rules for the local player's deaths --
// counting them with their cause, remembering a pending suicide request, and the kill-cam a death
// should start. Pure, SDL-free; each session thread main owns one tracker.
namespace unbound {
namespace app {

/// \brief One session thread's record of the local player's deaths: the published `view`, whether
///   a suicide request for the local agent was applied and awaits its kill
///   (`ego_suicide_requested`, set by the thread itself), and whether the local agent had a body at
///   the last `observeBody`.
struct LocalDeathTracker {
    LocalDeathView view;
    bool ego_suicide_requested = false;
    bool had_body = false;

    /// \brief Classifies `event` for `local_agent`: `localDeathCause(event, local_agent,
    ///   ego_suicide_requested)`.
    /// \detail A kill of the local agent (a cause) adds one to `view.count`, sets `view.cause` to
    ///   it and clears `ego_suicide_requested`, so one request classifies exactly one kill as
    ///   `k_suicide`. Any other event (another kind, another victim) changes nothing and returns
    ///   nullopt.
    [[nodiscard]] std::optional<DeathCause> observe(MatchEventData const& event,
                                                    std::uint64_t local_agent);

    /// \brief Records whether the local agent has a body now. A fresh body (`has_body` after no
    ///   body at the previous call, or at the first call with `had_body` still false) clears
    ///   `ego_suicide_requested` -- a request that never became a kill does not outlive the next
    ///   life. A body that persists or disappears leaves it; `had_body` becomes `has_body`.
    ///   Callers pass whether the local agent has a body for which bodyStartsLife holds.
    void observeBody(bool has_body);
};

/// \brief Whether `agent` counts as a body for LocalDeathTracker::observeBody: false while it is
///   held until release (`spawn.hold_until_release` and `live.vitals.spawn_hold_remaining_ns >
///   0`, the body a death is answered with), true otherwise (a live body, a timed hold, the flag
///   with a hold of 0). Pure.
[[nodiscard]] bool bodyStartsLife(PlayerState const& agent);

/// \brief A kill of the local player that should start a kill-cam on the next publish: whose
///   first person replays, the recording time the kill event entered the buffer, how much before
///   it replays (> 0), the death's cause and the kill's `MatchEventData::detail` (the raw
///   `WeaponType` byte, or k_kill_detail_melee / _environment / _collision / _crater).
struct PendingKillCam {
    std::uint64_t viewer_id = 0;
    NanosecondI64 death_time{};
    NanosecondI64 lead{};
    DeathCause cause = DeathCause::k_killed;
    std::uint8_t kill_detail = 0;
};

/// \brief The kill-cam a kill `event` of the local player with `cause` should start, for a session
///   with the respawn delay (spawn hold) `respawn_delay` and the live buffer's head `head`.
/// \detail When `kill_cam` is on, `killCamViewer` has a value (not for `k_suicide`; the killer
///   for `k_killed`, the victim itself for `k_crater`) and the lead is positive (none for a
///   respawn delay of 1 s or less):
///   `{*killCamViewer(cause, event), head, killCamLead(respawn_delay), cause, event.detail}`;
///   nullopt otherwise. Pure.
/// \pre `respawn_delay >= 0`.
[[nodiscard]] std::optional<PendingKillCam> pendingKillCamFor(DeathCause cause,
                                                              MatchEventData const& event,
                                                              bool kill_cam,
                                                              NanosecondI64 respawn_delay,
                                                              NanosecondI64 head);

}  // namespace app
}  // namespace unbound
