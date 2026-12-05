/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/waiting_follow.hpp"

namespace unbound::ui {

std::optional<std::uint64_t> stepWaitingFollow(WaitingFollowState& state,
                                               WaitingFollowInputs const& in) {
    if (!in.waiting_turn) {
        state = WaitingFollowState{};
        return std::nullopt;
    }
    if (!state.was_waiting) {
        state.armed = true;
        state.followed = std::nullopt;
    }
    state.was_waiting = true;
    if (state.followed.has_value()) {
        if (in.camera_target != state.followed) {
            state.followed = std::nullopt;
        } else if (in.camera_awaiting) {
            state.armed = true;
        }
    }
    if (state.armed && !in.camera_busy && in.phase == MatchPhase::k_live &&
        in.team_front.has_value() && in.front_has_body && in.team_front != state.followed) {
        state.armed = false;
        state.followed = in.team_front;
        return in.team_front;
    }
    return std::nullopt;
}

}  // namespace unbound::ui
