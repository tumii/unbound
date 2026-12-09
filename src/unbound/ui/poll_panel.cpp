/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/poll_panel.hpp"

#include <algorithm>

#include "src/unbound/world/team_palette.hpp"

namespace unbound::ui {

namespace {

/// \brief The vote's panel aged `age_ns`.
/// \pre age_ns >= 0.
PollPanelView votePanel(VotePoll const& vote, std::int64_t age_ns, bool menu_reachable,
                        std::string_view key) {
    PollPanelView view;
    view.title = "VOTE";
    view.question = vote.question;
    PollBar bar;
    bar.cells = vote.eligible;
    bar.left = std::min(vote.yes, vote.eligible);
    bar.right = std::min(vote.no, static_cast<std::uint8_t>(vote.eligible - bar.left));
    bar.marker = std::min(vote.needed, vote.eligible);
    int const open = bar.cells - bar.left - bar.right;
    view.counts = std::to_string(bar.left) + " yes  " + std::to_string(bar.right) + " no  " +
                  std::to_string(open) + " open";
    view.bars.push_back(bar);
    std::int64_t const remaining_ns =
        std::max<std::int64_t>(0, std::int64_t{vote.idle_remaining_ms} * 1'000'000 - age_ns);
    std::int64_t const seconds = (remaining_ns + 999'999'999) / 1'000'000'000;
    view.time = std::to_string(seconds) + " s";
    if (vote.own == PollBallot::k_yes) view.own = "you: yes";
    if (vote.own == PollBallot::k_no) view.own = "you: no";
    std::string const k{key};
    view.hint = menu_reachable ? k + " Y yes   " + k + " N no" : std::string{"/y yes   /n no"};
    return view;
}

/// \brief The pending map switch's panel aged `age_ns`.
/// \pre age_ns >= 0.
PollPanelView mapSwitchPanel(MapSwitchPoll const& map_switch, std::int64_t age_ns) {
    PollPanelView view;
    view.title = "MAP CHANGE";
    view.question = "switching map to " + map_switch.map + " (" + map_switch.mode + ")";
    std::int64_t const remaining_ns =
        std::max<std::int64_t>(0, std::int64_t{map_switch.remaining_ms} * 1'000'000 - age_ns);
    std::int64_t const seconds = (remaining_ns + 999'999'999) / 1'000'000'000;
    view.time = std::to_string(seconds) + " s";
    return view;
}

/// \brief The warmup's ready panel; `key` opens the menu, `ready_key` picks Ready in it.
PollPanelView readyPanel(ReadyPoll const& ready, bool menu_reachable, std::string_view key,
                         std::string_view ready_key) {
    PollPanelView view;
    view.title = "READY";
    for (ReadyPollRow const& row : ready.rows) {
        PollBar bar;
        bar.label = teamDisplayName(row.team_id);
        bar.cells = row.humans;
        bar.left = std::min(row.ready, row.humans);
        bar.marker = std::min(static_cast<std::uint8_t>(row.humans / 2 + 1), row.humans);
        view.bars.push_back(bar);
    }
    if (ready.own_counts) {
        view.own = ready.own_ready ? "you: ready" : "you: not ready";
        if (menu_reachable) {
            view.hint = std::string{key} + " " + std::string{ready_key} +
                        (ready.own_ready ? " unready" : " ready");
        } else {
            view.hint = "/ready";
        }
    }
    return view;
}

}  // namespace

std::optional<PollPanelView> pollPanelView(PollState const& state, std::int64_t age_ns,
                                           bool menu_reachable, std::string_view menu_key_name,
                                           std::string_view ready_key_name) {
    bool const menu_hint = menu_reachable && !menu_key_name.empty();
    if (state.map_switch.has_value()) return mapSwitchPanel(*state.map_switch, age_ns);
    if (state.vote.has_value()) {
        return votePanel(*state.vote, age_ns, menu_hint, menu_key_name);
    }
    if (state.ready.has_value()) {
        return readyPanel(*state.ready, menu_hint, menu_key_name, ready_key_name);
    }
    return std::nullopt;
}

}  // namespace unbound::ui
