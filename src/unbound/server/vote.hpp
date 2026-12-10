/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <span>

#include "unbound/game/poll_state.hpp"

namespace unbound {

/// \brief The ballots of one running vote.
struct VoteBallots {
    std::map<std::uint64_t, bool> ballots;  ///< agent id -> yes
    std::int64_t last_ballot_ns = 0;        ///< when the latest first ballot (or the call) came in
    [[nodiscard]] bool operator==(VoteBallots const&) const = default;
};

/// \brief A vote called by `caller` at `now_ns`: its only ballot is the caller's yes, and
///   last_ballot_ns = now_ns. Pure.
[[nodiscard]] VoteBallots openVote(std::uint64_t caller, std::int64_t now_ns);

/// \brief `ballots` with `voter`'s ballot set to `yes` (a second ballot replaces the first).
///   Pure.
/// \detail Only a voter's first ballot sets last_ballot_ns = now_ns and so restarts the idle
///   close; a changed or re-cast ballot leaves last_ballot_ns as it was, so no single voter can
///   keep a vote open.
[[nodiscard]] VoteBallots withBallot(VoteBallots ballots, std::uint64_t voter, bool yes,
                                     std::int64_t now_ns);

/// \brief A vote's standing among the eligible voters.
struct VoteCount {
    std::uint32_t yes = 0;       ///< yes ballots of eligible ids
    std::uint32_t no = 0;        ///< no ballots of eligible ids
    std::uint32_t eligible = 0;  ///< distinct ids in `eligible`
    std::uint32_t needed = 0;    ///< eligible / 2 + 1 (integer division)
    [[nodiscard]] bool operator==(VoteCount const&) const = default;
};

/// \brief Counts `ballots` over `eligible`; a ballot of an id not in `eligible` is ignored, and
///   an id listed twice in `eligible` counts once. Pure.
[[nodiscard]] VoteCount countVote(VoteBallots const& ballots,
                                  std::span<std::uint64_t const> eligible);

/// \brief The state of a vote.
enum class VoteVerdict : std::uint8_t { k_open, k_passed, k_failed };

/// \brief The verdict at `now_ns`, with c = countVote(ballots, eligible).
/// \detail k_passed when c.yes >= c.needed and c.eligible > 0. Else k_failed when c.eligible ==
///   0, when c.yes + (c.eligible - c.yes - c.no) < c.needed (it can no longer pass), or when
///   now_ns - last_ballot_ns >= k_vote_idle_close_ns. Else k_open. Pure.
[[nodiscard]] VoteVerdict voteVerdict(VoteBallots const& ballots,
                                      std::span<std::uint64_t const> eligible, std::int64_t now_ns);

}  // namespace unbound
