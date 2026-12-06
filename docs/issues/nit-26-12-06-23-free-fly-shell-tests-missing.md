# Free-fly gating and kill-cam fly keys untested at shell level

Area: shell
Where: `src/unbound/shell/shell.hpp` `stepShell` (move_leaves_follow, kill-cam camera keys), `src/unbound/shell/replay_free_fly_smoke_test.cc`

The shell tests cover a move key leaving a follow, the kill-cam and highlight exceptions, the camera-track release and the live-watcher strafe, but not the debug-spectate and death-zoom exceptions (setting those up through `stepShell` needs a body, F5 and a death flow), nor that free-fly keys count as kill-cam camera keys (no header says what a camera key does that a test could observe). The kill-cam and highlight tests rest on a positive control in the same fixture rather than asserting live input.
Done when the two exceptions and the kill-cam camera keys have shell-level tests, or a header states an observable effect to test.
