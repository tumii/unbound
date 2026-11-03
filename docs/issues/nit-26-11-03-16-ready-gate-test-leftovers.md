# Ready gate test leftovers

Area: server tests
Where: `src/unbound/server/game_host_commands_test.cc` (`GameHostReadyTest.ToggleReadyOutsideWarmupIsRefusedPrivately`, `ForceReadyWhenLiveIsRefusedPrivately`); `src/unbound/server/game_server_test.cc` (`tickUntilPhase` and two map tests); `src/unbound/server/game_host_test.cc` (the ready-gate smoke)

- [ ] (a) The two ready tests wait for live with `warmup_s` 0 and nobody ready; they pass only because the joiners have no team record on the tick the match goes live. A `forceReady` before the wait removes that dependency.
- [ ] (b) Several edits write `1'000'000'000` for a second where the rules tests use `k_second_ns`.

Found in review; (a) medium confidence (inferred, not traced tick by tick), (b) high.
