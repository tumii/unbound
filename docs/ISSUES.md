# Known issues & smaller TODOs

Open, self-contained items — safe to hand to a cheap agent or pick off between
larger work. Closed items are not kept here (see git history). "Next big thing"
lives in [TARGET.md](TARGET.md)'s feature horizon, not here.

Organized by theme and, within each theme, by priority (real defects first,
nice-to-haves and backlog last) — not by the date an item was added.

## Correctness / robustness

- **Forged-Hello session hijack.** `UdpChannel` only lets a `Hello`-typed
  datagram (re)latch the served peer, but a *forged* Hello from a third party
  can still displace it. Full fix: a per-session token carried in every
  datagram, checked server-side.
- **WebSocket peer-slot parking.** A stalled, never-handshaking TCP
  connection can park `WebSocketChannel`'s single peer slot indefinitely:
  accept only happens while peerless and nothing times out a pending
  handshake. Fix: a handshake deadline that drops the pending fd. Same class
  as the forged-Hello token gap.
- **Zero-armor invincibility.** Exactly 0 armor reads as alive-but-unkillable (a
  `<= 0` vs `< 0` threshold error). Deferred until after the mp-units Vec3
  migration to avoid churn; low player impact.
- **Hit-confirm delivery is loss-tolerant one-shot** (`k_hit_confirm`, host →
  joiner): a dropped datagram silently loses that marker (cosmetic, accepted).
  The Phase 3 event stream can subsume it later.
- **Remote-shooter round density (display only).** A *remote* projectile whose
  whole life fits between two 20 Hz snapshots never appears on screen. Server
  physics/damage are complete; this is a sampling artifact. Fix later via a
  higher snapshot rate or a fire-event stream (the same stream stats/sounds
  want).

## Netcode polish (deferred, non-blocking)

- **UDP snapshot fragmentation/chunking.** `UdpChannel` assumes one message
  fits one datagram (≤64 KiB, realistically path MTU). A serialized snapshot
  that outgrows this is silently undeliverable — add chunking/fragmentation
  (or bound snapshot size) when worlds grow.
- **Sub-tick fire offsets** for hit-registration: carry a sub-tick time offset
  inside the fire input. Needs a wire-layout change; do when hit-reg matters
  competitively. (Also closes the residue where several click cycles inside one
  tick collapse to one.)
- **Steer the client lead by the server's late-input counter** in addition to
  measured RTT.
- **`GameServer` retains an unread `StateHistory`** (`history()`): recorded
  every tick, never consumed — no lag-compensated hit-rewind exists yet.
  Build that consumer or stop retaining the history.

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

## Sound (spatial + per-source + loops in place)

- **Occlusion / reflections deferred** — spatialization today is distance +
  pan only (`spatialize`). One listener→source ray muffle (gain cut + one-pole
  low-pass) against structures/terrain, then optional reflections, is the next
  step; not started (cost-gated, stop-if-hard).
- **Kill/death sounds** not wired yet — add from the sim event stream
  (`WorldStepEvents.deaths`, which has attribution) rather than world-diffing.
- **Look-ahead lead is authoritative-paths only** — the ~3-tick explosion
  sound lead (`lookAheadExplosions`) runs where `events()` exists (local,
  host); the predicted networked client keeps `play_at_ns = now` until the
  fire/impact event stream travels the wire
  ([PLAN-prediction-buffer.md](PLAN-prediction-buffer.md) Phase 3).
- Sounds are **synthesized tones**, not samples; swap for asset-based audio
  when sound design starts.

## Config & front end

The config overhaul is **complete** — single source of truth (schema descriptor
+ generated `/schema`), schema-driven browser panel, per-domain named configs,
and the schema-driven in-game ImGui menu all landed (see STATUS.md "Config as
data" / "Per-domain named configs" / "In-game config menu"). Only the smaller
follow-ups below remain.

**Config fields not yet enforced / to fold in.**

- **`max_players` is not enforced** — the host accepts a single joiner. Enforce
  when multi-joiner `GameHost` lands. (Carried in server info from day one so
  browsers can display it.)
- **Session tuning constants** (`k_simulated_ping_ms`, `k_snapshot_hz`, interp
  delay, correction-smoother knobs) live at the top of `app/session.cpp`; fold
  into `GameConfig` as they become player-facing.
- **Dash double-tap window is hardcoded** (`k_dash_double_tap_window`,
  input/input_sampler.hpp) — should become a user-adjustable GameConfig
  setting like the bindings.

**Front-end placeholders.**

- **Loadouts / HUD tabs** in the browser panel are placeholders (documented in
  the page) awaiting the loadout data + HUD layout language.

## Refactor / architecture

- **Tuning-constant rebuild fanout — FIXED at the header level.** The feel knobs
  in `physics/constants.hpp` were pulled by `state.hpp` (the most-included
  header), so retuning rebuilt nearly the whole tree. Split: the fundamental,
  interface-facing quantities (tick, gravity, shield pool) now live in
  `physics/sim_constants.hpp`, which the DATA/interface headers (`state.hpp`,
  render/net/sync/app) include; `constants.hpp` re-exports it and holds only the
  tuning knobs, included from `.cpp` (and `physics_world.hpp`'s two
  `resolveImpact*` default args) alone. Measured: a `constants.hpp` edit rebuilds
  ~16 actions vs ~46 for a `sim_constants.hpp` edit. GUI affordance thresholds
  are no longer read as raw constants either — `isWalkableFace` /
  `isFreshGrabbableFace` (`surface_contact.hpp`) are the public API the HUD calls.
- **Bazel target-cut review — still pending (separate from the header fix
  above).** `docs/ANALYSIS-bazel-targets.md` — `physics` still bundles data
  headers with algorithm `.cpp`s in one cc_library, so a data-only consumer
  still *links* the whole sim kernel (the header split fixed compile fanout, not
  link granularity). Extract a `physics:data` leaf target, then repoint the
  data-only consumers at it. Awaits a greenlight to execute.
- **`physics_world.hpp` still includes `constants.hpp`** for the
  `k_impact_bounce_fraction` default args on `resolveImpactVelocity`/
  `resolveWallImpact`, so the sim-driver TUs (session/server/client/world_step)
  still recompile on a tuning edit. Dropping it needs those to become overloads
  (2-arg + 3-arg) with the default sourced in the `.cpp`. Small, deferred — the
  dominant `state.hpp` fanout is already gone.

## 3D render path (deferred, non-blocking)

- **Runtime `2d ↔ 3d` backend switching — implemented, then PARKED with a
  narrowed design** (user 2026-07-19): the swap works (X cycles side-3D ↔
  side-2D; hosts re-clamp their session on X), but the intended availability
  is narrower — only in SOLO play, or when the SERVER was started in 2D/
  clamped mode (forcing every client onto that slice; clients may still
  *render* 3D there). Do not invest further until picked back up; when
  resumed, add that gating (the current host-side X-re-clamps-the-session
  behavior is superseded by it).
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

## Rendering & visual effects (backlog, user-requested)

- **Projectile/trail rendering rework (needs its own review/plan).** Trails
  today are fading per-snapshot dots; the goal is real traces that start at
  the firing position and track the actual trajectory (line/ribbon along the
  path). Natural fit with the prediction-buffer plan's Phase 2/3: fire events
  + re-simulated trajectories yield exact paths instead of sampled positions
  — plan the two together rather than polishing the dot renderer.
- **Weapon trajectory prediction overlay** (user 2026-07-18, not to start
  yet): holding a button (e.g. Shift) draws a translucent predicted flight
  path + landing point for the current weapon — a pure client-side visual
  forward simulation, nothing sent to the server. Implementation sketch:
  build the would-be projectile via the `spawnFiredProjectile` math (current
  aim + inherited ego velocity), forward-integrate with the pure
  `stepProjectile` against the map for N ticks, render the polyline like a
  trail. Helps players judge inherited velocity.
- **2D ego trail → thruster effect** (low priority, user 2026-07-18): the 3D
  path now shows a thrust-direction exhaust plume while jetting (no motion
  trail); the 2D path still draws the old motion-history trail — align it
  with the 3D thruster visualization.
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
- **Attached-capsule visual tilt** (user 2026-07-20): when a player is
  attached to a structure surface (wall/pipe wall-ride), tilt the rendered
  capsule to HALF the attachment angle from vertical (e.g. 45° model tilt on
  a 90° wall) — visual clarity for observer and self, mirroring the ski-bowl
  indicator idea. Purely presentational (both render paths); do not touch
  the sim's actual capsule collision volume.
- **Chaingun tracer look** (low-low priority, user 2026-07-18): the 100 ms
  time-window tracer is workable but not good yet; revisit with the full
  trajectory-trace rework above.

## Map & world / structures

Queued behind the current plans (user 2026-07-19); drafts-as-basis only —
detailed plans come after PLAN-structures. Interdependencies noted.

- **`map_export` drops vertical walls.** Exporting a `.fpsmap` with wall cells
  (`CellKind::k_wall_*`) back to source loses them: `exportMap` writes holes
  (height pixel 0) but not a kind mask. Add kind-mask export when round-tripping
  walled maps is needed — authored multi-layer maps (e.g. the cave) use
  `gen_cave.py`, not `map_export`, so this is not yet blocking.
- **Map representation review — structures.** The heightmap can't express
  building-like structures, half-pipes, caves/indoors (multi-layer) or
  vertical surfaces (which must be skiable). `map_data.hpp` already models a
  *list* of layers but everything samples layer 0 only. Before adding
  geometry: clarify the representation (normals, collision sampling,
  multi-layer semantics, vertical faces). **Sequencing: after the
  first-person plan, the next plan adds a few very primitive structures to
  experience in 1st person**, driven by this review.
- **Map overview functionality** (prerequisite for spawn flow below): from
  the game state, generate a simple 2D overview — map with symbols for
  agents, simplified projectiles — used as (a) a minimap, (b) a full map
  overlay for tactical reading and respawn-location setting, (c) a
  low-fidelity live "watch" view on the web interface.
- **Spawn flow rework** (depends on map overview): spawn position+direction
  is REMEMBERED and settable any time from the map screen (M overlays the
  map in-game); dying (or pressing K) shows the map with a 3 s respawn
  countdown — keeping the old position spawns after 3 s, picking a new one
  resets the countdown.
  **Done (2026-07-27):** spawn position+direction is remembered app-side
  across the whole session (main.cpp's `remembered_spawn`). Three ways to
  reuse it with no new click: Enter, the rebindable `bind_respawn` key
  (default K — pressing it once opens the map, again with a remembered spawn
  set confirms it, so "K, K" quick-respawns), or the mouse-only "Spawn Here"
  ImGui button (bottom-center of the map screen; also confirms a freshly
  two-click-picked point when one is mid-pick). A click still starts a fresh
  pick. The map-select camera is a true top-down orthographic projection
  (camera3d.hpp `Camera3D::orthographic` + a matching parallel-ray
  `screenRay`/`worldToScreen` path). The suit/loadout picker has clickable,
  vertically-stacked ImGui buttons (top-right) alongside the 1/2/3 keys.
  **Done (2026-07-28):** the marker is now a screen-space overlay with a
  minimum pixel ring width so it never thins out when zoomed/distant
  (app/spawn_marker.hpp `spawnMarkerRing`, drawn by hud_overlays.cpp
  `drawSpawnMarker3d` / `drawSpawnMarkerScreen`) in BOTH the 3D map view and
  the 2D birds-eye view: PRIMARY-color (`player_color`) fill, SECONDARY-color
  (`effect_color`) ring, player name over it. Superseded the old cyan marker.
  A respawn countdown was added (`respawn_delay_s`, default 1 s): confirming
  starts an on-screen "Spawning in N.N s" countdown and the RespawnRequest
  fires at that previewed instant (the client/server resync point);
  `respawn_delay_s = 0` restores instant respawn. Spawn locations are now
  server-synced: a client announces its chosen spawn (`k_spawn_marker`), the
  host persists it per-agent and rebroadcasts the set (`k_spawn_markers`) on
  the roster cadence — join-metadata, never in snapshots — so every client
  draws every OTHER player's spawn marker (name + their primary/secondary
  colors from the roster). All-visible for now.
  **Done (2026-07-28, part 2):** picked spawn positions are clamped to the
  map's half-extents at the source (main.cpp `pick_world` wraps both the 3D
  map-camera and 2D birds-eye picks) — an off-map click clamps to the nearest
  edge instead of being silently remapped or rejected, so the marker shows
  exactly where you spawn. The respawn countdown now runs in the 3D view: on
  confirm the camera anchors at the chosen spawn looking along the pick
  (`spawn_preview_camera`) and a secondary-colored translucent sphere marks
  the spot (`k_spawn_ghost_sphere_*`), cleared when the spawn commits; the
  `spawning_now` flag on the spawn-marker broadcast makes OTHER clients render
  the same ghost sphere at a player's spawn during their countdown (2D backend
  keeps the map-view countdown as a fallback). New `bind_map` (default M)
  opens the SAME map-select screen WHILE ALIVE to change the NEXT spawn/
  loadout without killing the ego: `map_edit_mode` gates confirm to be
  non-destructive (updates `remembered_spawn`/`pending_suit_type`, re-broadcasts
  the marker, returns to play — no RespawnRequest, no countdown).
  **Remaining:** map overview/minimap/web view (still blocked on "Map overview
  functionality" above); picking a NEW spot during an active countdown is not
  treated as a re-pick/reset (the countdown is short — the confirm is
  committed, further confirms ignored).
  **Team-only spawn-marker visibility is deferred** (future, on the
  minimap): today every player's marker is visible to everyone; filtering to
  teammates belongs with the minimap work above, not the current all-visible
  overlay.

## Hygiene

- **Wall-ride steering — deferred edges.** The surface-relative attach ride
  (physics_world.cpp `step()`, gated on an attached steep structure face,
  unclamped only) is horizontal/vertical-face tuned. Open follow-ups: (a)
  `move_forward`/`move_back` now engage the ride line exactly like left/right
  do (any of W/A/S/D commits to `wall_line` and turns on the edge filter +
  carve; W/S alone sit at the unrotated roll-corrected baseline, A/D rotate
  ±45° from it) — but W/S still never *drive or climb* the body the way
  left/right's ±45° rotation does; only a genuine "reverse" affordance (if one
  is ever wanted) remains unimplemented, not the line-engage itself; (b) the
  45° line rotation (`k_wall_steer_cos`/`k_wall_steer_sin`) is a loose seed
  pending playtest.
- **Directional ski filter differs between terrain and an attached ride
  (deliberate).** Terrain skiing (`skiDirectionalAccel`, movement.cpp) filters
  only ski friction onto the held axis; an attached wall/pipe ride's edge
  (`filterOffLineAccel`, physics_world.cpp, Phase 3 of the former omni-ski
  plan) filters the *whole* tangential acceleration, gravity included. Decided
  rather than unified: applying the wider filter to terrain would change
  long-proven feel, a separate call from the attached-ride rework. Revisit at
  playtest if the inconsistency itself reads as a problem.
- **Adhesion budget is a one-tick measurement.** `requiredAttachPull`
  (physics_world.cpp) reads the face rotation between the tick's start and end
  normals, so a curve tight enough to turn substantially *within* one 10 ms tick
  is under-measured — the sweep's substep count, not one end-of-tick delta,
  would be the honest sampling. Only matters at very high speed on very tight
  geometry; revisit if a real map hits it. Related: a body the budget drops
  while still inside the fresh-attach band can re-grab and be dropped again for
  a few ticks while it separates (harmless flicker of `structure_supported`, no
  position effect) — give it a one-shot suppression if it ever shows.
- **Surface-following redundancy.** The attached ride has three things keeping a
  body on a face: the push-out (hard constraint), the gap-tracking spring
  (`k_attach_track_spring`), and the per-tick speed-preserving rotation
  (`rotateVelocityOntoFace`). On a face curving *into* the body the push-out
  fires every tick and does most of the work, so the rotation only really earns
  its keep on faces curving away. Measured: with the rotation the ride velocity
  stays within ~1% of the tangent plane, without it ~4%, with neither it ~23%.
  If the push-out's `resolveImpactVelocity` per-tick tax ever shows in playtest,
  the fix is to let a continuing ride skip the contact's *velocity* resolution
  (position push-out only) — tried and reverted here, it moved the measured
  energy audit by ~0.1% and was not worth the risk.
- **`buildBillboardQuad` has no consumer**: implemented and tested
  (render3d/primitives) but nothing in the app calls it — wire it up for its
  intended camera-facing sprite use (particles/effects) or drop it.
- **Weapon tuning pass**: cooldown/launch-speed numbers beyond the CSV's
  qualitative rate-of-fire tags are invented placeholders (e.g. the Mortar
  cooldown) — schedule a balance pass when tuning starts in earnest.
- **Hermetic shader toolchain**: `glsl_shader` genrules invoke system `glslc`
  and `python3` from PATH (tools/shaders/shader.bzl); wire up a hermetic Bazel
  toolchain for shaderc/python so shader builds don't depend on host installs.
- **`layering_check` blocked on `fmt`'s own module layering.** Every `cc_test`
  now declares `@googletest//:gtest` directly (done), but
  `--features=layering_check //...` still fails immediately — even
  `//src/fpsz/physics:types` alone — because `fmt` (pulled in via mp-units)
  doesn't declare its transitive STL includes (`<string>`, `<new>`, ...) as
  module deps of its own target. Needs a patched/hermetic `fmt` build (Phase 0
  territory); `.bazelrc` left without the feature until that lands.
- **`replay_test` / `state_history_test`** still have local copies of the flat-
  map / agent fixtures; fold into `testing/net_test_util.hpp` when touched.

## Playtest-confirm backlog

Changes that landed but the user may not have re-verified since:
- Remote-entity interpolation + own-shot prediction feel.
- Correction smoothing feel on a jittery link.
- Two-machine LAN play generally (the transport only became LAN-capable after
  the INADDR_ANY fix; earlier "two-machine" tests were same-host).

