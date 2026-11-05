# Local executor's vote paths have no test

Area: app, server commands
Where: `src/unbound/session/local_session.cpp`, the local executor's `ChangeMapCommand` branch (`command.mode`) and the local chat loop's `CallVoteCommand` / `CastVoteCommand` handling

A passed map vote with a mode switches the mode in the same rebuild (the `SetModeCommand` body locally), and local play passes a `/vote` at once and answers a ballot with "no vote is running". The reviewer read both and found them correct, but the local executor is a lambda over the thread's locals with no public seam; P-MOD-48 is the only check. The GameHost executor's mode path is tested (`session/host_commands_test.cc`). High confidence, from review.

Done when the local executor's mode branch and the local vote handling are reachable from a test (an extracted pure step or a session-level harness), or the playtest is accepted as the check.
