# Leftovers of the rules module move

Area: rules / server
Where: src/unbound/rules/match_test.cc; src/unbound/server/game_host.cpp; maps/

- [ ] (a) `match_test.cc` slice-wars reset: the ladder-order assertion runs on ladder `{1, 2}`, where ladder, id, agent-list and team order coincide; a ladder `{2, 1}` would pin "in ladder order".
- [ ] (b) No test covers the slice-wars reset on an abandoned match (owners to the initial front, ResetFlags, ClearDeployables, RefillPouches), which `stepMatch` promises.
- [ ] (c) `match_test.cc` `sameDeployable` skips `spawn.payload`, `spawn.mine_hovers` and most `DeployableLive` fields.
- [ ] (d) Comments still name `promoteFromQueue`/`duelistsPresent` as server members: `server/game_host.cpp` (promotion comment), `server/game_host.hpp` (promotion body), `server/game_host_test.cc` (`duelistsPresent()`).
- [ ] (e) Non-C++ files still name `server/slice_wars.hpp` / `server/spawn_select.hpp`: `maps/ubd_slice_valley_source/gen_slice_valley.py`, `maps/tools/README.md`, `maps/ubdev_testbed_source/gen_testbed.py`.
- [ ] (f) `rules/match.hpp` step 7 "an abandoned match's winner 0 rotates every duelist" describes a no-op (every entrant is a duelist then); "the ladder is unchanged" says it observably.
