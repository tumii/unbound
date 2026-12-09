# Net/app test gaps and flaky assumptions

Area: build/hygiene
Where: session/client_session.cpp (`connected = true`); net_session_test, //:smoke; HumanArmPosesTest.TheLaserArmBlendsFromTheReadyWr...

Done when each item below has a test or is reworded.

- [ ] (d) The joined-client chaingun spin smoke lives in `net_session_test` (unit stage), not `//:smoke`, and checks rounds only as `projectiles_spawned > 0`. Add a stronger smoke or assert the round data.
- [ ] (e) `HumanArmPosesTest.TheLaserArmBlendsFromTheReadyWristThroughASwitch` poses a state `step()` can no longer produce. `net_session_test` `JoinerHoldsProjectilesMidGame` feeds untagged 4-tick-late inputs and is fragile to the input pattern. Rework both.
