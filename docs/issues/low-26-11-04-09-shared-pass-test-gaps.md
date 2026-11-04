# Shared snapshot pass tests that may not exercise mixed phases or the raw rule

Area: server
Where: `src/unbound/server/snapshot_delta_test.cc` (`SnapshotPerViewerSmokeTest.ThreeJoinersAtDifferentPhasesEachDecodeTheirOwnViewerWorld`), `src/unbound/server/game_host.cpp` (`rawSnapshotSize`, the delta-or-raw choice in `sendSnapshotTo`)

Done when each item has a test that fails under the defect it guards against.

- [ ] (a) The three-joiner smoke staggers the joins to give the joiners different full/lean phases but never asserts that one cadence tick delivered different kinds to two joiners; a change to join timing could make all phases equal and the test would no longer cover one memo shared across lean and full targets. `Arrival::full()` and `Arrival::tickNs()` make the assertion possible.
- [ ] (b) No test pins the "delta when shorter, else raw" boundary, so an error of a few bytes in `rawSnapshotSize` would silently change which datagram is sent.
