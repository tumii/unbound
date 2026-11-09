# Scoreboard score test: ffa "not the stats formula" holds only under today's weights

Area: server tests
Where: `src/unbound/server/game_server_test.cc` `GameServerScoreboardScoreTest.FfaIsNotTheStatsFormula`

The test's `EXPECT_NE` between `scoreboardScore` and `scoreFor` over the killer's stats holds only because `scoreWeightsFor` gives 100 per kill against a small banked tally; `GameServer::scoreboardScore`'s Doxygen promises no such difference, and a weights change that made the two equal would fail a correct implementation. The `EXPECT_EQ` against the banked tally in the same test already pins the contract. Done when the `EXPECT_NE` is gone (or the test with it, if nothing else in it is distinct from `FfaIsTheBankedTallyForTheKillerAgentZero`).
