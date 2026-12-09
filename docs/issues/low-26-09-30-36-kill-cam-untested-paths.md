# Kill-cam thread paths untested

Area: server/modes
Where: runPhysicsThread, nextSpoolState

Thread-level kill-cam (start from the kill event, `ends`, killer-in-buffer, skip/interact requests, release leaving the kill-cam) and `runPhysicsThread`'s release are untested; the smoke's killer is the host ego (GameHost cannot make a bot act); the smoke skips `nextSpoolState` on the start iteration unlike the thread.
