# Plan: unified prediction buffer — remaining phases

Forward path only. Landed capability (typed event stream, scheduled audio,
look-ahead lead, agent + projectile sub-tick interpolation, the reliable
server→client event stream, remote-projectile reconstruction, two-tier
snapshots) lives in [STATUS.md](../STATUS.md); deferred residue is filed in
[ISSUES.md](../ISSUES.md).

## Correctness boundaries (binding)

- **Server stays authoritative for damage and death.** Locally re-simulated
  remote projectiles are trajectory/presentation/effect-timing only.
- **A speculative future window never mutates authoritative state and
  positions are never sourced from it** — effect scheduling and render
  priming only.
- **Producer discipline:** `stepWorld` events are produced once per tick on
  authoritative paths; the predicted client replays on reconcile, so the
  idempotent `SoundDiffer` stays on predicted paths.

## Phase 1.3 — unified simulation buffer + future positioning

Promote the client's separate `StateHistory` rollback + look-ahead into **one
sliding buffer `[now-n … now … now+m]`** behind a generalized
`state@T = latest keyframe + roll forward` engine, reused by:
- (a) live remote reconstruction — today's `RemoteProjectileReconstructor` is
  a step-forward-from-fire-event slice of exactly this;
- (b) replay/preview scrolling (browser map preview; spool back/forth);
- (c) a future sparse/scoped-ghost netcode.

Fold in **future positioning**: a speculative window `[now+1 … now+m]`
forward-simulating *held* local input for effect scheduling and render
priming (see binding rule above). History depth `n` must cover max network
delay — `StateHistory` holds 256 ticks (2.56 s), ample.

Out of scope (its own later plan): the full priority/scoping/bandwidth-budget
ghost system; per-relevance sparse snapshot rates.
Anticipated files: `client/game_client.*`, `sync/state_history.*`,
`app/session.*`, a new buffer module, `serve/*` (preview/replay).

## Phase C — trajectory-trace rendering rework (review + playtest first)

Replace fading per-snapshot trail dots with real traces that start at the fire
position and track the actual trajectory (line/ribbon). Do it **after** the
playtest of the landed reconstruction work (ISSUES "Playtest-confirm
backlog") — the traces build on reconstructed trajectories + fire events, and
the look is a visual judgment.

- Single source `render/visuals.hpp` "Trails" (both paths already consume it).
- **Local/host:** trace from the fire event's muzzle + the projectile's actual
  per-tick path — a tapered ribbon/line instead of a dot per snapshot.
- **Remote (client):** `RemoteProjectileReconstructor` already yields the exact
  per-tick trajectory — feed the same trace builder from it.
- Retire the dot renderer once both paths use traces.

Verification: unit-test any pure path-sampling helper (mirror
`app/projectile_tracer`'s `buildTracerStreak`); the look itself is a user
playtest. Subsumes ISSUES "Projectile/trail rendering rework" and "Chaingun
tracer look" when done.
