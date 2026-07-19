# Known issues & smaller TODOs

Open, self-contained items — safe to hand to a cheap agent or pick off between
larger work. Closed items are not kept here (see git history). "Next big thing"
lives in [TARGET.md](TARGET.md)'s feature horizon, not here.

## Correctness / robustness

- **Forged-Hello session hijack.** `UdpChannel` only lets a `Hello`-typed
  datagram (re)latch the served peer, but a *forged* Hello from a third party
  can still displace it. Full fix: a per-session token carried in every
  datagram, checked server-side.
- **Zero-armor invincibility.** Exactly 0 armor reads as alive-but-unkillable (a
  `<= 0` vs `< 0` threshold error). Deferred until after the mp-units Vec3
  migration to avoid churn; low player impact.
- **WebSocket peer-slot parking.** A stalled, never-handshaking TCP
  connection can park `WebSocketChannel`'s single peer slot indefinitely:
  accept only happens while peerless and nothing times out a pending
  handshake. Fix: a handshake deadline that drops the pending fd. Same class
  as the forged-Hello token gap.
- **Hit-confirm delivery is loss-tolerant one-shot** (`k_hit_confirm`, host →
  joiner): a dropped datagram silently loses that marker (cosmetic, accepted).
  The Phase 3 event stream can subsume it later.
- **Remote-shooter round density (display only).** A *remote* projectile whose
  whole life fits between two 20 Hz snapshots never appears on screen. Server
  physics/damage are complete; this is a sampling artifact. Fix later via a
  higher snapshot rate or a fire-event stream (the same stream stats/sounds
  want).

## Netcode polish (deferred, non-blocking)

- **Sub-tick fire offsets** for hit-registration: carry a sub-tick time offset
  inside the fire input. Needs a wire-layout change; do when hit-reg matters
  competitively. (Also closes the residue where several click cycles inside one
  tick collapse to one.)
- **Steer the client lead by the server's late-input counter** in addition to
  measured RTT.
- **`GameServer` retains an unread `StateHistory`** (`history()`): recorded
  every tick, never consumed — no lag-compensated hit-rewind exists yet.
  Build that consumer or stop retaining the history.
- **UDP snapshot fragmentation/chunking.** `UdpChannel` assumes one message
  fits one datagram (≤64 KiB, realistically path MTU). A serialized snapshot
  that outgrows this is silently undeliverable — add chunking/fragmentation
  (or bound snapshot size) when worlds grow.

## Stats / scoreboard (mostly done)

- **Server-browser stats summary** — the last unbuilt piece: fold a
  top-players / summary line into `k_server_info` so the Play tab shows more
  than the player count. (Accumulation, `k_stats` broadcast, and the Tab
  scoreboard overlay are done.)
- **`GameServer::m_stats` is never pruned** — kept for all ids ever seen. Bound
  it if a dedicated server runs very long with many reconnects.
- Bots appear on the scoreboard (they have ids and take/deal damage); filter
  them out if that's unwanted.
- **Dead bots show as "agent N" on the scoreboard.** Name resolution scans the
  live `bots` vector for the suit; once a bot is killed and pruned it's gone, so
  its stats row loses the `bot_<suit>` name. Fix: remember suit-per-id (or put
  bot names in the roster). Deferred.

## Sound (foundation in place)

- **Kill/death sounds** not wired yet — add from the sim event stream
  (`WorldStepEvents.deaths`, which has attribution) rather than world-diffing.
- Sounds are **synthesized tones**, not samples; swap for asset-based audio
  when sound design starts. No spatialization/volume-by-distance yet.
- **Look-ahead lead is authoritative-paths only** — the ~3-tick explosion
  sound lead (`lookAheadExplosions`) runs where `events()` exists (local,
  host); the predicted networked client keeps `play_at_ns = now` until the
  fire/impact event stream travels the wire
  ([PLAN-prediction-buffer.md](PLAN-prediction-buffer.md) Phase 3).

## Sequenced BEFORE PLAN-structures Phase 0 (user, 2026-07-18)

- **main.cpp cleanup.** `app/main.cpp` shall hold ONLY main-loop
  orchestration. Tuning constants (trail sizes, tracer/camera/crosshair
  knobs, …) move to dedicated tuning headers shared by the 2D and 3D render
  pipelines; the accumulated helpers (nameplates, tracers, view state
  machine, hit marker, …) move to focused app-layer modules.
- **Bazel target-cut review.** Aim: a clean dependency graph — standalone
  physics, input, render, net — so parts can be replaced without affecting
  the others; common constants separated; data separated from algorithm so
  multiple targets can share the same data leafs.
- **mp-units expansion estimate.** The user is considering moving further
  targets to strong-unit (mp-units) representation, casting down to raw
  floats/ints only at true boundaries (e.g. render-library calls) — estimate
  the overhead/gain before committing (analysis in progress).

## Backlog — user-requested, unscheduled (2026-07-17)

- **Weapon trajectory prediction overlay** (user 2026-07-18, not to start
  yet): holding a button (e.g. Shift) draws a translucent predicted flight
  path + landing point for the current weapon — a pure client-side visual
  forward simulation, nothing sent to the server. Implementation sketch:
  build the would-be projectile via the `spawnFiredProjectile` math (current
  aim + inherited ego velocity), forward-integrate with the pure
  `stepProjectile` against the map for N ticks, render the polyline like a
  trail. Helps players judge inherited velocity.
- **Chaingun tracer look** (low-low priority, user 2026-07-18): the 100 ms
  time-window tracer is workable but not good yet; revisit with the full
  trajectory-trace rework below.
- **Thruster plume v2 + smoke trail** (low priority, user 2026-07-19): replace
  the sphere-chain plume with a better approximation (real cone mesh, or a
  much denser sphere cloud), and add a "smoke trail" — glowing particles that
  hover in place where a jetting player passed, so far-off trajectories stay
  readable. (Particle lifetime/density as k_ tuning.)
- **Ski-state bowl indicator** (consider, user 2026-07-19): replace/augment
  the bottom-cap ski glow with a shallow bowl under the model — round for
  omnidirectional sliding, ellipsoid stretched along the steering axis for
  directional skiing — visual clarity of ski mode + direction for observer
  and self. Note: EntityRenderer is uniform-scale only (normals), so an
  ellipsoid needs a new mesh or shader path.
- **2D ego trail → thruster effect** (low priority, user 2026-07-18): the 3D
  path now shows a thrust-direction exhaust plume while jetting (no motion
  trail); the 2D path still draws the old motion-history trail — align it
  with the 3D thruster visualization.

- **Projectile/trail rendering rework (needs its own review/plan).** Trails
  today are fading per-snapshot dots; the goal is real traces that start at
  the firing position and track the actual trajectory (line/ribbon along the
  path). Natural fit with the prediction-buffer plan's Phase 2/3: fire events
  + re-simulated trajectories yield exact paths instead of sampled positions
  — plan the two together rather than polishing the dot renderer.
- **Map representation review — structures.** The heightmap can't express
  building-like structures, half-pipes, caves/indoors (multi-layer) or
  vertical surfaces (which must be skiable). `map_data.hpp` already models a
  *list* of layers but everything samples layer 0 only. Before adding
  geometry: clarify the representation (normals, collision sampling,
  multi-layer semantics, vertical faces). **Sequencing: after the
  first-person plan, the next plan adds a few very primitive structures to
  experience in 1st person**, driven by this review.

## 3D render path (deferred, non-blocking)

- **Runtime `2d ↔ 3d` backend switching** — committed (user 2026-07-18; the
  default-flip question is dropped in its favor): pressing the side-view
  toggle (X) again shall flip the side view between the 2D and 3D render
  backends, which needs SDL_Renderer ↔ SDL_GPU teardown/re-init on the live
  window. Scheduled next.
- **Chase camera can clip through terrain** — the side/chase camera doesn't
  collide with the heightfield, so a hill between camera and ego cuts the
  view. Deliberately deferred (user, 2026-07-17): the side view is a stepping
  stone to first/third-person, which will need proper camera-terrain handling
  anyway (spring arm / heightfield clamp).
- **Terrain LOD + chunk culling** (clipmaps/CDLOD) — needed when maps outgrow
  brute-force drawing: `TerrainRenderer::render()` currently draws every
  chunk unconditionally each frame. `TerrainChunk` already carries per-chunk
  horizontal bounds exactly for frustum/distance culling — wire that first;
  LOD when maps grow further.
- **Lighting beyond one directional light** (shadows, materials) — if it ever
  exceeds a couple weeks of work, evaluate swapping the backend for Filament
  behind the same render3d interface instead of hand-rolling.
- **Asset meshes / skeletal animation** — capsules suffice until then.

## Config / features not yet enforced

- **`max_players` is not enforced** — the host accepts a single joiner. Enforce
  when multi-joiner `GameHost` lands.
- **Session tuning constants** (`k_simulated_ping_ms`, `k_snapshot_hz`, interp
  delay, correction-smoother knobs) live at the top of `app/session.cpp`; fold
  into `GameConfig` as they become player-facing.
- **Dash double-tap window is hardcoded** (`k_dash_double_tap_window`,
  input/input_sampler.hpp) — should become a user-adjustable GameConfig
  setting like the bindings.

## Hygiene

- **`buildBillboardQuad` has no consumer**: implemented and tested
  (render3d/primitives) but nothing in the app calls it — wire it up for its
  intended camera-facing sprite use (particles/effects) or drop it.
- **Weapon tuning pass**: cooldown/launch-speed numbers beyond the CSV's
  qualitative rate-of-fire tags are invented placeholders (e.g. the Mortar
  cooldown) — schedule a balance pass when tuning starts in earnest.

- **Hermetic shader toolchain**: `glsl_shader` genrules invoke system `glslc`
  and `python3` from PATH (tools/shaders/shader.bzl); wire up a hermetic Bazel
  toolchain for shaderc/python so shader builds don't depend on host installs.
- **`replay_test` / `state_history_test`** still have local copies of the flat-
  map / agent fixtures; fold into `testing/net_test_util.hpp` when touched.
- **Loadouts / HUD tabs** in the browser panel are placeholders (documented in
  the page) awaiting the loadout data + HUD layout language.

## Playtest-confirm backlog

Changes that landed but the user may not have re-verified since:
- Per-player **effect color** (`effect_color`): skiing glows the capsule's
  bottom cap and tints the jet trail, in both render paths; roster-propagated,
  so a remote machine sees your chosen color. Confirm local + networked.
- Remote-entity interpolation + own-shot prediction feel.
- Correction smoothing feel on a jittery link.
- Two-machine LAN play generally (the transport only became LAN-capable after
  the INADDR_ANY fix; earlier "two-machine" tests were same-host).
