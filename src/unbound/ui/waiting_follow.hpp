/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/game/match_phase.hpp"

// The shootout auto-follow: while the local player waits for its turn, the spectator camera is
// flown to its team's fighter, until the player moves the camera itself. Pure, renderer-free.
namespace unbound::ui {

/// \brief The auto-follow's memory across frames.
struct WaitingFollowState {
    bool was_waiting = false;               ///< last frame's waiting_turn
    bool armed = false;                     ///< fly to the team's fighter when it can be shown
    std::optional<std::uint64_t> followed;  ///< the agent the auto-follow put the camera on
    [[nodiscard]] bool operator==(WaitingFollowState const&) const = default;
};

/// \brief One frame's facts for the auto-follow.
struct WaitingFollowInputs {
    bool waiting_turn = false;  ///< the view's local player waits for its turn
    bool camera_busy = false;   ///< a kill-cam, death zoom or highlight owns the camera
    MatchPhase phase = MatchPhase::k_warmup;     ///< the announced match phase
    std::optional<std::uint64_t> team_front;     ///< front of the local team's announced line
    bool front_has_body = false;                 ///< team_front is among the shown agents
    std::optional<std::uint64_t> camera_target;  ///< SpectatorCamera::target()
    bool camera_awaiting = false;                ///< SpectatorCamera::awaiting()
};

/// \brief Advances the auto-follow one frame; returns the agent to fly the spectator camera to
///   this frame (in the third-person view), or nullopt.
/// \detail In order:
///   1. !waiting_turn: the state resets to WaitingFollowState{} and the result is nullopt.
///   2. waiting_turn && !was_waiting (waiting begins): armed = true, followed = nullopt.
///      was_waiting = true.
///   3. followed set: when camera_target != followed, the player moved the camera (or it left
///      the agent): followed = nullopt, armed stays as it is. Else when camera_awaiting, the
///      followed fighter died or left: armed = true.
///   4. armed, !camera_busy, phase == k_live, team_front set, front_has_body and
///      team_front != followed: armed = false, followed = team_front, result team_front.
///   5. Otherwise nullopt.
///   So the camera goes to the team's fighter when waiting begins (once the kill-cam or zoom is
///   over) and to each next fighter while the player leaves it there; free-flying or picking
///   someone else (F6/F7, a click) ends that until waiting begins again. Pure.
[[nodiscard]] std::optional<std::uint64_t> stepWaitingFollow(WaitingFollowState& state,
                                                             WaitingFollowInputs const& in);

}  // namespace unbound::ui
