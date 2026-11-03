# Longest pass has no end-to-end test

Area: rules, server
Where: `src/unbound/rules/match_stats.cpp` (`foldPass`, fold step 4d); `src/unbound/server/game_server_test.cc`

The longest-pass highlight is tested only by feeding flag events straight into the fold. The planned `GameServer` smoke (a ctf match where A throws team 2's flag to teammate B, B catches it in the air, and `matchStats().match.rows[A].longest_pass` is set with other_agent B) was deferred until the sim emitted air catches (it does now) and no plan carries it. The wire still sends seven highlights (`net/messages.hpp` "the seven highlights of a MatchStatsRow"), so the stat is host-only until the award plan sends it.

Done when the `GameServer` smoke exists and passes (it fits the award plan's test contract, which runs after the catch rule).
