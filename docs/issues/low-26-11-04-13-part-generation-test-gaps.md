# Old-map part tests that do not isolate the generation check

Area: net
Where: `src/unbound/server/snapshot_delta_test.cc` (`SnapshotPartGenerationSmokeTest.AnOldMapPartAfterTheNewWelcomeIsNeverApplied`), `tests/stress/stress_client.cpp` (`m_tally_parts` filled beside `m_intake.add`)

Done when each item holds.

- [ ] (a) The smoke holds back the newest old-map part, which is a delta against an acked base; the new-generation Welcome empties the baselines, so `decodeParts` returns nullopt for it whether or not `SnapshotIntake::add` drops other generations. The smoke passes with the generation check removed. Hold back a no-base (full) old-map part instead, so the test fails under the defect it is named for. The unit test `SnapshotIntakeGenerationTest.APartOfAnotherGenerationIsIgnoredWithoutThrowing` covers the contract meanwhile.
- [ ] (b) The stress client still records an old-map part that arrives after the new Welcome in `m_tally_parts` (the intake ignores it); the tally is only cleared on a new generation. Stress metrics only.
