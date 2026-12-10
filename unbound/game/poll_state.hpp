/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace unbound {

// DATA, not algorithm: what a client is told about a running vote and the warmup's ready
// standing, shared by the net codecs and the server that builds it.

/// \brief A vote closes as failed this long after the last voter's first ballot (the call counts
///   as one); a changed or re-cast ballot does not restart it.
inline constexpr std::int64_t k_vote_idle_close_ns = 30'000'000'000;

/// \brief A viewer's own ballot on the running vote.
enum class PollBallot : std::uint8_t { k_none, k_yes, k_no };

/// \brief The running vote as one viewer sees it.
struct VotePoll {
    std::string question;                 ///< as in the vote's chat lines
    std::uint8_t yes = 0;                 ///< countVote's yes, saturated at 255
    std::uint8_t no = 0;                  ///< countVote's no, saturated at 255
    std::uint8_t eligible = 0;            ///< countVote's eligible, saturated at 255
    std::uint8_t needed = 0;              ///< countVote's needed, saturated at 255
    PollBallot own = PollBallot::k_none;  ///< the viewer's standing ballot
    /// ms until the vote closes for lack of ballots, at the moment the state was made:
    /// k_vote_idle_close_ns minus the time since the last first ballot of a voter (or the call),
    /// floored at 0, in whole ms.
    std::uint32_t idle_remaining_ms = 0;
    [[nodiscard]] bool operator==(VotePoll const&) const = default;
};

/// \brief One counted team's ready standing (rules/match.hpp ReadyTally, saturated at 255).
struct ReadyPollRow {
    std::uint8_t team_id = 0;  ///< the team
    std::uint8_t humans = 0;   ///< its counted humans
    std::uint8_t ready = 0;    ///< how many of them are ready
    [[nodiscard]] bool operator==(ReadyPollRow const&) const = default;
};

/// \brief The warmup's ready standing as one viewer sees it.
struct ReadyPoll {
    std::vector<ReadyPollRow> rows;  ///< readyTally's rows, ascending team id, never empty
    bool own_ready = false;          ///< isReady(viewer)
    bool own_counts = false;         ///< readyCounts(viewer): the viewer may ready up
    [[nodiscard]] bool operator==(ReadyPoll const&) const = default;
};

/// \brief A map change the host has announced and is holding, as every viewer sees it.
struct MapSwitchPoll {
    std::string map;   ///< the map's catalogue stem
    std::string mode;  ///< the mode's name after the change (modeName)
    /// ms until the host changes the map, at the moment the state was made, in whole ms.
    std::uint32_t remaining_ms = 0;
    [[nodiscard]] bool operator==(MapSwitchPoll const&) const = default;
};

/// \brief What a client shows of votes, ready and a pending map change; all absent = nothing.
struct PollState {
    std::optional<VotePoll> vote;             ///< set while a vote runs
    std::optional<ReadyPoll> ready;           ///< set in warmup while readyTally has a row
    std::optional<MapSwitchPoll> map_switch;  ///< set while the host holds a map change
    [[nodiscard]] bool operator==(PollState const&) const = default;
};

/// \brief Whether two states are the same apart from the two countdowns
///   (vote->idle_remaining_ms and map_switch->remaining_ms): the same presence of vote, ready
///   and map_switch, and every other field equal. Pure.
[[nodiscard]] inline bool samePollStanding(PollState const& a, PollState const& b) {
    if (a.vote.has_value() != b.vote.has_value() || a.ready != b.ready ||
        a.map_switch.has_value() != b.map_switch.has_value()) {
        return false;
    }
    if (a.map_switch.has_value() &&
        (a.map_switch->map != b.map_switch->map || a.map_switch->mode != b.map_switch->mode)) {
        return false;
    }
    if (!a.vote.has_value()) {
        return true;
    }
    VotePoll other = *b.vote;
    other.idle_remaining_ms = a.vote->idle_remaining_ms;
    return *a.vote == other;
}

/// \brief What a player can do about the poll without typing.
enum class PollAction : std::uint8_t { k_vote_yes, k_vote_no, k_toggle_ready };

}  // namespace unbound
