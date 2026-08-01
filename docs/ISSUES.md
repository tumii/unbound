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

## Physics / movement feel

- **Attach does not brake at all, and the fresh grab latches almost anything**
  (user 2026-07-31, high). Two halves of the same contact. **Constraint on the
  fix: it must come out of the existing physics** (and our consistent
  pseudo-physics), not a bolted-on special case. A dedicated "attach brake"
  term is a bandaid and an antipattern here — reach for one only if the model
  genuinely cannot be made to produce the feel. The carve rework (speed-
  dependent `skiSteerAccel` / `carveSpeedScale`) was aimed at this effect and
  did not deliver it; part (a) explains why it structurally could not.

  **(a) "Press attach, no direction" has no braking mechanism in the model.**
  This is not a weak brake, it is the absence of one. In that state the only
  along-face decelerations are omnidirectional ski friction
  (`skiFrictionCoeff` = **0.01 /s** — skis are near-frictionless *by design*,
  that is what skiing is) and air drag (`airDragCoeff` = 2e-6 /mm). On a plumb
  wall, against full gravity:

  | v (m/s) | ski friction | air drag | net accel along wall |
  |---------|--------------|----------|----------------------|
  | 3       | 0.03 m/s²    | 0.02 m/s²| **+9.76 m/s² (down)** |
  | 16      | 0.16 m/s²    | 0.51 m/s²| **+9.14 m/s² (down)** |

  You *accelerate* while attached; the terminal slide down a plumb wall is
  ~68 m/s. And the carve/edge machinery cannot help, because every piece of it
  (`wallRideLine`, `skiSteerAccel`, `filterOffLineAccel`, the energy-fed edge
  hold) is gated on a **movement key being held** — with no direction there is
  no ride line, so none of it engages. Making the carve more speed-dependent
  therefore cannot ever produce "grab and stop".

  **The in-model diagnosis:** a supported body has exactly one friction
  coefficient, the *ski* one, and it is being asked to describe two different
  physical acts — sliding on skis (deliberately frictionless) and **gripping**
  a surface. The model already distinguishes contact modes elsewhere (walk
  support vs ski support, `resolveWallImpact` vs `resolveImpactVelocity`, the
  energy-costed edge hold), so giving the *attachment* its own contact is a
  refinement in the model's own vocabulary, not a special case.

  **Proposed shape, in decreasing order of how naturally it falls out of what
  exists:**
  1. **Grip friction proportional to the attachment's own normal force.** The
     attachment already meters exactly that force — `requiredAttachPull` vs
     `k_attach_adhesion_max`. Ordinary Coulomb friction (`f = µN`) off that
     quantity makes a hard, fast, face-curving grab brake hard *because it
     presses hard*, and a gentle one barely brake — the speed dependence
     becomes **emergent rather than fitted**, and one new coefficient (the grip
     µ, distinct from the ski µ) carries it.
  2. **Cost it in energy**, like the edge hold already costs its exerted accel
     (`k_edge_hold_cost_factor`). Grip is then a resource, not a free brake:
     at zero energy the attachment slides. This is also the balance lever.
  3. Only if 1+2 cannot reach the feel: an explicit brake term. Bandaid — needs
     its own justification.

  **Sanity target for the retune, illustrative not pinned.** The user's
  rough feel is 3 m/s ⇒ ~0.3 m of settle, 16 m/s ⇒ ~1 m. Useful because those
  two points are **sub-linear in v** (d ∝ v^0.72): no constant-deceleration
  brake can produce them (`d = v²/2a` would need 15 m/s² then 128 m/s²), and
  neither can constant + linear damping (that family's d(16)/d(3) never drops
  below 5.33; the target is 3.33). A **constant + quadratic** brake does — and
  option 1 above is exactly that shape, since the pull the adhesion budget
  meters grows with v² on a curving face. As a reference curve,
  `a(v) = a_f + c·v²` with a_f ≈ 7.3 m/s², c ≈ 2.18 /m gives
  `d(v) = ln(1 + (c/a_f)v²)/2c`:

  | v (m/s) |  1   |  3   |  6   |  10  |  16  |  25  |  40  |
  |---------|------|------|------|------|------|------|------|
  | d (m)   | 0.06 | 0.30 | 0.57 | 0.79 | 1.00 | 1.20 | 1.42 |
  | t (s)   | 0.09 | 0.26 | 0.33 | 0.36 | 0.37 | 0.38 | 0.39 |

  Do not fit to these numbers — fit the *properties* they show, which are what
  make the feel arcade-correct: settle distance grows only logarithmically (a
  grab is always "about a metre", never a slide down the whole wall), and
  settle time saturates (here at π/(2√(a_f·c)) ≈ 0.39 s), so every grab
  stabilizes in well under half a second regardless of impact speed.

  **(b) The fresh grab latches almost anything, including around a corner.**
  There is deliberately no speed and no approach requirement — "only the impact
  itself may refuse the grab" (physics_world.cpp `resolve_against_face`) — and
  that refusal is dead code at the current constant: it triggers when
  `dot(v_after, n) * tick > k_attach_stick_rebound_mm`, and with
  `k_impact_bounce_fraction = 0.05`, a 10 ms tick and
  `k_attach_stick_rebound_mm = 150`, refusal needs an incoming normal speed of
  **300 m/s** — unreachable, so every non-overhanging face grabs at any speed
  and any angle. Proposal, in order of confidence:
  1. Re-derive the constant from a real cap on head-on grab speed: refusing
     above v_n ≈ 12 m/s means `k_attach_stick_rebound_mm ≈ 6` (0.05·12 m/s·
     10 ms), i.e. **single-digit mm, not 150**. Pick v_n by playtest; the point
     is that the knob should be expressed as the speed it encodes.
  2. Reinstate a mild **approach requirement** for a *fresh* grab (the
     already-attached ride keeps none): the pre-impact velocity must actually
     head into the face rather than merely brush it. A corner-clip currently
     latches on a single tick where the capsule is within
     `k_support_attach_mm` (100 mm) of a face it is travelling *past*.
  Both are contact-site changes in the same lambda; (b) is what makes the
  around-the-corner grab read as forgiving, (a) is what makes the grab that
  *does* land feel weightless. Retune them together and playtest as one change.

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

- **Attach hum still does not sound continuous, and its pitch input is a
  heuristic** (user 2026-07-31, high). Two coupled defects:
  (a) the loop audibly breaks up instead of holding a steady low hum for as
  long as the ride lasts — the replace-set/`LoopVoice` attack-release path
  (`audio/sound.cpp`, `sound_player.cpp`) still lets a ride drop out, so the
  `structure_supported` latch flickering or a frame-rate hiccup is audible;
  (b) the hum's pitch input, `LoopSource::carve_work`, is **derived app-side
  from consecutive velocities** (`app/session.cpp` `carveWork` — speed
  dissipation + turn rate over a reference constant). That is a guess at what
  the sim already knows, and it is computed from *interpolated* remote state,
  so the same ride sounds different on every machine.
  Fix: have the physics publish the real metric — **energy dissipation rate at
  the attachment** (friction/edge-hold/impact work per tick, in the sim's own
  units) — as a `PlayerState` field, so every client derives the identical hum
  for every agent from authoritative state, and delete `carveWork`. Note it is
  a *rate*, so it belongs on the state the snapshot carries (like `jetting` /
  `structure_supported`), not in the event stream.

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
- **`respawn_delay_s` is in the wrong domain** — it sits in `player`, but the
  respawn countdown is a rule of the match, not a per-client preference: every
  client setting its own would let one player respawn faster than another. It
  belongs in `server`, announced to joiners like `server_clamp` so the whole
  session shares one value. Moving it means the domain change, dropping the
  client-side read at `app/main.cpp`'s respawn scheduling in favour of the
  announced value, and folding it into `SessionInfo`. Deferred — no refactor
  yet.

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

- **Spawn sphere must ENCLOSE the capsule, not sit next to it** (user
  2026-07-31, high). The spawning-in ghost sphere (`k_spawn_ghost_sphere_*`,
  app/view_tuning.hpp; drawn in render3d/renderer3d_impl.cpp) is a fixed 2 m
  ball 1 m above the spawn point — read as a marble at the spot rather than a
  materialization bubble. Wanted:
  - Sized from the **suit's own capsule** (`heightMm`/`radiusMm`, one source of
    truth — not a hardcoded radius) so it covers the whole body with margin,
    and drawn *around* it: the capsule stays clearly visible **inside** the
    translucent shell for the whole countdown. Implies rendering a preview
    capsule during the countdown, when the agent has no body in the world yet.
  - From the **ego's own view the camera is inside that shell, so it must fill
    the entire screen.** It cannot today: `EntityRenderer`'s pipeline is
    `SDL_GPU_CULLMODE_BACK` (entity_renderer.cpp), so a sphere containing the
    eye renders nothing. Needs an inside-facing draw (cull front / cull none
    for this shell) or a dedicated full-screen spawn-veil pass.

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

- **Map representation review — structures: DONE, superseded by
  PLAN-structures.md.** (The original ask — clarify normals/collision
  sampling/multi-layer semantics/vertical faces before adding geometry — was
  answered by that plan; all four phases landed, see STATUS.md "Structure
  primitives".) The *layer* half of that review (a heightmap can't express
  caves/indoors — `map_data.hpp` models a *list* of layers but the runtime
  samples layer 0 only) is now its own active plan,
  [PLAN-multilayer-sim.md](PLAN-multilayer-sim.md), with the site-by-site
  disposition in [ANALYSIS-layer0-assumptions.md](ANALYSIS-layer0-assumptions.md).
  The genuinely deferred (non-blocking) call sites from that survey are
  tracked below ("Layer-0-only helpers...").
- **Layer-0-only helpers (multi-layer maps) — deferred, documented, not
  currently blocking.** Per PLAN-multilayer-sim.md's item 4 ("extend the
  terrain-only helpers as they bite"): the core movement/projectile ground
  contact (`physics_world.cpp` `step()`'s `ground0`/`ground1`,
  `projectile.cpp`'s ground block) is required and tracked as that plan's
  Phase 1-3, not here. The rest are cosmetic/tooling gaps, same disposition
  PLAN-structures already gave the identical functions for structure
  primitives (terrain-only, honest, extend later):
  - **Aim/spawn raycast** (`render3d/heightfield_pick.cpp`
    `intersectRayWithHeightfield`) raymarches layer 0 only (its own header
    says so) — a crosshair or map-select ray passes through a cave ceiling
    and lands on the floor below. Extend once upper layers are reachable
    (Phase 1-3 above); invisible gap until then.
  - **Spawn height** (`world/map_data.cpp` `spawnSurfaceHeight`, sole caller
    `app/session.cpp` `makeSpawnState`) takes the max of layer-0 terrain and
    structure tops, never a higher `MapLayer` — a spawn/map-select pick can
    never land on a ceiling ledge or a mountain top, only ever the floor.
    Not blocking: upper layers stay reachable on foot after spawn.
  - **2D slice + birds-eye views** (`render/renderer.cpp` `drawGround`,
    `drawBirdsEyeView`) shade/contour layer 0 only — a cave's ceiling/shafts/
    upper floor are invisible in both, same honest-about-the-rest disposition
    as the existing structures cross-section handling.
  - **`map_compile_lib.cpp`'s `ground_relative` structure placement**
    resolves z against layer 0 only (`placeStructures`); latent, not yet
    exercised (no checked-in map combines multi-layer + structures) —
    compiler-side, watch for it if one ever does.
  - Rendering layers > 0 in the 3D path (`terrain_mesh`/`terrain_renderer`/
    `structure_renderer`) is explicitly out of scope until the sim consumes
    them (PLAN-multilayer-sim.md "Not the sim's job") — not a gap to track
    here.
- **Near-coplanar fringe at a layer meeting line.** Coincidence culling drops a
  quad whose four corners all match the layer below, but **364 drawn quads (4.1%
  of layer 1 on `cave.fpsmap`)** have only 1–3 coincident corners — genuinely
  different geometry that rises off the floor, so it cannot be culled, yet near
  enough to shimmer along the meeting line. Wants a small depth bias on layers
  above 0 in the terrain renderer, not a mesher change. Deliberately untouched
  while the renderer refactor is live in the tree.
- **The closure block samples only the two ends of the tick.** A path that dives
  through a more-closed column and back out within one tick is missed — the same
  one-tick approximation the structure sweep makes. Only reachable at extreme
  speed across a narrow neck.
- **`resolveWallImpact` barely bites where a ceiling has flattened onto the
  floor** (`|n_h| = 0.0455` at `cave.fpsmap`'s closure). Position blocking is
  exact regardless, but a body leaning on the closure keeps a velocity it cannot
  spend. Worth a look if stepping away from a closed rim feels odd.
- **A body already inside solid geometry cannot be classified out of it.** Above
  a coincident pair the sim now pulls it back down to the floor, but a body deep
  inside a *thick* slab still reads that slab's own faces. The contract is a face,
  not a volume; a spawn-safety / telefrag check belongs at the spawn site, not in
  the contact query.
- **Culled quads leave their vertices in the buffer** (~3200 on `cave.fpsmap`,
  ~77 KB). Compacting needs a second pass; measure before bothering.
- **Retire the pixel-0 NO-SURFACE height sentinel; the kind mask already carries
  holes** (user 2026-07-31). `map_compile_lib.cpp` currently accepts a hole from
  *either* source — `kinds[li][i] = (m == 1 || px_hole)` — and `quantizeLayer`
  burns a quantization step reserving the sentinel. With `kind_mask` an
  established per-layer compiler input (`cave.json` already uses it for layers 1
  and 2), the sentinel is pure redundancy that costs real behavior: a layer
  authored down to height 0 silently becomes a hole and fails as a misleading
  *"hole mask mismatch between layers N and N+1"*. Dropping it makes holes and
  walls both come from the mask alone, frees height 0 as a legitimate value, and
  recovers the reserved step. The export path (`"Holes need no mask -- the height
  sentinel carries them"`) must change with it.
- **Proper curved walls — the prerequisite for closing any gaps** (user
  2026-07-31, high). Ground heights and normals blend bilinearly, but a wall is
  per-cell *constant* — one flat quad per rim cell — so a shaft lining is a
  polygon of straight panels rather than a curve. A wall is essentially **always**
  on a curve in practice, and the artifacts show up in **z as well as x/y**: the
  panel's top and bottom edges are straight chords, so they do not meet the
  curved slab surfaces they should join.
  The ask is a wall that curves like the ground and **connects correctly to the
  adjoining surfaces in x, y and z** — interpolated along the hole-boundary
  polyline, with the sim's contact planes following the same curve so render and
  collision keep agreeing.
  **Sequencing (user):** the visible gaps between walls and floors cannot
  meaningfully be closed before this lands — patching seams between straight
  panels is chasing a symptom. Treat the seam entry below as subsumed by this,
  not as separate work.
- **Consider making wall faces two-sided** (user 2026-07-31). Today a wall plane
  is deliberately one-sided (the normal is baked pointing into the opening, and a
  body already behind it is left alone), which forces the compiler to reason
  about which side is "inside". Two-sided blocking would remove that reasoning
  entirely and match how layer parity already settles it for horizontal faces
  (layer 0 is ground, 1 is ceiling, 2 is ground, ...). It is also more truthful,
  since a wall cell *is* solid rock.
  **Prerequisite:** wall planes are currently laterally unbounded (see the entry
  below), so making them two-sided first would have bodies blocked by invisible
  plane extensions out in open space. Bound the faces to their cells before
  flipping this on.
- **Shaft lining seams between rim cells with differing normals.** Each rim cell
  presents its own plane (`offset = dot(column, n) + half_cell * (|n.x|+|n.y|)`),
  used by both the mesh and the sim. Around a *curved* shaft, consecutive rim
  cells carry different normals, so their wall panels are not coplanar and the
  slab's boundary polyline (straight segments between displaced rim vertices)
  lies on neither panel — wedge-shaped seams remain, as on the cave's circular
  shafts. Per-cell watertightness is pinned by test; a seam-free lining needs
  extruding the actual hole-boundary polyline, which would also have to replace
  the sim's per-cell planes to keep render and collision in agreement. Separate
  phase, and the likely remainder of the user's "gaps between walls and floors".
- **Faceting on layers > 0 near holes and walls.** `sampleLayerFace` bilinearly
  blends a quad only when all four cells are `k_surface`, falling back to the
  nearest cell otherwise (a hole has no height and a wall's normal is horizontal
  — neither blends meaningfully). So within half a cell of any rim, slab tops and
  ceilings step at cell resolution. Deliberate: the alternative, renormalizing
  over the valid neighbours, manufactures a ghost surface over the hole. Layer 0
  is all-surface and keeps the exact bilinear path. Revisit only if slab tops
  become a primary walking surface.
- **Ground/ceiling sampling is radius-blind — needs a user decision.**
  `classifyLayerContact` reads the faces of the body's own column only, so
  support flips at the **column boundary rather than at the capsule's edge**:
  there is no capsule overhang past a lip, and stepping off a shaft edge is a
  crisp cliff with no partial contact. (This no longer causes *falling through
  solid ground* near a shaft — the walls-as-records change fixed that; the rim
  ring is now supporting.) The shape of a fix exists — `sampleFootprintWalls`
  already establishes the footprint→columns pattern to mirror for horizontal
  faces — but taking the highest face under the capsule is **not** the bilinear
  centre sample on a single-layer map, so it breaks the terrain byte-identity
  pins and changes walking feel map-wide, not just near shafts. That is a
  gameplay call, not a refactor.
- **Wall faces are laterally unbounded planes.** A wall face is bounded in z by
  its cell span but laterally only by which columns the footprint probe visits,
  so at the END of a rim run a body within one capsule radius past the last wall
  cell still resolves against the plane. Reads as a rounded corner today; a
  per-cell rectangle clamp is the upgrade if it ever feels wrong. Related: a
  diagonal corner rim cell yields a 45° chamfer plane through the corner vertex —
  inert in theory (the two edge planes bind first), worth one look entering a
  shaft corner at speed.
- **No grab refusal for shaft walls.** A structure can refuse a grab whose
  rebound is too hard (`k_attach_stick_rebound_mm`, `attach_refused`); a wall's
  rebound is horizontal-only and small, so a high-speed slam into a rim always
  latches. If it reads sticky in playtest, that is the missing knob. (See also
  the attach-braking retune entry under Physics / movement feel — same family.)
- **Structure queries have no broad phase — interiors would make counts
  non-tiny.** `queryStructureContacts`, `classifyStructureSupport` and
  `nearestStructureSurface` each loop over **every** structure with a
  per-structure bounding-sphere reject and no spatial index ("structure counts
  are tiny, so nothing fancier"). That is O(bodies x structures) per tick, where
  heightfield/layer geometry is O(1) per body because the grid is spatially
  indexed by construction. A room (~6 boxes) or a building (dozens) is nothing; an
  interior *complex* of hundreds of primitives makes the loop the dominant
  per-tick cost. The fix is cheap and self-contained when it bites: structures are
  **static map data** (loaded once, never mutated by the sim), so a uniform grid
  or AABB tree is built once at load and never invalidated — and sweep-and-prune
  already exists for ball-vs-ball. **Measure before building it.** Relevant
  because using structure primitives for built interiors is the accepted plan.
- **Multi-layer probe cost is unmeasured.** On a map with layers, every agent
  pays three `sampleFootprintWalls` probes per tick (two support classifications
  + one sweep) and every projectile one, each allocating. Never profiled; measure
  before optimising — structure counts and layer counts are both tiny today.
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

