/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "src/unbound/replay/playback_clock.hpp"
#include "unbound/common/units.hpp"

// A live thread's spooling state (data leaf): the live/spooled/kill-cam state the session feed's
// spooling functions step.
namespace unbound {

/// \brief The kill-cam part of a spooled state: where it ends on its own, when the fatal shot was
///   fired and whether the player has interacted with it.
/// \todo ISSUE 26-09-30-37 Spooling untested paths and unmeasured tick cost
struct KillCamSpool {
    /// The recording time the kill-cam ends at without interaction (death + k_killcam_tail_ns).
    NanosecondI64 end{};
    /// Set by the first playback command or `interactKillCam`; an interacted kill-cam never ends
    /// on its own and its speed is the player's.
    bool interacted = false;
    /// The recording time of the fatal shot (`fatalShotTime`; the death time when there is none);
    /// never after `end - k_killcam_tail_ns`.
    NanosecondI64 shot_time{};
};

/// \brief A live thread's spooling state: live when
///   `clock` is empty, spooled (showing the rewind buffer at the clock's position) otherwise;
///   a spooled state with `killcam` set is a kill-cam.
struct SpoolState {
    std::optional<replay::PlaybackClock> clock;
    /// Set only together with `clock`.
    std::optional<KillCamSpool> killcam;
    /// True only in the state returned by the `nextSpoolState` step that ended a kill-cam on its
    /// own (its end reached without interaction, or the buffer restarted under it); false in every
    /// other state.
    bool killcam_ended = false;
};

}  // namespace unbound
