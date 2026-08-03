# Playtest & risk notes — prediction-buffer branch

For testers on **GPU-capable machines**. The dev container this was built in
**lacks `glslc`**, so the render3d/app path was **never compiled or run** there —
every visual/gameplay claim below is **unverified by the author** and needs a
real build + playtest. Trim items as you confirm them.

## Build / compatibility
- Non-render targets are green in-container (31 test targets). On a GPU box,
  `bazel build //...` / `bazel test //...` builds the app + shaders.
- **Wire format bumped to v4** (two-tier snapshots). Client and server **must be
  the same build** — a mixed build fails to parse (bad magic/version → throws).
  Dev formats are unversioned by design; just rebuild both ends.

## What landed on this branch
- **A0** shared interpolation helper (`core/interp.hpp`) — unit-tested.
- **A1/A2** agent sub-tick render interpolation (ego + bots, 2D + 3D) — **not
  compiled here**.
- **B1** `DespawnEvent` in the sim event stream.
- **B2/B3** reliable server→client event stream + `GameHost` broadcast.
- **B4** client reconstructs remote projectiles from fire events (fixes the
  round-density artifact).
- **B2b/B5** two-tier snapshots (lean = agents; full = +projectiles/explosions);
  own predicted shots preserved on a lean apply.
- **B6** client remote fire/explosion sounds now come from the reliable event
  stream (compile-verified here; perceptual behavior needs playtest).

## Needs careful playtesting

### 1. Agent sub-tick interpolation (A1/A2) — RENDER, NOT COMPILE-VERIFIED HERE
- Both render paths (2D and 3D): ego + bots should **glide** between 100 Hz ticks
  (no stepping) at high frame rates.
- Capsule + nameplate + shield shell + ski glow + thruster plume must all stay
  **together** on each agent (all read the interpolated position).
- First person: ego body/plate stay hidden as before (unchanged).
- Third/side view: the ego capsule is interpolated but the **camera follows the
  raw position** (deliberate) — watch for any objectionable capsule/camera
  decoupling (expected sub-tick / negligible).
- No regression to the 3D projectile head interp or the 2D swept projectiles
  (both untouched).
- **RISK:** `main.cpp` could not be compiled in the container (no `glslc`). The
  edit mirrors the existing projectile-head interpolation pattern and passed the
  clang-tidy naming check via the language server, but the **first real compile
  is your GPU build** — watch the 3D entity / nameplate / 2D `drawPlayer` areas.

### 2. Remote projectile reconstruction (B4) — needs a REAL host + join
- Use an actual host (`./play --host`) + joiner (`./play --connect IP`). The
  **simulated-ping local mode does NOT use the event channel yet** (see risks),
  so reconstruction is only active in real networked play.
- Remote players' projectiles should appear at **full rate** — fast/short-lived
  rounds that used to blink out (round-density artifact) now render.
- Trajectories look correct and smooth (sub-tick); rounds **end** correctly
  (explosion/impact), no lingering ghosts.
- Own shots still fire instantly (predicted) and render **once** (no double).
- Damage/kills unchanged — server-authoritative; reconstruction is visual only.
- **RISK:** reconstruction re-simulates against the **static map**; a round
  hitting a **moving** player ends on the server's despawn/explosion event
  (reliable, retransmitted). On a very lossy link a brief ghost until the event
  arrives is possible. Damage is unaffected.

### 3. Two-tier snapshots (B2b/B5) — WIRE FORMAT v4
- Own predicted projectiles must **not flicker/vanish** between full snapshots
  (full = every 4th snapshot ≈ 5 Hz; lean ≈ 20 Hz).
- Reconnect/rejoin (incl. host restart) still converges; the first snapshot to a
  joiner is full.
- Remote entities correct; delta compression still works (no desync).

### 4. Remote sounds from events (B6) — needs a REAL host + join
- Every remote shot/blast should now produce a sound (event-driven), including
  fast/short-lived rounds that used to be silent (the old snapshot-sampled path
  missed them). Own shots still sound once, instantly (local).
- **Caveat (not a bug):** there is no client-side look-ahead lead yet — remote
  sounds play when their event arrives (~RTT), inherent to networked play.
  **Kill/death sounds are still not wired** (they need death events on the wire).

## Known temporary regressions / gaps
- **Simulated-ping local mode** (`k_simulated_ping_ms > 0`, `runPhysicsThread`)
  does **not** carry the event channel — reconstruction + event sounds are
  inactive there; it still samples remote projectiles from snapshots. Use a real
  host + join to exercise the new path.
- **Kill/death sounds** are not wired yet (need death events on the wire).

## Determinism / safety (should be unaffected — but confirm in play)
- Server stays authoritative for damage/death; reconstruction never feeds the
  predicted world used for damage.
- `WorldStepEvents` is a side-channel; `replay_test` confirms determinism is
  unchanged.

_Updated as B6 / Phase C land._
