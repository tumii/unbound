# Slice-wars map fact untested while slice wars is hidden

Area: server, tests
Where: `src/unbound/server/game_host_commands_test.cc` (`SessionFactsReachTheParser`), `src/unbound/server/chat_commands.cpp` (`runForceMode`, `runVoteMap`: the `map_hosts_slice_wars` refusals)

`isOfferedMode` hides slice wars, so `/force mode slice_wars` and `/vote <map> slice_wars` match no mode and the slice-wars refusals behind them cannot be reached through chat. `SessionFactsReachTheParser` therefore checks only that the bot-count fact reaches the parser; nothing checks that `GameHost` forwards whether the map hosts slice wars.

Done when slice wars is offered again and the test once more checks the slice-wars map fact through `/force mode slice_wars` (or the refusals and the fact are removed with the redo).
