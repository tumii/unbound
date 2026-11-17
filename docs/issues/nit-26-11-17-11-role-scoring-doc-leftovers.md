# Role scoring doc leftovers

Severity: nit
Area: rules/net

- [ ] (a) `src/unbound/net/messages.cpp` `countsOf`: the brief says "The twelve counts of a MatchStatsRow", it returns 13.
- [ ] (b) `src/unbound/rules/match_stats.hpp`: the `foldMatchStatsRow` and `clearStatsLivesAndWindows` briefs break after a few words and lose the continuation indent.
- [ ] (c) `src/unbound/server/game_server.cpp` builds the per-tick role map before checking whether the mode has roles (empty outside CTF, small cost).
- [ ] (d) The Tab score drops the role points between a map summary and the next `resetWorld` (the map table is emptied, `stats()` is not).
- [ ] (e) `role_points_test.cc` `TheTableHasNoFlexOwnedRow` pins a table layout the header does not promise.
