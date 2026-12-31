/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <memory>
#include <optional>
#include <string>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/game/match_phase.hpp"

// The end-of-match summary screen across frames: which summary it shows, whether it is open
// (passive, input-transparent) or focused (modal), when it opens and closes by itself, and when it
// draws.
namespace unbound::shell {

/// \brief The summary screen across frames.
struct MatchSummaryScreenState {
    std::shared_ptr<MatchSummaryTag const> latest_match;  ///< newest k_match seen
    std::shared_ptr<MatchSummaryTag const> latest_map;    ///< newest k_map seen
    std::shared_ptr<MatchSummaryTag const> shown;         ///< what the screen shows
    bool open = false;
    bool focused = false;  ///< implies open
    std::optional<MatchPhase> last_phase;
    std::string map_name;
    bool highlight_shown = false;  ///< the cameras follow a highlight viewer
};

/// \brief Whether two tags carry the same summary: equal kind, round_index and tick. Null equals
///   only null. Pure.
[[nodiscard]] bool sameSummary(MatchSummaryTag const* a, MatchSummaryTag const* b);

/// \brief Folds this frame's view into `state`, in order:
///   1. A `view.session.map_name` different from `state.map_name` resets the state to its default
///      and stores the name.
///   2. A frame showing a highlight, a kill-cam or the spooled past of a live buffer skips the
///      rest (nothing else changes, `last_phase` included).
///   3. A tag in `view.match_summary` / `view.map_summary` that is not sameSummary as
///      latest_match / latest_map replaces it; when either replaced, `shown` is the new tag (the
///      map one when both are new this frame) and `open` becomes true.
///   4. When `last_phase` is set and not k_live and `view.match.phase` is k_live, the screen
///      closes (open and focused false). `last_phase` then becomes `view.match.phase`.
/// \detail Step 2's skip: `view.highlight.active`, `view.killcam.active`, or
///   `view.replay_playback.active && view.replay_playback.live && !view.replay_playback.at_live`.
///   A live-buffer view at live (a watching spectator's live frames) and a `--replay` view
///   (playback active, not live) are observed. Step 3 keeps `focused` as it was.
void observeMatchSummaries(MatchSummaryScreenState& state, SessionView const& view);

/// \brief The summary key: closed -> open and focused on the newer of latest_match / latest_map
///   by summary.tick (latest_map on equal ticks, the only one when one is null), no change when
///   both are null; open and not focused -> focused; focused -> closed (open and focused false).
///   `shown` changes only on the closed -> open step.
void toggleMatchSummary(MatchSummaryScreenState& state);

/// \brief Closes the screen: open and focused false; everything else kept.
void closeMatchSummary(MatchSummaryScreenState& state);

/// \brief The frame facts the draw gate reads.
struct SummaryDrawGates {
    /// The Tab board or the large scoreboard covers the screen: Tab is held and its press did not
    /// open or close the large scoreboard, or the large scoreboard is open.
    bool tab_held = false;
    bool settings_open = false;
    bool loadout_screen_open = false;
    bool chat_open = false;
    AppMode app_mode = AppMode::k_playing;
    bool after_death_view = false;  ///< a kill-cam or the death cam's own pose is on
    bool highlight_active = false;  ///< a highlight replay runs
};

/// \brief Whether the screen draws this frame: `state.open`, `state.shown` non-null, and none of
///   tab_held, settings_open, loadout_screen_open, chat_open, after_death_view, highlight_active,
///   with app_mode == k_playing. Pure.
[[nodiscard]] bool matchSummaryDrawn(MatchSummaryScreenState const& state,
                                     SummaryDrawGates const& gates);

/// \brief The camera request of a highlight: `view.highlight.active` and not
///   `state.highlight_shown` -> k_enter_killcam with `killcam_viewer = view.highlight.viewer_id`,
///   and highlight_shown becomes true; not active and highlight_shown -> k_leave_killcam, and
///   highlight_shown becomes false; otherwise k_none.
[[nodiscard]] CameraRequest highlightCameraRequest(MatchSummaryScreenState& state,
                                                   SessionView const& view);

}  // namespace unbound::shell
