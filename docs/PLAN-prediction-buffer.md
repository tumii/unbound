# Plan: unified prediction buffer (history + future)

Proposed, phased; **remaining phases only** (done work lives in
[STATUS.md](STATUS.md)). The through-line for precise sound scheduling,
sub-tick render smoothing, and correct remote reconstruction. Already landed:
typed timestamped `FireEvent`/`ExplosionEvent` (with `projectile_id`) from
`stepWorld` (`events()`); scheduled mixed audio (`SoundMixer`, `play_at_ns`);
the Phase 1b look-ahead lead (small–small projectile collision cut +
`lookAheadExplosions` scheduling explosion sounds ~3 ticks early on the
authoritative paths, id-deduped); and sub-tick **projectile** head
interpolation in the 3D render path (part of the tracer rework — agents and
the 2D path still render snapped tick positions).

## The idea

One sliding simulation buffer per session: `[now-n … now … now+m]`.

- **`now` (leading edge)** — the latest tick with the local player's freshest
  input baked in. Positions are presented from here (zero added ego latency).
- **Future `[now+1 … now+m]`** — speculative, assuming *held* local input.
  Consumed for **effect scheduling** (sound now; tracers later) and render
  priming. Positions are *not* taken from here.
- **History `[now-n … now-1]`** — rollback substrate for late/remote info.

Steady state extends the frontier one step per tick (the work the sim already
does); the future window recomputes only on invalidation (new local input, or
a server event inserted in the past).

## Correctness boundaries (binding)

- **Server stays authoritative for damage and death.** Locally re-simulated
  remote projectiles are trajectory/presentation/effect-timing only.
- **The look-ahead never mutates authoritative state** — runs on a copy,
  emits its event list, is discarded.
- **History depth `n` must cover max network delay** — `StateHistory` holds
  256 ticks (2.56 s), ample.

## Producer discipline: authoritative vs predicted (binding)

`stepWorld` events are produced once per tick — safe on the pure server-side
paths (`GameServer::events()` / `GameHost::events()`). A **predicted client
replays** on every reconcile, so predict-time events would re-fire; the
idempotent seen-set producer (`SoundDiffer`) is the correct tool there and
**stays** on the predicted paths. Remote sounds on a client stay
snapshot-derived until the server sends fire/impact events (Phase 3).

## Remaining phases

**Phase 2 — sub-tick render interpolation for agents; unify interpolation.**
- Projectiles already interpolate sub-tick in 3D; extend the same
  wall-clock-fraction interpolation to AGENTS (ego + bots) and to the 2D
  path, so all rendered motion glides between ticks. Unify the local path
  with `SnapshotInterpolator` so remote + local share one interpolation
  model.
- Coordinates with the ISSUES backlog item "projectile/trail rendering
  rework" (full trajectory traces from fire events) — plan the two together.

**Phase 3 — full symmetric buffer + remote reconstruction.**
- Promote history + future into one buffer; insert server fire/impact events
  at their true past tick and replay forward (rollback exists in
  `GameClient`/`StateHistory`).
- Client re-simulates remote projectiles from fire events instead of 20 Hz
  position sampling → full-rate remote rounds + correct sub-tick positions +
  correct effect timing. Damage/death stay server-authoritative.

## Costs / risks

- Recompute burst on local-input change, bounded by `m`; mitigated by the
  small–small removal.
- Remote-body extrapolation can rarely mistime a remote hit sound by a tick;
  never affects the sim.
- **Not a latency reducer** — precise timing + smoothness + audio lead only.

## Touch list (remaining)

Phase 2: `app/main.cpp` (agent sub-tick interpolation, both render paths),
`client/snapshot_interpolator.*`. Phase 3: `client/game_client.*`,
`sync/serialization.*` + `net/messages.*` (fire/impact events on the wire),
`app/session.{hpp,cpp}`.
