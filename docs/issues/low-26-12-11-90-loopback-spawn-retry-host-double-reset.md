# Loopback harness: the spawn retry can reset the host's body twice

Severity: low. Area: tests (loopback harness).

`LoopbackHarness::spawn` re-publishes the respawn request every 200 ms until the player's view shows a body (`k_respawn_retry`, `tests/loopback/loopback_harness.cpp`). For a client the host answers a repeat with the same pick by re-sending the Welcome (`sameSpawnPick` in `GameHost::applySpawnRequest`), but the host's own path (`GameHost::respawnLocal`) has no such check: if the host thread's view lags the spawn by 200 ms or more (a stalled CI machine, a sanitizer build), the second request places the host's body again and restarts its spawn hold. A test timing the spawn hold or the landing would then flake.

Also: when the budget ends, the last published request stays in the buffer and may still spawn a body after `spawn` returned false (not in the header); a host refusal for another reason (suit cap, respawn delay) adds one chat line per retry; the 200 ms period is stated in both the header and `k_respawn_retry`.

Fix: retry only for joining clients (the race exists only on the client thread), or stop retrying once the view shows a body or a team-refusal line; state the late-spawn case in the header.
