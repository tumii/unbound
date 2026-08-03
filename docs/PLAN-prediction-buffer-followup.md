# Plan: prediction-buffer follow-ups

Forward path only. The landed work — Phases A + B of
[PLAN-prediction-buffer.md](PLAN-prediction-buffer.md) — lives in code and in
[PLAYTEST-prediction-buffer.md](PLAYTEST-prediction-buffer.md); this doc holds
what is **not yet done**. At merge, move landed capability into STATUS.md and
trim PLAN-prediction-buffer.md per GUIDELINES "Living plans".

## Landed (context, playtest-pending on a GPU box)
- **Phase A** — agent sub-tick render interpolation (both paths), shared
  `core/interp.hpp`.
- **Phase B** — reliable server→client event stream (`net/reliable_events`),
  `GameHost` broadcast, client remote-projectile reconstruction
  (`client/remote_projectile_reconstructor`, fixes the round-density artifact),
  two-tier snapshots (lean/full, own-shot preserving), event-derived remote
  sounds.

## 1.3 — Unified simulation buffer + future positioning

Promote the client's separate `StateHistory` rollback + look-ahead into **one
sliding buffer `[now-n … now … now+m]`** behind a generalized
`state@T = latest keyframe + roll forward` engine, reused by:
- (a) live remote reconstruction — today's `RemoteProjectileReconstructor` is a
  step-forward-from-fire-event slice of exactly this;
- (b) replay/preview scrolling (browser map preview; spool back/forth);
- (c) a future sparse/scoped-ghost netcode.

Fold in **future positioning**: a speculative future window `[now+1 … now+m]`
forward-simulating *held* local input for effect scheduling, render priming, and
predicted-position smoothing/overlay. **Binding:** positions are never *sourced*
from the future window (effects/priming only).

Depends on: Phase B's reconstruct-on-rollback seam (landed).
Out of scope (its own later plan): the full priority/scoping/bandwidth-budget
ghost system; per-relevance sparse snapshot rates.
Anticipated files: `client/game_client.*`, `sync/state_history.*`,
`app/session.*`, a new buffer module, `serve/*` (preview/replay).

## Phase C — trajectory-trace rendering rework (review + playtest FIRST)

Replace fading per-snapshot trail dots with real traces that start at the fire
position and track the actual trajectory (line/ribbon). ISSUES flags this as
"needs its own review/plan"; do it **after** playtesting Phases A/B — the traces
build on the now-reconstructed trajectories + fire events, and the look is a
visual judgment.

Approach:
- Single source `render/visuals.hpp` "Trails" (both paths already consume it).
- **Local/host:** build a trace from the fire event's muzzle + the projectile's
  actual per-tick path (3D already interpolates the head; 2D uses swept
  capsules) — a tapered ribbon/line along the path instead of a dot per snapshot.
- **Remote (client):** `RemoteProjectileReconstructor` already yields the exact
  per-tick trajectory — feed the same trace builder from it (no snapshot dots).
- Retire the dot renderer once both paths use traces.

Verification: **GPU build + playtest only** (render path is unbuildable in the
CI container — no `glslc`). Add a pure geometry unit test for any new
path-sampling helper (mirror `app/projectile_tracer`'s `buildTracerStreak`).
Risk: entirely render-side + perceptual; keep it behind `visuals.hpp` so both
paths stay in sync.

## Tracked follow-ups (file into ISSUES.md at merge)
- **Simulated path:** wire the reliable event channel into `runPhysicsThread`
  (needs a `ReliableEventSender` on the in-process host side; `LoopbackLink`
  doesn't carry `k_events` yet). Until then, reconstruction + event sounds are
  real-play only.
- **Kill/death sounds:** add a death kind to the reliable event channel
  (`NetGameEvent` has none) and sound it client-side
  (`WorldStepEvents.deaths` carries attribution).
- **Client sound look-ahead:** deterministic terrain-impact despawns could lead
  the explosion sound a few ticks; agent-hit despawns arrive at RTT.
- **Cleanup:** `RemoteProjectileReconstructor::ingest()` has an unused
  `constraint` param — drop it or use it.
