# Kill-cam thread paths untested

Area: server/modes
Where: runPhysicsThread, respawnLocal, nextSpoolState

Thread-level kill-cam (start from the kill event, `ends`, killer-in-buffer, skip/interact requests, release leaving the kill-cam), `runPhysicsThread`'s release, and a relocated `respawnLocal` keeping the flag are untested; the smoke's killer is the host ego (GameHost cannot make a bot act); the smoke skips `nextSpoolState` on the start iteration unlike the thread. Tests also assume a 10 ms tick (`30'000'000` ns, 'three ticks').
