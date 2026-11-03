# Session executors' vote paths have no test

Area: app, server commands
Where: `src/unbound/app/session.cpp`, both `ChangeMapCommand` executors (the `command.mode` branch: host `executeHostCommand`, local loop) and the local chat loop's `CallVoteCommand` / `CastVoteCommand` handling

A passed map vote with a mode switches the mode in the same rebuild (`setModeRules`, `resetTeamsForNewMode`, `outcome.mode_changed` on the host; the `SetModeCommand` body locally), and local play passes a `/vote` at once and answers a ballot with "no vote is running". The reviewer read both and found them correct, but `session.cpp` has no public seam, so the `GameHost` smoke stops at the queued `ChangeMapCommand{stem, mode}`. P-MOD-48 is the only check. High confidence, from review.

Done when the executors' mode branch and the local vote handling are reachable from a test (an extracted pure step or a session-level harness), or the playtest is accepted as the check.
