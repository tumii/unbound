# Netcode scrutiny: analysis + fix plan (executed in this session)

Scope: the physics<->netcode loop (prediction / reconciliation / input transport).
Non-netcode findings live in `side_findings.md`.

## Part 1 — Is the algorithm sound?

### Verdict on the design question (sub-tick event-driven vs fixed ticks)

**Fixed 100 Hz ticks with tick-quantized input is the right call. Keep it.**
The observed failures are NOT caused by tick quantization — they are implementation
bugs (below). Reasons to keep fixed ticks:

1. **The sim itself demands it.** Authoritative state is rounded to integer mm
   every step; the integrator is dt-sensitive. An event-driven "simulate from
   last event to now" scheme produces variable step boundaries, so the same
   nominal trajectory rounds differently depending on when events arrived —
   determinism then requires both ends to reproduce the *exact same variable
   step sequence*, which makes rollback/replay and snapshot comparison far
   harder for zero gameplay benefit at a 10 ms tick.
2. **Rollback cost is bounded and predictable** (N ticks = N stepWorld calls).
   Event-driven rollback must re-split time around every event.
3. **Sub-tick precision is a *refinement*, not an architecture**: the standard
   approach (Source 2 sub-tick, Quake serverTime) keeps the fixed integrator
   and adds a sub-tick time offset *inside* the input for fire/edge events so
   hit registration can interpolate. That can be layered on later without
   touching anything built now. Same for smoothness: it's render-side
   interpolation, never sim-side.

So: Opus's advice was right in principle — but the implementation broke the one
invariant that makes tick-quantized prediction work (see F1).

### The invariant the code violates

Client-side prediction converges **only if the server applies input i at the
same sim tick the client predicted with it.** Then reconcile = adopt snapshot
at tick s (server consumed exactly inputs tagged ≤ s), replay logged inputs
tagged s+1..now → bit-identical to what the server will compute. Any tick
misalignment makes even a *perfect* prediction diverge on every snapshot.

## Part 2 — Implementation flaws found (netcode loop)

- **F1 (root cause of the wobble/desync): no input↔tick mapping anywhere.**
  `PlayerInputState::timestamp` is *render-thread wall-clock* time
  (`main.cpp sampleInput(tickFromNanos(now_ns))`), unrelated to sim ticks.
  The server applies inputs at arbitrary ticks: latest-wins (`GameServer::
  setInput`) in local mode; "one per tick in arrival order" (`GameHost` jitter
  buffer) in UDP mode. The client replays the same inputs at *different* ticks
  than the server applied them → systematic rubber-banding while moving,
  ~latency-sized input loss per correction (admitted in the main.cpp comment).
  Verified: the physics never reads `input.timestamp` (dash/regen use agent
  state ticks), so the field can be re-purposed as a sim-tick tag safely.

- **F2 (root cause of the respawn desync): world tick derived from
  `agents.front().timestamp`** (`world_step.cpp`). `GameHost::respawnLocal`
  resets the host ego (vector front) with a `makeSpawnState` whose timestamp is
  0 → the *world tick jumps backward to ~0* on the next tick. Consequences:
  the joiner's monotonic snapshot guard (`snap_ns > last_applied_ns`) rejects
  every later snapshot → the client is permanently frozen out of corrections
  (perceived as world/slice desync); projectile expiry / explosion fade /
  shield regen all compare against the now-inconsistent clock. Also hits
  client respawn (`resetAgent` leaves the agent's clock at 0, permanently
  trailing the world tick).

- **F3: no clock sync / lead management.** Client and server tick loops
  free-run on separate machines' `steady_clock`s. The client neither runs a
  controlled lead ahead of the server (needed so inputs arrive *before* their
  tick) nor corrects drift; over minutes the offset wanders unboundedly.

- **F4: rejoin input deadlock.** `GameHost::m_last_input_ns` is never reset;
  input timestamps are epoch'd to each client *process* start. A reconnecting
  client's timestamps restart near 0 < last applied → **all its inputs are
  rejected forever**. Fixed structurally by tick tags (server-epoch, comparable).

- **F5: jitter buffer can still drop fire edges** — the exact bug it was built
  to fix: >8 queued inputs (client faster / burst after stall) drop oldest.
  With tick tags the buffer keys on the tick, consumption is exact, and a cap
  only drops genuinely-late inputs.

- **F6: any stray/garbage UDP datagram kills the process.** `messageType()`
  throws; `GameHost::poll` / `runClientThread` call it uncaught inside a
  jthread → `std::terminate`. A port scan crashes the host.

- **F7: mid-session duplicate/stale Welcome resets the client.** UDP can
  duplicate; the client re-emplaces its GameClient from an *old* Welcome world,
  nuking prediction state.

- **F8: stale input applies after respawn.** `resetAgent` keeps the agent's
  latest-wins input (e.g. `fire_held`) buffered → the fresh spawn fires/moves
  by itself until the next real input.

- **F9: tests green ≠ netcode works.** No test asserts the property that
  matters: *ego convergence under latency*. `ReconcileToCurrentSnapshot...`
  feeds the server at the same tick as the client (zero-latency direct
  setInput) — the app can't do that. Session tests only count snapshots and
  projectile existence.

## Part 3 — The fix (executed now)

Design: **tick-tagged input + client lead**, the minimal correct realization of
the locked doctrine (server-authoritative + snapshot correction, input
quantized to the tick).

1. **World tick self-advances**: `stepWorld` sets `next.tick = prev.tick + dt`
   (never from an agent), and stamps every stepped agent's timestamp to the
   world tick — agent clocks can no longer drift from the world clock. (F2)
2. **Spawn stamping**: `GameServer::addAgent/resetAgent` stamp
   `state.timestamp = world.tick`, set `prev_position = position`, and clear
   any buffered input for that id. (F2, F8)
3. **Tick-tagged input**: `GameClient::predict` stamps the input with the tick
   it produces (`world.tick + dt`), logs it, and returns the stamped input —
   callers transmit *that*. `GameServer::queueInput` buffers per agent keyed by
   the tag; `tick()` applies the input whose tag == the tick being produced,
   else coasts on the last applied (latest-wins `setInput` kept for the local
   ego and bots). Late tags are dropped (counted). `GameHost` routes decoded
   input batches straight into `queueInput` (jitter buffer + `m_last_input_ns`
   deleted). (F1, F4, F5)
4. **Client lead pacing** (both networked paths in main.cpp): the client runs
   `lead` ticks ahead of the latest snapshot (loopback: exactly
   latency_ticks+1; UDP: fixed configurable lead, resynced against each
   snapshot's tick, 0–4 predict steps per loop) so inputs arrive before their
   tick and clock drift is bounded by snapshot cadence. (F3)
5. **Transport robustness**: catch per-datagram decode errors in every receive
   loop; ignore Welcomes not newer than the last adopted; clear stale
   authoritative projectile/explosion overlays on Welcome. (F6, F7)
6. **Tests that pin the real property**:
   - *Corrections are no-ops*: passive world + latency-only link + correct lead
     ⇒ `applySnapshot` must not change the client's world (bit-equal
     signature). This is THE convergence property F1 broke.
   - *Respawn keeps the clock monotonic*: respawnLocal mid-session ⇒ world
     tick strictly increases, snapshots keep applying.
   - Existing suites updated to the stamped-input flow.

### Deferred follow-ups (in order of value)
- ~~Render-side correction smoothing~~ DONE 2026-07-03 (`CorrectionSmoother`,
  app/session.cpp) — reconcile deltas decay over ~60 ms, >2 m snaps.
- ~~Remote-entity interpolation at snapshot cadence~~ DONE 2026-07-04
  (`client/snapshot_interpolator`) — delayed-clock playback + id-lerp +
  age re-base onto the predicted clock.
- ~~Own-projectile prediction~~ DONE 2026-07-04 (session.cpp runClientThread):
  own-owned projectiles render from the PREDICTED world (instant muzzle, full
  100 Hz density, deterministic ids match the server's); their snapshot copies
  are filtered from the interpolated set so each round renders once.
- Remote-shooter round density: a remote round living < one snapshot period
  can never appear in any snapshot (display-only gap; server physics/damage is
  complete). Fix later via higher snapshot rate or a fire-event stream.
- ~~Adaptive lead from measured RTT~~ DONE 2026-07-04: `k_ping`/`k_pong`
  latency probe (opaque i64 stamp, host echoes; every 500ms, EWMA-smoothed);
  the client lead follows ceil(rtt/2) + 2 ticks margin, clamped [2, 20].
  Possible refinement: also steer by the server's late-input counter.
- ~~Sub-tick click loss~~ DONE 2026-07-04: `sync/latched_input_buffer` -- the
  render->sim hand-off latches every button press until the sim consumes it,
  so a <10 ms click can no longer vanish between two 100 Hz reads (all modes).
  Note: multiple full click cycles inside ONE tick still collapse to one held
  tick -- that residue is the sub-tick-offsets item below.
- ~~Delta-compressed snapshots~~ DONE 2026-07-04: `sync/byte_delta` (generic,
  schema-agnostic run-based diff, bounds-checked decode) + `k_snapshot_ack` /
  `k_delta_snapshot` messages. Client acks each applied tick and keeps the
  canonical serialized bytes as baselines (re-serialization is bit-exact);
  the host deltas against the acked baseline when cached AND smaller, else
  sends fulls -- loss-safe by construction (deltas name their base; no acks
  ⇒ fulls forever). Regression: `game_host_test` `SendsDeltaSnapshotsOnceAcked`
  (bit-exact reconstruction + actually smaller).
- Sub-tick fire offsets inside the input (hit-reg refinement; layout change).
