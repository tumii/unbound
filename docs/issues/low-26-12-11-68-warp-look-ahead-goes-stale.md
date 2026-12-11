# A warped round's look-ahead is computed once and goes stale when its truth diverges

Area: client (remote rounds)
Code: `src/unbound/client/remote_projectile_reconstructor.cpp`, `decide_warp` and `retest_warp` in `RemoteProjectileReconstructor::step`

When a remote round is first warped, `decide_warp` steps a copy of its state ahead to the end of its warp window and keeps those positions for the per-step threat retest. The copy is never recomputed. If the round's truth later takes another path than the copy (a rubber patch or deployable that changed since, a sticky attach, a bounce the copy did not see), the retest still checks the old look-ahead positions; only the round's current true position is tested on the new path. A round whose new path comes near the local agent within the remaining window can then stay drawn late until its current true position is close enough itself. Done when the look-ahead follows the truth (recomputed on divergence, or each step) and a test shows a warped round snapping on a path change toward the local agent.
