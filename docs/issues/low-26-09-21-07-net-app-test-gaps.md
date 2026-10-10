# Net/app test gaps and flaky assumptions

Area: build/hygiene
Where: connect_progress_test.cc, socket_test, SocketError, m_log_new_peers; renewPeriodFor (file-local in app/host_port_mapping.cpp), k_min_renew_period; launch_test; net_session_test, //:smoke; HumanArmPosesTest.TheLaserArmBlendsFromTheReadyWr...

Done when each item below has a test or is reworded.

- [ ] (a) `connect_progress_test.cc` boundaries 4.999/5.0 pin the 5 s constant; `socket_test` depends on `net` for `isIpv4Literal` (test-only reverse edge); inline comments on the new `SocketError` value and `m_log_new_peers` break the GUIDELINES comment style; `connected = true` is published a few microseconds late, after the handshake loop.
- [ ] (b) The half-granted-lease renewal and its 30 s floor have no test: nothing pure is exposed (`renewPeriodFor` is file-local). Expose it and test. The comment on `k_min_renew_period` claims a 1 s lease was "observed"; nobody observed it, reword.
- [ ] (c) `launch_test` covers the `k_local` and `k_tutorial` flags only; `k_host`, `k_connect`, `k_serve` have never had a test.
- [ ] (d) The joined-client chaingun spin smoke lives in `net_session_test` (unit stage), not `//:smoke`, and checks rounds only as `projectiles_spawned > 0`. Add a stronger smoke or assert the round data.
- [ ] (e) `HumanArmPosesTest.TheLaserArmBlendsFromTheReadyWristThroughASwitch` poses a state `step()` can no longer produce. `net_session_test` `JoinerHoldsProjectilesMidGame` feeds untagged 4-tick-late inputs and is fragile to the input pattern. Rework both.
- [ ] (f) Compact JSON spelling is pinned in tests; `loadDefaultConfig` and file-local helpers lack `///` blocks; no odd-spacing case in the domainDiffers test.
