/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/match_hud_view.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/visuals.hpp"
#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/ui/shootout_line.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"

namespace unbound::app {

MatchHudView matchHudViewFrom(MatchViewState const& match, MatchHudContext const& context,
                              AgentNameFn const& name_for) {
    MatchHudView view;
    view.mode = match.mode;
    view.solo = match.mode == ModeKind::k_ffa && match.team_count == 0;
    view.show = (match.round_based || match.team_count > 0 || view.solo) && context.allowed;
    switch (match.phase) {
        case MatchPhase::k_warmup:
            view.phase_name = "warmup";
            break;
        case MatchPhase::k_live:
            view.phase_name = "live";
            break;
        case MatchPhase::k_intermission:
            view.phase_name = "intermission";
            break;
    }
    view.phase_remaining_s = static_cast<double>(match.phase_remaining_ns) / 1e9;
    view.round_index = match.round_index;
    view.round_based = match.round_based;
    view.overtime = match.overtime != OvertimeKind::k_none && match.phase == MatchPhase::k_live;
    if (match.mode == ModeKind::k_slice_wars && !match.zone_owners.empty()) {
        if (auto const front = sliceWarsFrontOf(match.zone_owners)) {
            view.front_label = "front: slice " + std::to_string(*front + 1) + "/" +
                               std::to_string(match.zone_owners.size());
        }
    }
    for (std::uint8_t team = 1; team <= match.team_count; ++team) {
        view.team_scores.push_back(match.team_scores[team]);
    }
    view.spectating = context.spectating;
    for (std::size_t i = 0; i < match.queue.size(); ++i) {
        if (match.queue[i] != match.local_agent_id) continue;
        view.queue_position = static_cast<int>(i) + 1;
        break;
    }
    if (match.queue.size() > match.team_count) {
        view.up_next_name = name_for(match.queue[match.team_count]);
    }
    if (match.mode == ModeKind::k_shootout && match.phase == MatchPhase::k_intermission) {
        for (std::uint8_t team = 1; team <= match.team_count; ++team) {
            std::vector<std::uint64_t> const& line = match.shootout_lines[team];
            if (line.empty()) continue;
            std::vector<std::string> names;
            names.reserve(line.size());
            for (std::uint64_t const id : line) names.push_back(name_for(id));
            view.shootout_line_rows.push_back(ui::shootoutLineText(teamDisplayName(team), names));
        }
    }
    MatchBannerViewer const viewer{match.local_agent_id, match.local_team};
    for (MatchEventTag const& tag : match.events) {
        double const age_s = static_cast<double>(context.now_ns - tag.received_at_ns) / 1e9;
        MatchBanner const banner = matchBannerFor(tag.event, viewer);
        if (banner.kind == MatchBannerKind::k_none) continue;
        double const fade = age_s <= k_match_banner_hold_s
                                ? 1.0
                                : 1.0 - (age_s - k_match_banner_hold_s) / k_match_banner_fade_s;
        if (fade <= 0.0) continue;
        view.banner_text = banner.text;
        if (banner.shows_round) {
            view.banner_text += " " + std::to_string(tag.event.round_index + 1);
        }
        view.banner_color = RenderColor{banner.color.r, banner.color.g, banner.color.b, 1.0f};
        view.banner_alpha = static_cast<float>(std::clamp(fade, 0.0, 1.0));
    }
    for (FlagState const& flag : context.flags) {
        FlagStatusView status;
        status.team_id = flag.spawn.team_id;
        status.phase = flag.live.phase;
        if (flag.live.phase == FlagPhase::k_carried) {
            status.carrier_name = name_for(flag.live.holder);
            status.carrier_team = 0;
            if (context.ego != nullptr && context.ego->spawn.agent_id == flag.live.holder) {
                status.carrier_team = context.ego->spawn.team_id;
            } else {
                for (PlayerState const& body : context.others) {
                    if (body.spawn.agent_id == flag.live.holder) {
                        status.carrier_team = body.spawn.team_id;
                        break;
                    }
                }
            }
        } else if (flag.live.phase == FlagPhase::k_flying ||
                   flag.live.phase == FlagPhase::k_dropped) {
            status.return_remaining_s =
                static_cast<double>(toNanos(flag.live.return_remaining_ns)) / 1e9;
        }
        view.flags.push_back(status);
    }
    if (view.solo) {
        for (std::size_t i = 0; i < context.flags.size(); ++i) {
            if (context.flags[i].live.phase == FlagPhase::k_home) continue;
            view.solo_flag = view.flags[i];
            break;
        }
        PlayerScore const* own = nullptr;
        std::vector<PlayerScore const*> others;
        for (PlayerScore const& row : context.scores) {
            if (!row.present) continue;
            if (own == nullptr && !context.spectating && row.agent_id == match.local_agent_id) {
                own = &row;
            } else {
                others.push_back(&row);
            }
        }
        std::sort(others.begin(), others.end(), [](PlayerScore const* a, PlayerScore const* b) {
            if (a->score != b->score) return a->score > b->score;
            return a->agent_id < b->agent_id;
        });
        if (own == nullptr) {
            for (std::size_t i = 0; i < others.size() && i < 2; ++i) {
                view.solo_scores.push_back({others[i]->score, false});
            }
        } else if (others.empty()) {
            view.solo_scores.push_back({own->score, true});
        } else if (own->score >= others[0]->score) {
            view.solo_scores.push_back({own->score, true});
            view.solo_scores.push_back({others[0]->score, false});
        } else {
            view.solo_scores.push_back({others[0]->score, false});
            view.solo_scores.push_back({own->score, true});
        }
    }
    return view;
}

}  // namespace unbound::app
