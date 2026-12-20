/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"

namespace unbound::app {

/// \brief What the match HUD view needs besides the match state.
struct MatchHudContext {
    /// False hides the whole view (the tutorial before it shows teams).
    bool allowed = true;
    /// The local player watches as a spectator, outside a kill cam and the death cam's own pose.
    bool spectating = false;
    /// Now, on the clock `MatchEventTag::received_at_ns` was stamped with.
    std::int64_t now_ns = 0;
    /// The flags in view; the view gets one `FlagStatusView` per entry, same order.
    std::span<FlagState const> flags;
    /// The local body, or null without one. Nullable and non-owning.
    PlayerState const* ego = nullptr;
    /// Every other body in view.
    std::span<PlayerState const> others;
    /// The scoreboard rows in view (any order); only `agent_id`, `score` and `present` are read.
    std::span<PlayerScore const> scores;
};

/// \brief The display name of an agent id.
using AgentNameFn = std::function<std::string(std::uint64_t)>;

/// \brief The match HUD view of `match` for one frame. Pure.
/// \pre `name_for` is callable.
/// \detail Field by field:
///   - `mode`, `round_index`, `round_based`: copied from `match`.
///   - `solo`: `match.mode == ModeKind::k_ffa && match.team_count == 0`.
///   - `show`: (`match.round_based` or `match.team_count > 0` or `solo`) and `context.allowed`.
///     Every other field is filled whatever `show` is.
///   - `phase_name`: "warmup", "live" or "intermission" for `match.phase`.
///   - `phase_remaining_s`: `match.phase_remaining_ns` in seconds.
///   - `overtime`: `match.overtime != OvertimeKind::k_none` and the phase is live.
///   - `front_label`: in k_slice_wars with non-empty `zone_owners` and a front
///     (`sliceWarsFrontOf`), "front: slice <front + 1>/<zone_owners.size()>"; else empty.
///   - `team_scores`: `match.team_scores[team]` for team 1..`match.team_count`, in that order.
///   - `spectating`: `context.spectating`.
///   - `queue_position`: 1 + the index of the first `match.queue` entry equal to
///     `match.local_agent_id`; 0 when it is not queued.
///   - `up_next_name`: `name_for(match.queue[match.team_count])` when the queue is longer than
///     `match.team_count`; else empty.
///   - `shootout_line_rows`: only in k_shootout and the intermission phase: for team
///     1..`match.team_count` ascending, each team with a non-empty `match.shootout_lines[team]`
///     gives one row `ui::shootoutLineText(teamDisplayName(team), names)`, `names` being
///     `name_for` of the line's ids in order. Empty in every other mode and phase, whatever the
///     lines hold.
///   - banner: over `match.events` oldest first, an event counts when
///     `matchBannerFor(event, {match.local_agent_id, match.local_team})` is not k_none and its
///     fade is above 0, where age = (`context.now_ns` - `received_at_ns`) in seconds and fade is
///     1 up to `k_match_banner_hold_s`, then 1 - (age - hold) / `k_match_banner_fade_s`. The
///     last event that counts sets `banner_text` (the banner's text, plus " " and the event's
///     `round_index + 1` when the banner `shows_round`), `banner_color` (the banner's colour,
///     alpha 1) and `banner_alpha` (the fade clamped to [0, 1]). No event counts: empty text,
///     alpha 0.
///   - `flags`: one entry per `context.flags` entry in order: `team_id` and `phase` of the flag;
///     k_carried: `carrier_name` = `name_for(holder)` and `carrier_team` = the team of
///     `context.ego` when its agent id is the holder, else of the first `context.others` body
///     with that id, else 0; k_flying and k_dropped: `return_remaining_s` = the flag's
///     `return_remaining_ns` in seconds; every other field default.
///   - `solo_scores`: empty unless `solo`. Over the rows of `context.scores` with `present`:
///     the own row is the first with `agent_id == match.local_agent_id`, and only when
///     `context.spectating` is false; rows are ranked by `score` descending, ties by `agent_id`
///     ascending. With an own row whose score is >= every other present row's: {own, best other
///     row}. With an own row below some other row: {best other row, own}. Without an own row:
///     {best row, second best row}. A missing row leaves its entry out (one present row gives
///     one entry, none gives an empty vector). `own` is true for the own row's entry only.
///     Absent rows (`present == false`) are never read, not even an absent own row.
///   - `solo_flag`: unset unless `solo`. Else the `flags` entry (as built above) of the first
///     `context.flags` flag whose phase is not k_home, whatever its team; unset when every flag
///     is at home or there is none.
///   `team_scores` and `flags` are filled as before in every mode, solo included.
[[nodiscard]] MatchHudView matchHudViewFrom(MatchViewState const& match,
                                            MatchHudContext const& context,
                                            AgentNameFn const& name_for);

}  // namespace unbound::app
