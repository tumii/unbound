/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/vote.hpp"

#include <set>

namespace unbound {

VoteBallots openVote(std::uint64_t caller, std::int64_t now_ns) {
    return withBallot(VoteBallots{}, caller, true, now_ns);
}

VoteBallots withBallot(VoteBallots ballots, std::uint64_t voter, bool yes, std::int64_t now_ns) {
    auto const [ballot, first] = ballots.ballots.try_emplace(voter, yes);
    if (first) {
        ballots.last_ballot_ns = now_ns;
    } else {
        ballot->second = yes;
    }
    return ballots;
}

VoteCount countVote(VoteBallots const& ballots, std::span<std::uint64_t const> eligible) {
    std::set<std::uint64_t> const ids(eligible.begin(), eligible.end());
    VoteCount count;
    count.eligible = static_cast<std::uint32_t>(ids.size());
    count.needed = count.eligible / 2 + 1;
    for (auto const& [id, yes] : ballots.ballots) {
        if (!ids.contains(id)) {
            continue;
        }
        if (yes) {
            ++count.yes;
        } else {
            ++count.no;
        }
    }
    return count;
}

VoteVerdict voteVerdict(VoteBallots const& ballots, std::span<std::uint64_t const> eligible,
                        std::int64_t now_ns) {
    VoteCount const c = countVote(ballots, eligible);
    if (c.eligible == 0) {
        return VoteVerdict::k_failed;
    }
    if (c.yes >= c.needed) {
        return VoteVerdict::k_passed;
    }
    std::uint32_t const unanswered = c.eligible - c.yes - c.no;
    if (c.yes + unanswered < c.needed || now_ns - ballots.last_ballot_ns >= k_vote_idle_close_ns) {
        return VoteVerdict::k_failed;
    }
    return VoteVerdict::k_open;
}

}  // namespace unbound
