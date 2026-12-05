/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/match_summary.hpp"

#include <memory>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/game/match_phase.hpp"

namespace unbound::shell {

bool sameSummary(MatchSummaryTag const* a, MatchSummaryTag const* b) {
    if (a == nullptr || b == nullptr) return a == b;
    return a->summary.kind == b->summary.kind && a->summary.round_index == b->summary.round_index &&
           a->summary.tick == b->summary.tick;
}

void observeMatchSummaries(MatchSummaryScreenState& state, SessionView const& view) {
    if (view.session.map_name != state.map_name) {
        state = MatchSummaryScreenState{};
        state.map_name = view.session.map_name;
    }
    if (view.highlight.active || view.killcam.active ||
        (view.replay_playback.active && view.replay_playback.live &&
         !view.replay_playback.at_live)) {
        return;
    }
    bool const new_match = view.match_summary != nullptr &&
                           !sameSummary(view.match_summary.get(), state.latest_match.get());
    bool const new_map =
        view.map_summary != nullptr && !sameSummary(view.map_summary.get(), state.latest_map.get());
    if (new_match) {
        state.latest_match = view.match_summary;
        state.shown = view.match_summary;
    }
    if (new_map) {
        state.latest_map = view.map_summary;
        state.shown = view.map_summary;
    }
    if (new_match || new_map) state.open = true;
    if (state.last_phase.has_value() && *state.last_phase != MatchPhase::k_live &&
        view.match.phase == MatchPhase::k_live) {
        closeMatchSummary(state);
    }
    state.last_phase = view.match.phase;
}

void toggleMatchSummary(MatchSummaryScreenState& state) {
    if (state.focused) {
        closeMatchSummary(state);
        return;
    }
    if (state.open) {
        state.focused = true;
        return;
    }
    std::shared_ptr<MatchSummaryTag const> pick = state.latest_map;
    if (pick == nullptr ||
        (state.latest_match != nullptr && state.latest_match->summary.tick > pick->summary.tick)) {
        pick = state.latest_match;
    }
    if (pick == nullptr) return;
    state.shown = pick;
    state.open = true;
    state.focused = true;
}

void closeMatchSummary(MatchSummaryScreenState& state) {
    state.open = false;
    state.focused = false;
}

bool matchSummaryDrawn(MatchSummaryScreenState const& state, SummaryDrawGates const& gates) {
    return state.open && state.shown != nullptr && !gates.tab_held && !gates.settings_open &&
           !gates.loadout_screen_open && !gates.chat_open && !gates.after_death_view &&
           !gates.highlight_active && gates.app_mode == AppMode::k_playing;
}

CameraRequest highlightCameraRequest(MatchSummaryScreenState& state, SessionView const& view) {
    CameraRequest request;
    if (view.highlight.active && !state.highlight_shown) {
        request.kind = CameraRequest::Kind::k_enter_killcam;
        request.killcam_viewer = view.highlight.viewer_id;
        state.highlight_shown = true;
    } else if (!view.highlight.active && state.highlight_shown) {
        request.kind = CameraRequest::Kind::k_leave_killcam;
        state.highlight_shown = false;
    }
    return request;
}

}  // namespace unbound::shell
