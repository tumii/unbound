# Plan: unified prediction buffer (history + future)

Proposed, phased. The through-line for precise sound scheduling, sub-tick render
smoothing, and correct remote reconstruction. Supersedes the ad-hoc
`SoundDiffer` world-diffing. See [TARGET.md](TARGET.md) for the destination,
[STATUS.md](STATUS.md) for what exists, [ISSUES.md](ISSUES.md) for the smaller
bugs this closes (remote-round density, dead-bot names are unrelated).

## The idea

One sliding simulation buffer per session: `[now-n … now … now+m]`.

- **`now` (leading edge)** — the latest tick with the local player's freshest
  input already baked in. Positions are presented from here, so the ego keeps
  **zero added latency** (unchanged from today).
- **Future `[now+1 … now+m]`** — speculative, assuming *held* local input.
  Consumed for **effect scheduling** (sound now; tracers / muzzle flashes
  later) and render priming. Positions are *not* taken from here.
- **History `[now-n … now-1]`** — rollback substrate for late/remote info.

This is one structure with two read points (positions at `now`, effects from
the future window). There is no uniform display delay — that alternative is
dropped.

**Amortized cost.** Steady state extends the frontier by exactly **one step per
tick** — the same work the sim already does. The future window is recomputed
only on *invalidation*: a new local input (re-roll the ego's own cheap
trajectory), or a server event inserted in the past. Projectile interactions are
re-evaluated only when the ego's change actually alters an interaction.

## Correctness boundaries

- **Server stays authoritative for damage and death.** Locally re-simulated
  remote projectiles are for **trajectory / presentation / effect-timing only** —
  never retroactively apply damage or kill the ego from a re-simmed remote
  round. This is today's "predict own agent; everyone else corrected by
  snapshot" rule, extended to remote projectiles. Hits/deaths land when the
  server confirms them.
- **The look-ahead never mutates authoritative state.** It runs on a copy for
  its event list, then is discarded — the same "can't desync anything"
  discipline as `CorrectionSmoother` / `SoundDiffer` today.
- **History depth `n` must cover the max network delay `z`** (to insert a remote
  event that far back and replay forward). `StateHistory` holds 256 ticks
  (2.56 s) — ample.

## Determinism enablers

- **Projectiles are input-independent once fired** (`stepProjectile` is a pure
  function of world + map), so their impacts are reliably predictable `m` ticks
  ahead. Only the ego's own body — and extrapolated remote bodies — are
  input-dependent within the window.
- **Remove small–small projectile collisions.** Chaingun rounds don't collide
  with each other; small still deflects large; large–large is unchanged. One
  `if (isSmall(kind[i]) && isSmall(kind[j])) continue;` at the ball-vs-ball pair
  loop (`projectile.cpp:478`), `isSmall` a constexpr per-kind predicate
  (chaingun = small). Cuts the O(n²) that many fast bullets dominate *and*
  removes the least-predictable (fast glancing) interactions from the
  look-ahead. Composes with the existing sweep-and-prune broad-phase.

## Events-channel constraint (resolved)

`physics/events.hpp` must not cycle with `projectile.hpp` (which includes it).
Rather than downgrade `kind` to a raw byte, the enum is DATA and now lives in a
neutral leaf header `physics/projectile_kind.hpp` that both `events.hpp` and
`projectile.hpp` consume (see GUIDELINES "separate data from algorithm"). So
`FireEvent`/`ExplosionEvent` stay **strongly typed** — `TickPoint`,
`Vec3Point<ExactLength>`, `Vec3<ExactSpeed>`, and a real `ProjectileKind`.
`FireEvent` carries tick, owner, id, kind, spawn position, spawn velocity —
enough to deterministically reconstruct the shot on a remote client. **Done in
Phase 0.**

## Producer discipline: authoritative vs predicted (important)

`stepWorld` events are authoritative and produced **once per tick** — safe to
consume directly on the pure server-side paths (dedicated server, listen-server
host, local non-networked), via `GameServer::events()` / `GameHost::events()`.
But a **predicted client replays** inputs on every reconcile (`applySnapshot`
re-runs `stepWorld` many times), so consuming predict-time events there would
re-fire a sound per replay. The idempotent seen-set producer (`SoundDiffer`,
keyed by projectile id / explosion key) is the correct tool for predicted /
replayed worlds and **stays** on those paths — enhanced only to stamp the
entity's `spawn_timestamp` onto the event. So `SoundDiffer` is not deleted; it
shrinks to the predicted paths. Remote sounds on a client stay snapshot-derived
until the server sends fire/impact events over the wire (Phase 3).

## Phases — increments toward the one buffer; each ships value alone

**Phase 0 — typed timestamped events. DONE (foundation).**
- ✅ `ProjectileKind` extracted to neutral `projectile_kind.hpp`; strongly-typed
  `FireEvent`/`ExplosionEvent` added to `WorldStepEvents`, emitted by `stepWorld`
  where it mints a projectile id / spawns an `Explosion`, via the existing
  `events_out` out-param (pure side-channel, unit-tested in `replay_test`).
- ✅ Exposed as `GameServer::events()` / `GameHost::events()` for the
  authoritative paths.
- ⏭ Phase 0b (next): `SoundEvent` gains `when_ns`; authoritative paths
  (`session.cpp` host / local-non-networked) push sounds from the event stream;
  predicted paths keep the (timestamp-stamped) `SoundDiffer` per the discipline
  above.

**Phase 1a — scheduled, mixed audio. DONE.**
- ✅ `SoundEvent` carries `play_at_ns` (a steady_clock target; producers stamp
  it, and both threads share the process-monotonic clock — no separate anchor
  needed).
- ✅ A pure, unit-tested `SoundMixer` (schedule + `renderChunk`) **mixes**
  overlapping tones (a hit and its remote confirmation sound at once) instead of
  the old serialize-into-one-stream-and-drop-bursts; `runSoundThread` drives it
  in 10ms chunks with ~20ms buffered.
- ✅ Producers split: authoritative paths (host, local-non-networked) push from
  `events()` (`pushEventSounds`); predicted paths (client, local-networked) keep
  the idempotent `SoundDiffer`. All stamp `play_at_ns` (= now, for now).

**Phase 1b — the look-ahead lead (next).**
- Small–small projectile collision cut (point b): the one-liner + `isSmall`
  predicate — makes the look-ahead cheap and its predictions reliable.
- Throwaway `m`-ahead producer on the authoritative paths: step a copy forward
  with held input, schedule explosion sounds at their *future* `play_at_ns` so
  they land exactly on the impact tick (the "~20ms in advance" lead). Dedup
  against the authoritative play via the exploding projectile's id (add
  `projectile_id` to `ExplosionEvent`). Skipped when no projectiles are aloft.

**Phase 2 — sub-tick render interpolation; retire the trail crutch.**
- Render each entity at the sub-tick point between its two most recent ticks
  (projectiles already carry `prev_position`; extend to agents). The trail smear
  becomes optional eye-candy, not a correctness crutch.
- Unify the local path with `SnapshotInterpolator` so remote + local share one
  interpolation model.

**Phase 3 — full symmetric buffer + remote reconstruction.**
- Promote history + future into one buffer; insert server fire/impact events at
  their true past tick and replay forward (rollback already exists in
  `GameClient` / `StateHistory`).
- Client re-simulates remote projectiles from fire events instead of 20 Hz
  position sampling → full-rate remote rounds (closes remote-round density) +
  correct sub-tick positions + correct effect timing; an in-progress explosion
  renders at its true phase.
- Damage / death stay server-authoritative (boundary above).

## Costs / risks

- Recompute burst on local-input change, bounded by `m`; mitigated by the
  small–small removal and by re-evaluating projectile interactions only when the
  ego's change touches them.
- Audio mixing is genuinely new (SDL: sum buffers, or multiple device streams).
- Remote-body extrapolation can rarely mistime a remote hit sound by a tick;
  never affects the sim.
- **Not a latency reducer** — precise timing + smoothness + audio lead only.

## Touch list

`physics/events.hpp`, `physics/world_step.cpp`, `physics/physics_world.cpp`,
`physics/projectile.{hpp,cpp}` (isSmall + pair skip), `audio/sound.{hpp,cpp}`,
`audio/sound_player.cpp`, `app/session.{hpp,cpp}` (drop `SoundDiffer`, anchor,
look-ahead producer); Phase 2/3 also `client/snapshot_interpolator.*`,
`client/game_client.*`, `app/main.cpp`.
