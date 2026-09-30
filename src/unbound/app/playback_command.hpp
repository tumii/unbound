#pragma once

#include <cstdint>

// PLAN-replay-playback's playback key press, as plain data: the replay thread (replay_thread.hpp)
// and, since PLAN-live-spooling, the live client and host threads (session.hpp) read it.
namespace unbound {

/// \brief What one playback key press asks for (PlaybackClock's operations).
enum class PlaybackCommandKind : std::uint8_t {
    k_faster,
    k_slower,
    k_reset,
    k_toggle_pause,
    k_jump_by,
    k_jump_to,
    k_set_speed,
};

/// \brief One playback key press (or HUD click/drag); acted on once per new `request_id` (0 =
///   none), the same request-id pattern as ReplayRequest. `ns` is the delta for k_jump_by and the
///   recording time for k_jump_to; unused otherwise. `percent` is the requested speed for
///   k_set_speed (the spectator HUD's speed bar, developer playtest 2026-09-30), snapped by
///   `PlaybackClock::setSpeed`; unused otherwise.
struct PlaybackCommand {
    std::uint64_t request_id = 0;
    PlaybackCommandKind kind = PlaybackCommandKind::k_toggle_pause;
    std::int64_t ns = 0;
    int percent = 100;
};

}  // namespace unbound
