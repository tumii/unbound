/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/vote.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

// server/vote.hpp's contract: ballots (openVote, withBallot), the count over the eligible ids
// and the verdict classes with the idle-close boundary.
namespace unbound {
namespace {

std::vector<std::uint64_t> ids(std::uint64_t n) {
    std::vector<std::uint64_t> out;
    for (std::uint64_t i = 1; i <= n; ++i) out.push_back(i);
    return out;
}

TEST(VoteBallotsTest, OpenVoteHoldsOnlyTheCallersYesAtTheCallTime) {
    VoteBallots const vote = openVote(7, 1234);
    ASSERT_EQ(vote.ballots.size(), 1u);
    ASSERT_TRUE(vote.ballots.contains(7));
    EXPECT_TRUE(vote.ballots.at(7));
    EXPECT_EQ(vote.last_ballot_ns, 1234);
}

TEST(VoteBallotsTest, WithBallotAddsTheBallotAndMovesTheLastBallotTime) {
    VoteBallots const vote = withBallot(openVote(7, 100), 8, false, 500);
    ASSERT_EQ(vote.ballots.size(), 2u);
    EXPECT_TRUE(vote.ballots.at(7));
    EXPECT_FALSE(vote.ballots.at(8));
    EXPECT_EQ(vote.last_ballot_ns, 500);
}

TEST(VoteBallotsTest, ASecondBallotReplacesTheFirst) {
    VoteBallots const once = withBallot(openVote(7, 100), 8, true, 200);
    VoteBallots const twice = withBallot(once, 8, false, 300);
    ASSERT_EQ(twice.ballots.size(), 2u);
    EXPECT_FALSE(twice.ballots.at(8));
    EXPECT_EQ(twice.last_ballot_ns, 200) << "a changed ballot moved the idle close";

    VoteBallots const caller_changes = withBallot(openVote(7, 100), 7, false, 400);
    ASSERT_EQ(caller_changes.ballots.size(), 1u);
    EXPECT_FALSE(caller_changes.ballots.at(7));
}

TEST(VoteCountTest, NeededIsMoreThanHalfOfTheEligible) {
    VoteBallots const vote = openVote(1, 0);
    for (std::uint64_t n = 0; n <= 5; ++n) {
        std::vector<std::uint64_t> const eligible = ids(n);
        VoteCount const c = countVote(vote, eligible);
        EXPECT_EQ(c.eligible, n) << n;
        EXPECT_EQ(c.needed, n / 2 + 1) << n;
    }
}

TEST(VoteCountTest, CountsYesAndNoOfEligibleIds) {
    VoteBallots vote = openVote(1, 0);
    vote = withBallot(vote, 2, false, 1);
    vote = withBallot(vote, 3, true, 2);
    std::vector<std::uint64_t> const eligible = ids(4);
    VoteCount const c = countVote(vote, eligible);
    EXPECT_EQ(c.yes, 2u);
    EXPECT_EQ(c.no, 1u);
    EXPECT_EQ(c.eligible, 4u);
}

TEST(VoteCountTest, BallotsOfNonEligibleIdsAreIgnored) {
    VoteBallots vote = openVote(99, 0);
    vote = withBallot(vote, 98, false, 1);
    vote = withBallot(vote, 2, true, 2);
    std::vector<std::uint64_t> const eligible = ids(3);
    VoteCount const c = countVote(vote, eligible);
    EXPECT_EQ(c.yes, 1u);
    EXPECT_EQ(c.no, 0u);
    EXPECT_EQ(c.eligible, 3u);
}

TEST(VoteCountTest, DuplicateEligibleIdsCountOnce) {
    std::vector<std::uint64_t> const eligible = {1, 2, 2, 3, 1};
    VoteCount const c = countVote(openVote(1, 0), eligible);
    EXPECT_EQ(c.eligible, 3u);
    EXPECT_EQ(c.needed, 2u);
    EXPECT_EQ(c.yes, 1u);
}

TEST(VoteVerdictTest, PassesExactlyWhenYesReachesNeeded) {
    for (std::uint64_t n = 1; n <= 5; ++n) {
        std::vector<std::uint64_t> const eligible = ids(n);
        std::uint64_t const needed = n / 2 + 1;
        VoteBallots vote = openVote(1, 0);
        for (std::uint64_t yes = 1; yes <= n; ++yes) {
            if (yes > 1) vote = withBallot(vote, yes, true, 0);
            VoteVerdict const v = voteVerdict(vote, eligible, 0);
            if (yes >= needed) {
                EXPECT_EQ(v, VoteVerdict::k_passed) << n << " eligible, " << yes << " yes";
            } else {
                EXPECT_EQ(v, VoteVerdict::k_open) << n << " eligible, " << yes << " yes";
            }
        }
    }
}

TEST(VoteVerdictTest, ALoneEligibleCallerPassesAtOnce) {
    std::vector<std::uint64_t> const eligible = {1};
    EXPECT_EQ(voteVerdict(openVote(1, 0), eligible, 0), VoteVerdict::k_passed);
}

TEST(VoteVerdictTest, FailsAtOnceWhenItCanNoLongerPass) {
    // 3 eligible, needed 2: one no still leaves a yes reachable, two no do not.
    std::vector<std::uint64_t> const eligible = ids(3);
    VoteBallots const one_no = withBallot(openVote(1, 0), 2, false, 1);
    EXPECT_EQ(voteVerdict(one_no, eligible, 1), VoteVerdict::k_open);
    VoteBallots const two_no = withBallot(one_no, 3, false, 2);
    EXPECT_EQ(voteVerdict(two_no, eligible, 2), VoteVerdict::k_failed);
}

TEST(VoteVerdictTest, ACallerWhoTurnsToNoAloneFails) {
    std::vector<std::uint64_t> const eligible = {1};
    EXPECT_EQ(voteVerdict(withBallot(openVote(1, 0), 1, false, 1), eligible, 1),
              VoteVerdict::k_failed);
}

TEST(VoteVerdictTest, FailsAtTheIdleCloseNotOneNanosecondEarlier) {
    std::vector<std::uint64_t> const eligible = ids(3);
    std::int64_t const last = 5'000;
    VoteBallots const vote = openVote(1, last);
    EXPECT_EQ(voteVerdict(vote, eligible, last + k_vote_idle_close_ns - 1), VoteVerdict::k_open);
    EXPECT_EQ(voteVerdict(vote, eligible, last + k_vote_idle_close_ns), VoteVerdict::k_failed);
    EXPECT_EQ(voteVerdict(vote, eligible, last + k_vote_idle_close_ns + 1), VoteVerdict::k_failed);
}

TEST(VoteVerdictTest, ABallotRestartsTheIdleClose) {
    std::vector<std::uint64_t> const eligible = ids(3);
    VoteBallots const called = openVote(1, 0);
    std::int64_t const later = k_vote_idle_close_ns - 1;
    VoteBallots const balloted = withBallot(called, 2, false, later);
    EXPECT_EQ(voteVerdict(balloted, eligible, k_vote_idle_close_ns), VoteVerdict::k_open);
    EXPECT_EQ(voteVerdict(balloted, eligible, later + k_vote_idle_close_ns), VoteVerdict::k_failed);
}

// One voter re-casting every second cannot hold a vote open past the idle close counted from
// the last first ballot.
TEST(VoteVerdictTest, ReCastBallotsDoNotRestartTheIdleClose) {
    std::vector<std::uint64_t> const eligible = ids(5);
    std::int64_t const second = 1'000'000'000;
    VoteBallots vote = withBallot(openVote(1, 0), 2, true, second);
    for (std::int64_t t = 2; t * second < k_vote_idle_close_ns + 2 * second; ++t) {
        vote = withBallot(vote, 2, t % 2 != 0, t * second);
        vote = withBallot(vote, 1, t % 2 == 0, t * second);
    }
    EXPECT_EQ(vote.last_ballot_ns, second);
    EXPECT_EQ(voteVerdict(vote, eligible, second + k_vote_idle_close_ns), VoteVerdict::k_failed);
}

TEST(VoteVerdictTest, ANewVotersFirstBallotRestartsTheIdleCloseAfterReCasts) {
    std::vector<std::uint64_t> const eligible = ids(5);
    std::int64_t const late = k_vote_idle_close_ns - 1;
    VoteBallots const recast = withBallot(openVote(1, 0), 1, false, late / 2);
    VoteBallots const fresh = withBallot(recast, 3, true, late);
    EXPECT_EQ(voteVerdict(fresh, eligible, k_vote_idle_close_ns), VoteVerdict::k_open);
    EXPECT_EQ(voteVerdict(fresh, eligible, late + k_vote_idle_close_ns), VoteVerdict::k_failed);
}

TEST(VoteVerdictTest, ZeroEligibleFails) {
    EXPECT_EQ(voteVerdict(openVote(1, 0), std::vector<std::uint64_t>{}, 0), VoteVerdict::k_failed);
}

TEST(VoteVerdictTest, APassingCountWinsOverTheIdleClose) {
    std::vector<std::uint64_t> const eligible = {1};
    EXPECT_EQ(voteVerdict(openVote(1, 0), eligible, k_vote_idle_close_ns), VoteVerdict::k_passed);
}

}  // namespace
}  // namespace unbound
