#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace unbound {

// DATA, not algorithm: what a client is told about a running vote and the warmup's ready
// standing, shared by the net codecs and the server that builds it.

/// \brief A vote closes as failed this long after its last ballot (the call counts as one).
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
    /// k_vote_idle_close_ns minus the time since the last ballot, floored at 0, in whole ms.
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

/// \brief What a client shows of votes and ready; both absent = nothing to show.
struct PollState {
    std::optional<VotePoll> vote;    ///< set while a vote runs
    std::optional<ReadyPoll> ready;  ///< set in warmup while readyTally has a row
    [[nodiscard]] bool operator==(PollState const&) const = default;
};

/// \brief Whether two states are the same apart from the vote's idle_remaining_ms: the same
///   presence of vote and ready, and every other field equal. Pure.
[[nodiscard]] inline bool samePollStanding(PollState const& a, PollState const& b) {
    if (a.vote.has_value() != b.vote.has_value() || a.ready != b.ready) {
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
