# PLAN-death-respawn-cleanup: the branch-end cleanup of feature/death-respawn

Status: ready
Branch: feature/death-respawn
Pair: low
Backlog source: none (the runway's "Leftovers for the cleanup plan", `docs/plans/PLAN-RUNWAY-death-respawn.md`, and the developer's decisions of 2026-12-21)
Concept sources: none (no gameplay rule changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Close the branch clean before it merges into `main`.
The client's spawn retry stops re-sending a request that the host is only deferring.
Two doc gaps and one code nit from the reviews are fixed.
Three tests that pin too little are tightened.
Everything else from the leftovers was either already fixed on the branch or stays an issue file (listed below), so the runway's leftovers list can be emptied.

## Scope

- In:
  1. `spawnRetryRtoNs` adds the host's spawn-request interval to the first retry wait (developer, 2026-12-21: "Retry respects spacing").
  2. `shell.hpp`: the death cam's top view is documented as this frame's, and the rise as built once.
  3. `shell.cpp`: the fallback rise is built only when `death_cam.rise` is empty.
  4. `local_session.hpp`: the broken "`tutorial` (default" line is joined with its paragraph.
  5. Tests (tester): the retry formula; the vacuous loop in `round_ids_smoke_test.cc`; the spawn hold of a relocated local respawn.
- Out:
  - ISSUE 26-12-20-10 (the rise path build takes up to 7.4 ms on `ubd_skatepark`). The developer accepted the hitch for the merge on 2026-12-21, and the issue stays open. No code here.
  - ISSUE 26-12-21-10 (a grey frame while the back-off passes through a wall). The developer chose to merge with it on 2026-12-21, and the issue stays open.
  - These issues stay open and untouched: 26-12-20-14 (local ladder), 26-12-21-04 (`death_cam_posed` on `DeathState`), 26-12-21-05 (viewmodel pop-in), 26-12-21-06 (terrain tone), 26-12-21-07 (tutorial-director fixture; it also covers the untested tutorial death and the remembered pick across `/map` and `/restart`).
  - The host's interval, the reserve-only interval and the retry's doubling and give-up count are unchanged.
  - Any change to `game_host.hpp`.

## Current state

**Spawn retry.**
- `src/unbound/session/spawn_retry.hpp`:
  - `k_spawn_retry_min_rto_ns` is 100 ms and `k_spawn_retry_rto_factor` is 2.
  - `spawnRetryRtoNs(stream_rto_ticks)` returns `max(k_spawn_retry_min_rto_ns, k_spawn_retry_rto_factor * stream_rto_ticks * k_physics_tick_ns)`. The implementation is `spawn_retry.cpp:13`.
  - The file comment ends: "A request sent inside the host's spawn-request interval can be re-sent once before its deferred answer arrives; the host answers the latest request, so the extra send changes nothing. The retry does not respect the interval."
  - `SpawnRetry::poll` doubles the wait after each re-send and gives up after `k_spawn_retry_max_resends` (5).
- The only production caller is `src/unbound/session/client_session.cpp:1258`, `spawn_retry.arm(request, nowNs(), spawnRetryRtoNs(reliable.rtoTicks()))`. `client_session.cpp` already includes `src/unbound/server/game_host.hpp` (line 51), and `:client_session` already depends on `//src/unbound/server:game_host`.
- The host's interval is `k_spawn_request_min_interval_ns` = 250 ms, defined in `src/unbound/server/game_host.hpp:147`. A non-reserve request that comes closer than this to the joiner's last admitted one is held back and applied at the first tick after the interval.

**Death cam in the shell.**
- `src/unbound/shell/shell.cpp`:
  - Line 676 sets `m_top_view_pose = topViewPoseOfFrame()` on every frame. Its inputs are the window aspect, `m_out.controls.fov_target_deg` and the map, so it changes when the window size or the fov target changes.
  - Lines 677-682 build `cam.rise = app::deathCamRise(...)` once, on the first frame with a death cam that is not `from_top`.
  - Lines 724-727: `ui::deathCamPose(cam.from_top ? ui::topDeathCamRise(m_top_view_pose) : cam.rise.value_or(ui::openDeathCamRise(cam.start)), m_top_view_pose, ...)`. `value_or` evaluates `openDeathCamRise` on every call, even when `cam.rise` holds a value.
- `src/unbound/shell/shell.hpp:268-282` describes this as "the top view is the one assembleFrame gets". It does not say that the top view is recomputed each frame while the rise is built once.

**Local session doc.** `src/unbound/session/local_session.hpp:77-78` reads "`///   `tutorial` (default`" and then "`///   `{}`, i.e. no tutorial): when ...`". The pre-commit reflow left a broken line.

**Tests.**
- `src/unbound/server/round_ids_smoke_test.cc`, `RoundIdsSmoke.AJoinersRoundsBeforeAndAfterARespawnCarryDifferentIdsAndBothEnd`:
  - After the suicide it sends `encodeSpawnRequest(SpawnRequestData{defaultLoadout(k_light), 1000, 0})` and loops `for (t < 50 && !j.hasBody())`.
  - The death respawn gives a held body in the death's own tick, so the loop never runs.
  - The request is not vacuous. `GameHost::applySpawnRequest` (`game_host.cpp:1603-1690`) re-places a held body for a different pick through `resetAgent`, with `hold_until_release` taken from the request, which here is false.
- `src/unbound/session/local_respawn_test.cc:161`, `AColumnOutsideTheTeamsZoneSpawnsAtSelectSpawnsPointFromTheLoadout`, covers the relocated branch of `app::respawnLocalEgo`, where step 4 is `makeSpawnState(..., spawn_hold)`. It checks the position, suit and `hold_until_release`, but not that the body's `live.vitals.spawn_hold_remaining_ns` is the `spawn_hold` argument.

**Leftovers already fixed on the branch** (checked at `9d28c63b0`; nothing to do):
- The hardening tests `ARawAndAReliable...` and `AThrowingWelcome...` already check positions against the new request.
- `GameHost::resetTeamsForNewMode`'s `\pre` is "Between ticks", and its `\detail` allows a call on its own.
- `DeathState::respawn_refused`'s Doxygen names both setters.
- No test calls `ui::detail`.
- `k_death_cam_view_target_mm`'s `\brief` names the minimum lead.
- `DescendDeathCamPoseTest` has a yaw test inside the blend (`BeforeTheTurnEndsTheYawFollowsTheDocumentedShortArcBlend`).
- `AnEgoOutOfALiveShootoutRoundCountsARefusedRespawnLocal` checks `takeLocalChat`.
- `deathCamClearStart` is gone.

**Leftovers dropped as accepted or not testable:**
- The remaining hold's floor at 0. Both 0 and one tick give no pose, so the floor cannot be seen through the shell.
- The skatepark test's fov and aspect.
- The kill-cam skip delay counted from the death.
- `/*repeat=*/` argument comments.
- The flake watch on `death_respawn_smoke_test` (no flake seen).
- DR-3's `refused_before_death` and suicide-detection nits (harmless, as the runway says).
- Shot points named in commit messages.
- The DR-4b and DR-6 plan-wording nits (those plans are deleted).
- The `funnel.hpp` paragraph reflow ("Frame order" is a paragraph of its own again).

## Design

Modules touched: `session` (spawn_retry, client_session, local_session doc) and `shell` (shell.hpp doc, shell.cpp). The tests are in `session` and `server`. No new dependency edge. `spawn_retry` stays free of `server`: the interval comes in as a parameter.

**Retry wait.** The first wait becomes `host_interval_ns + max(k_spawn_retry_min_rto_ns, k_spawn_retry_rto_factor * stream_rto_ticks * k_physics_tick_ns)`.
- Why: a request sent inside the host's interval is answered up to `host_interval_ns` after it arrives, and the old wait (100 ms on a fast link) fired before that answer.
- The caller passes `k_spawn_request_min_interval_ns` (250 ms). On a fast link the first re-send then comes at 350 ms instead of 100 ms.
- `SpawnRetry::poll` is unchanged, so the doubling applies to the whole wait. With 350 ms the re-sends come at 350, 1050, 2450, 5250 and 10850 ms after the send.
- Cost: a Welcome that is really lost is re-requested 250 ms later than today.

**Shell nit.** In `deathCamPoseOfFrame`, the rise is `ui::topDeathCamRise(m_top_view_pose)` when `cam.from_top`, else `*cam.rise` when it has a value, else `ui::openDeathCamRise(cam.start)`. Write it as a local `ui::DeathCamRise const rise = ...;` with explicit branches, so `openDeathCamRise` runs only in the last case. The behaviour is unchanged.

### Public API sketch

`src/unbound/session/spawn_retry.hpp` (replaces the old one-parameter declaration; the file comment's last two sentences become the one below):

```cpp
// ... A request sent inside the host's spawn-request interval is answered only once that
// interval has passed; the first retry wait includes the interval, so no re-send overtakes
// a deferred answer.

/// \brief The first retry wait for a stream whose retransmission timeout is `stream_rto_ticks`
///   (ReliableStream::rtoTicks(), in ticks of k_physics_tick_ns), against a host that answers a
///   spawn request no sooner than `host_interval_ns` after its previous admitted one:
///   max(0, host_interval_ns) + max(k_spawn_retry_min_rto_ns, k_spawn_retry_rto_factor *
///   max(0, stream_rto_ticks) * k_physics_tick_ns).
/// \detail Negative arguments count as 0. The client passes k_spawn_request_min_interval_ns
///   (server/game_host.hpp). Pure.
[[nodiscard]] std::int64_t spawnRetryRtoNs(std::int64_t stream_rto_ticks,
                                           std::int64_t host_interval_ns);
```

Today's negative-tick behaviour (a negative tick count gives the floor) is kept: `max(0, ticks)` gives exactly that.

`src/unbound/shell/shell.hpp`: in the death-cam bullet (lines 268-282), replace "the top view is the one assembleFrame gets" with:

> the top view is this frame's (ui::topViewPose of the window aspect and the fov target, so it moves when either changes); death_cam.rise is built once, on the death cam's first frame, and keeps its back-off, travel start and arc control, while its travel ends at this frame's top view

`src/unbound/session/local_session.hpp:77-78`: join the two lines as "`` `tutorial` (default `{}`, i.e. no tutorial): when `tutorial.director` is non-null, ...``". Keep the wording; only the line break moves.

### Blast radius

`bazel query 'rdeps(//..., T)' | wc -l` at `9d28c63b0`:

| Target | Dependents | Change |
|---|---|---|
| `//src/unbound/session:spawn_retry` | 22 | signature |
| `//src/unbound/session:local_session` | 13 | doc line |
| `//src/unbound/shell:shell` | 14 | doc and one function body |

No shared header is touched, and `game_host.hpp` is only read.
Size: 6 production files (`spawn_retry.hpp`, `spawn_retry.cpp`, `client_session.cpp`, `shell.hpp`, `shell.cpp`, `local_session.hpp`) and 3 test files, in 2 modules plus server tests. About 20–40 coder turns.

### Derived data

None: no kernel hash, snapshot or wire change (the retry re-sends the same message, only later), no game version cut, no map or layout data.

## Acceptance criteria

- `spawn_retry.hpp` declares `spawnRetryRtoNs(std::int64_t stream_rto_ticks, std::int64_t host_interval_ns)` with the Doxygen above, and the one-parameter overload is gone.
- `spawn_retry.hpp`'s file comment no longer says "The retry does not respect the interval".
- `client_session.cpp` arms the retry with `spawnRetryRtoNs(reliable.rtoTicks(), k_spawn_request_min_interval_ns)`.
- In `shell.cpp`'s `deathCamPoseOfFrame`, `openDeathCamRise` is called only when the death cam is not `from_top` and `rise` is empty. No `value_or(` remains in that function.
- `shell.hpp`'s death-cam bullet carries the sentence above about the top view and the rise.
- `local_session.hpp` has no line that ends in "(default".
- `bazel test //...` is green, and `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`spawnRetryRtoNs(ticks, interval)`. Rewrite the four `SpawnRetryRtoNsTest` cases in `spawn_retry_test.cc` for the two-parameter form:
- `interval = 0` reproduces the old function for ticks 0..199 and for negative ticks. This class pins the floor and the product.
- `interval > 0`: the result equals the `interval = 0` result plus `interval`, for 0 ticks, for a tick count whose scaled product exceeds the floor, and for `interval = k_spawn_request_min_interval_ns`.
- A negative interval gives the same result as `interval = 0`.
- The result is monotonic non-decreasing in each argument. Sample both over a small grid.
- Do not test the values of the constants (100 ms, factor 2, 250 ms); use the named constants.

`round_ids_smoke_test.cc`:
- Replace the zero-trip `!j.hasBody()` loop with a bounded wait (at most 50 `j.step()`) on the effect of the spawn request: the joiner's body exists and its `spawn.hold_until_release` is false.
- Assert that the wait ended on that condition. The message says the spawn request re-placed the held body.
- If the body is never released, the test reports that rather than passing vacuously.

`local_respawn_test.cc`:
- In the relocated-column case (`AColumnOutsideTheTeamsZone...`), also assert that the ego's `live.vitals.spawn_hold_remaining_ns` equals the `spawn_hold` argument (`k_hold`).
- In the requested-position case (`AValidColumnSpawnsAtTheRequestedPosition`), assert that it equals the request's `initial_state` hold.
- If both are the same value in the fixture, make them differ in the relocated case so the assertion can tell the branches apart.

Smoke: the existing loopback tests run the retry end to end through `ClientSession` and must stay green: `death_respawn_smoke_test`, `net_session_test`'s spawn-request interval cases (`:2594`, `:2635`) and `game_host_hardening_test`.

Must not test: the doc sentences, the shell's call count of `openDeathCamRise` (internal), or the absolute re-send times on a real link.

## Playtest steps

None new; P-FUNNEL-40 (twenty deaths over a real link) already exercises joiner re-picks. Supersedes nothing.

## Sequencing

1. `spawn_retry.hpp/.cpp`: the two-parameter `spawnRetryRtoNs` and the file comment. In the same step, `client_session.cpp:1258` passes `k_spawn_request_min_interval_ns`, and the four `SpawnRetryRtoNsTest` calls get `, 0` as a second argument so the tree builds. The tester rewrites those cases afterwards. Commit: "Spawn retry: the first wait includes the host's spawn-request interval".
2. `shell.cpp` (the rise without `value_or`) and `shell.hpp` (the top-view sentence). Commit: "Death cam: the fallback rise is built only without a built rise; the top view is documented per frame".
3. `local_session.hpp` line join. Commit: "Local session: rejoin the tutorial paragraph".

Each step builds on its own. Steps 2 and 3 touch files disjoint from step 1.

## Open questions

None.
Decided with the developer on 2026-12-21:
- Accept the 7.4 ms hitch for the merge and keep ISSUE 26-12-20-10 open.
- Merge with ISSUE 26-12-21-10 open.
- The retry respects the host's spacing.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: negatives are defined).
- [x] Every number has a source (250 ms `game_host.hpp:147`, 100 ms and factor 2 `spawn_retry.hpp`), and the 350 ms and re-send times were recomputed from them.
- [x] Every "Current state" claim is cited from code read at `9d28c63b0`.
- [x] No geometric premise; derived data: none.
- [x] No new playtest steps; no issue closed; the issue IDs named exist.
- [x] No new dependency edge.
- [x] Blast radius filled in; no shared header.
- [x] Simulation untouched.
- [x] Every "In" line has a criterion or a test-contract entry.
- [x] Open questions empty.
