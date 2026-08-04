# Known issues & smaller TODOs

Open, self-contained items — safe to hand to a cheap agent or pick off between
larger work. Closed items are not kept here (see git history). "Next big thing"
lives in [TARGET.md](TARGET.md)'s feature horizon, not here.

Organized by theme and, within each theme, by priority (real defects first,
nice-to-haves and backlog last) — not by the date an item was added.

## Correctness / robustness

- **Forged-Hello session hijack.** `UdpChannel` only lets a `Hello`-typed
  datagram open a peer slot, but a *forged* Hello from a third party still
  opens one. With the multi-peer table it can no longer displace a served
  client (each sender is its own peer), so the shape has shifted from hijack to
  **slot exhaustion**: forged Hellos can fill the session up to
  `UdpChannel::k_max_peers` / `max_players` and refuse real players. Full fix
  unchanged: a per-session token carried in every datagram, checked
  server-side.
- **WebSocket handshake deadline.** A stalled, never-handshaking TCP
  connection holds one of `WebSocketChannel::k_max_peers` accepted slots
  indefinitely — nothing times out a pending handshake. (It no longer blocks
  the whole server, which used to accept only while peerless, but it is still
  free slot consumption.) Fix: a handshake deadline that drops the pending fd.
  Same class as the forged-Hello token gap.
- **Simulated-ping local mode lacks the reliable event channel.**
  `runPhysicsThread` with `k_simulated_ping_ms > 0` doesn't carry `k_events`
  (`LoopbackLink` needs a `ReliableEventSender` on the in-process host side),
  so remote-projectile reconstruction + event-derived sounds are real-play
  only; that mode still samples remote projectiles from snapshots (the old
  round-density display artifact persists there, and only there).

## Physics / movement feel

- **Attach does not brake, and the fresh grab latches almost anything** (user
  2026-07-31, high). The full analysis + fix design (grip friction off the
  attachment's own normal force, energy cost, re-derived
  `k_attach_stick_rebound_mm`, mild fresh-grab approach requirement) is
  [PLAN-attach-contact.md](PLAN-attach-contact.md) — both halves retuned
  together, one playtest.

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

- **A join refusal is console-only.** `k_join_refused` (server full) is printed
  by the client's net thread and ends the connect attempt; no UI surface tells
  the player, and the server browser cannot grey out a full server from it.
  Fold into the Play tab / a connect-failure screen when that UI is touched.
- **Per-client snapshot baselines are cached per joiner** (64 full snapshots
  each). Fine at prototype player counts; if a server ever holds
  `k_max_peers` clients, the cache is the first thing to bound or share.

- **`reliable_events` reset is asymmetric across a respawn Welcome.**
  `app/session.cpp` resets its `event_receiver` on **every** Welcome, while the
  host resets its `ReliableEventSender` only on Hello — so a respawn Welcome
  rewinds the client's delivered-seq while the server's ring keeps counting,
  stranding the receiver. Not reachable through `net/reliable_stream` (its
  reset points are paired: Hello host-side, post-outage Welcome client-side);
  this is the older typed event channel only. Fix when the two reliable
  mechanisms are folded together — their seq/ack/dedup semantics already match,
  so it is a mechanical merge plus a batching mode on `ReliableStream`.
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
- **Spectator camera is 3D-backend only.** Follow-cam + free-fly are landed
  (STATUS.md "Teams in the sim"), but on the **2D backend** there is neither a
  fly nor a follow camera, so a spectator there gets the side camera parked at
  the last live ego position — pick a team to play, or run the 3D backend to
  spectate. The duel spectator strip (queue place + who is up next) is landed;
  the spectating CSV's "hotkeys for players/places/flags + mini stats" tool bar
  is still unbuilt.
- **"No projectiles visible while spectating" (playtest report, 2026-08-03) —
  root-caused, not a render bug.** Audited both render paths and the scene
  fill: `FrameScene::projectiles`/`explosions` are populated unconditionally
  every frame and both backends draw them whenever `sceneShowsWorldState`
  (`app_mode == k_playing`) is true — never gated on `ego_has_body` (see
  STATUS.md "Spectator camera"; pinned by `render_api:renderer_test`). The
  actual explanation in local play: bots are still uncontrolled (no AI, no
  fire input — `world_step.cpp`'s "missing input => default/no-keys, the
  uncontrolled bots"), so the ONLY source of projectiles is the human ego's
  own fire input; the moment that ego becomes a bodiless spectator, nobody
  left in the world can fire, so there is nothing to render. Multiplayer
  spectating (watching another human's shots) is unaffected — the client's
  `RemoteProjectileReconstructor`/own-shot split (`app/session.cpp`) has no
  spectator-specific filtering either. Real fix is bot AI (out of scope for a
  render pass); until then, verify this one by spectating a session with a
  second human shooter, not solo local play.
- **A dead firer's splash ignores friendly fire.** `applyExplosionForce` reads
  the owner's team off the live agents, so a blast from a projectile whose firer
  has already been pruned falls back to team 0 and damages teammates. Fix by
  stamping the owner's team onto `ProjectileState` at spawn (a wire field) if it
  ever shows up in play.
- **Duel client half — what it deliberately does NOT do yet.** The client half
  is landed (STATUS.md "Duel: the client half"); these edges were left out.
  (a) **A promotion spawns you at your last pick**, not at a team spawn zone —
  a fresh joiner promoted before it has ever picked lands at the map origin.
  Map-side `spawn_zone` (landed — STATUS.md) is the real answer; until
  then a duelist should pick a spawn once during warmup. (b) **The banner is
  one line of text, centre screen** — no animation, no per-kind sound. (c) The
  spectator strip shows queue place + who is up next only; the spectating
  CSV's "hotkeys for players/places/flags + mini stats" bar is still unbuilt
  (see the spectator-camera item above).
- **The chat overlay's fade compares two different clocks.** `ChatLineTag::
  received_at_ns` is `session.cpp`'s `nowNs()` (steady_clock **epoch**) but
  `main.cpp`'s render loop ages it against `now_ns`, which is relative to the
  loop's own `start_time` — so `age_s` comes out large-negative and a chat line
  never fades, it just falls off the 16-line ring. The match banner (added with
  the duel client half) sidesteps it by comparing against `frame_start`'s epoch,
  like the hit marker does; fold chat onto the same clock when it is next
  touched.
- **Chat is host-ego + one joiner only, like every other served message.** The
  routing is written against `teamOf` and fans out per recipient, so it
  generalizes the moment `GameHost` serves more than one joiner — but until
  then "team chat" on a listen server only ever has two participants. Related:
  a joiner that Hellos before it has an id receives the all-scope backlog only
  (its team is unknown at that moment), and chat has no mute.
- **Chat rate limit — escalating cooldown** (user, 2026-08-03, low priority).
  Sender-side, doubling on repeat: after a line is sent the sender is silent for
  a cooldown `C` (starting at **1 s**); once `C` expires a window of the same
  length `C` opens — send again inside that window and `C` **doubles** (2 s
  silence, then a 2 s window, and so on); let the window pass without sending
  and `C` **resets to 1 s**. So ordinary conversation never trips it and a
  spammer backs off geometrically.
  Note when building it: a sender-side-only limit is bypassable by a modified
  client, so the same rule belongs on the **server** as the authority (the
  client copy is then just the UI affordance that greys the input and shows the
  remaining cooldown). Put the cooldown state machine in a pure, unit-testable
  function — it is all timing logic and trivially testable without a session.
- **`GameServer` retains an unread `StateHistory`** (`history()`): recorded
  every tick, never consumed — no lag-compensated hit-rewind exists yet.
  Build that consumer or stop retaining the history.

## Game modes (the plan is landed; these are its leftovers)

- **Nothing enforces even teams.** The join funnel lets any number of players
  pick any team, so a tdm can run 5v1. Irrelevant for `roam` (teamless) and
  `duel` (the ladder seats exactly two), which is why it never blocked the
  plan — but it needs an answer before tdm/ctf are played seriously. Options
  range from a soft "teams are uneven" nag to refusing a join that worsens the
  balance; a refusal has to be server-authoritative like every other team rule.
- **The modes past `roam`/`duel` are declared but unimplemented** —
  `shootout`, `arena`, `tdm`, `control`, `ctf`, `roughball` all have presets in
  `world/game_mode.hpp` and no logic of their own. By construction each is a
  scoring rule plus map-side objects, not a rework: `tdm` is already playable
  today (2 teams + kills scoring, both existing), and `ctf` needs the
  `objective` list (baked and validated, currently empty on every map) plus
  flag carry/capture rules.

## Stats / scoreboard (mostly done)

- **Server-browser stats summary** — the last unbuilt piece: fold a
  top-players / summary line into `k_server_info` so the Play tab shows more
  than the player count. (Accumulation, `k_stats` broadcast, and the Tab
  scoreboard overlay are done.)
- **`GameServer::m_stats` (and now `m_uid_archive`) are never pruned** — kept
  for all agent ids ever seen, plus one archived row per uid-bearing player
  that has disconnected (see "Stable per-player id from config" in STATUS.md).
  The uid archive changed *what* grows unboundedly (a reconnect with the same
  uid now reuses one continuously-updated row instead of minting a new one
  every time), not *whether* it does: a long-lived dedicated server with many
  distinct players (or many players who never got a stable uid) still
  accumulates entries forever. Bound both maps if that matters.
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
- **Kill/death sounds** not wired yet — sound them from the sim event stream
  (`WorldStepEvents.deaths`, which has attribution) rather than world-diffing;
  for networked clients this needs a death kind on the reliable event channel
  (`NetGameEvent` has none today).
- **Look-ahead lead is authoritative-paths only** — the ~3-tick explosion
  sound lead (`lookAheadExplosions`) runs where `events()` exists (local,
  host); the networked client plays a remote sound when its event arrives
  (~RTT). Deterministic terrain-impact despawns could be led a few ticks
  client-side by forward-simulating the reconstructed trajectory; agent-hit
  despawns inherently arrive at RTT.
- Sounds are **synthesized tones**, not samples; swap for asset-based audio
  when sound design starts.

## Config & front end

The config overhaul is **complete** — single source of truth (schema descriptor
+ generated `/schema`), schema-driven browser panel, per-domain named configs,
and the schema-driven in-game ImGui menu all landed (see STATUS.md "Config as
data" / "Per-domain named configs" / "In-game config menu"). Only the smaller
follow-ups below remain.

**Config fields not yet enforced / to fold in.**

- **Session tuning constants** (`k_simulated_ping_ms`, `k_snapshot_hz`, interp
  delay, correction-smoother knobs) live at the top of `app/session.cpp`; fold
  into `GameConfig` as they become player-facing.
- **Dash double-tap window is hardcoded** (`k_dash_double_tap_window`,
  input/input_sampler.hpp) — should become a user-adjustable GameConfig
  setting like the bindings.
- **Not every key is configurable** (user 2026-08-03, low priority backlog).
  Movement/view/weapon/menu keys are rebindable `Binding` fields, but the
  scoreboard (Tab), suit pick (1/2/3), team pick (F1-F4/F5/F8), spawn confirm
  (Enter), fly camera (F5), debug overlay (F3) and the spectator camera keys
  are raw scancodes compared in `app/main.cpp` — invisible to the browser panel
  and the in-game menu. Goal: **all** keys configurable through the one
  descriptor-table path. [KEYS.md](KEYS.md) tracks the current assignments and
  must be updated with any binding change. Note the F5/F3 gate described there:
  those keys mean different things on the map screen and in play, so folding
  them into bindings has to preserve the `app_mode` gating or they double-fire.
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
- **No first-launch setup flow — planned pre-ship work.** Today a fresh
  checkout just seeds `default.*.cfg` from schema defaults and plays with
  whatever's there (see `ensureConfigDir`). Before shipping, a first run with
  no configuration should instead prompt the player for their name,
  preferences, etc. *before* the engine launches, minting `player_uid` there
  — which is why the checked-in `default.player.cfg` carries no `player_uid`
  of its own (identity is minted once, at first-launch setup, not shipped in
  the default config). Not started.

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
- **`//src/fpsz/physics` back-compat alias** (→ `:sim`) can be dropped once
  `bazel query 'rdeps(//..., //src/fpsz/physics)'` shows no users, forcing
  every consumer to name `:types` (data) or `:sim` (kernel) explicitly.
  Optional; the alias is otherwise a harmless convenience.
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

- **Team colours should become configurable** (user, 2026-08-04; not wanted
  now, but the code must not paint itself into a corner). Players should be
  able to pick their own, or take canonical colours that may vary per map /
  game mode. Where this stands today, honestly:
  - **Good**: `render/visuals.hpp`'s `teamColor(team_id)` is the single palette
    and every consumer goes through it or `teamTinted` — capsules and
    nameplates in both backends, the chat overlay, the scoreboard, the spawn
    zones. Swapping its body for a lookup into a configurable palette touches
    that one function plus wherever the palette is sourced. It is `constexpr`,
    but **no call site depends on compile-time evaluation** (every one passes a
    runtime `team_id`), so dropping `constexpr` costs nothing.
  - **The real work is the model, not the plumbing.** Today's palette is
    **absolute** — team 1 is red for everybody. "Own team / enemy team" is
    **viewer-relative**, a different model: the same agent must render green to
    a teammate and red to an opponent. Every `teamTinted` call site currently
    passes only the *subject's* team, not the viewer's, so viewer-relative
    colouring means threading the viewer's team through all of them (the chat
    overlay already does this, and is the pattern to copy). Decide which model
    is wanted before building the config surface — a per-player palette on top
    of the absolute model is cheap; viewer-relative is the invasive one.
  - Per-map / per-mode canonical colours want the palette to arrive with the
    map or the mode rules rather than from client config alone, which argues
    for the palette being *data the server announces*, like `team_count`.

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

- **Projectile/trail rendering rework** — real traces from the fire position
  along the actual trajectory instead of fading per-snapshot dots. Planned as
  [PLAN-prediction-buffer.md](PLAN-prediction-buffer.md) Phase C (the
  reconstructed trajectories + fire events it builds on are landed); do after
  the netcode playtest below.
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

- **Layer-0-only helpers (multi-layer maps) — deferred, documented, not
  currently blocking.** The core movement/projectile ground contact
  (`physics_world.cpp`'s `step()`, `projectile.cpp`'s ground block) already
  runs through the full solid-volume/region model (STATUS.md); the items
  below are the remaining cosmetic/tooling call sites that still only ever
  see layer 0 (terrain-only, honest, extend later):
  - **Aim/spawn raycast** (`render3d/heightfield_pick.cpp`
    `intersectRayWithHeightfield`) raymarches layer 0 only (its own header
    says so) — a crosshair or map-select ray passes through a cave ceiling
    and lands on the floor below.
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
    `structure_renderer`) draws every layer's own quads unconditionally; a
    region-aware pick/raycast/2D view over the *volume* those layers plus
    regions describe is the same deferred extension as the three bullets
    above, not a separate gap.
- **Region authoring is analytic shapes only — no freeform painted regions.**
  A region is a circle, a thick line segment, or a hand-entered polygon
  (`world/region.hpp`); there is no tool path from a painted vertical-outline
  mask to a fitted polyline region. Deferred until a map wants a freeform
  cave wall a hand-picked polygon can't approximate well.
- **Region walls are always vertical.** `Region` has no taper/slant field, so
  a boundary can't lean the way an authored slab surface can tilt. Deferred;
  if added, the sim's per-column vertical-face assumption needs the same
  bake-time validation wall verticality never got a chance to skip.
- **Near-coplanar fringe at a layer meeting line.** Coincidence culling drops a
  quad whose four corners all match the layer below; a quad with only 1-3
  coincident corners is genuinely different geometry rising off the floor, so
  it cannot be culled, yet near enough to shimmer along the meeting line on a
  map with a converging rim. Wants a small depth bias on layers above 0 in the
  terrain renderer, not a mesher change.
- **A body spawned into a column whose layers have already crossed has no
  bearing face, so nothing bounds it.** The pinch constraint reads the void
  between the bearing layer and the one above it; where the two have crossed the
  intervals have merged into unbounded rock, there is no bearing face to name
  the pair from, and the body falls. Unreachable by movement — the pinch stops a
  body at the column where it stops fitting, well before the crossing — so it
  takes a spawn or a teleport into solid rock, the same disposition as the
  embedded-in-unbounded-rock case below. Where the merged rock does still carry
  a top (a cavern rim under a mountain slab), the failure is the mirror image:
  the clamp lifts the body onto that top, tens of metres up and outside. A
  **round** in that state is now caught — `stepProjectile`'s `insideSolid`
  backstop holds it where it started and counts a map impact, so an exploding
  kind detonates in the rock — while the **capsule** still has no such backstop.
  Give `step()` the same treatment if a spawn/teleport ever puts a body there.
- **The ego and projectile map-collision paths share the rules but not their
  order.** Both now run the same edge walls, region sweep + push-outs, pinch clip
  and interval clamps, through the same helpers. Two differences remain,
  deliberate but unverified: `stepProjectile` resolves **structures after** the
  pinch and the vertical clamps while `step()` resolves them before, and it
  builds its region cylinder inline rather than through `bodyCylinder`, so a
  round is not inset by the grounded tolerance a capsule is (a round resting
  exactly on a region's top can read as being inside it). Neither has produced an
  observed defect; fold them together when the projectile path next changes.
- **A body deeper inside a region's solid than its own radius gets no lateral
  push-out.** Deliberate: the lateral resolve is bounded to a shallow contact so
  it can never teleport a body across a slab to the nearest shaft, and an
  embedded body is the bearing face's job (it resolves out along the nearer of
  the interval's bounds). The remaining gap is a body embedded in a column of **unbounded**
  rock, which has no interval top to resolve against at all — only reachable by
  spawning or teleporting into one.
- **A body can climb the top of a solid region from inside its own footprint.**
  Falls out of the least-penetration rule now governing region volumes: a body
  whose feet are less than its lateral penetration below a region's *exposed*
  top is lifted onto that top by the interval clamp instead of being pushed
  sideways. On a body radius of 300 mm that is at most a 300 mm step up, taken
  only from inside the footprint (a body outside it is pushed out first), so it
  reads as stepping onto a low ledge rather than as a climb. Tighten only if a
  map authors a region whose top must be unmountable from beneath.
- **A structure ride that loses its adhesion no longer falls through to a region
  boundary in the same tick.** The unified face-support classification returns
  one winner, structure first, so a region boundary is not re-probed when the
  structure's `requiredAttachPull` exceeds the budget. Needs a structure and a
  region wall within a body radius of each other to be observable at all.
- **Culled quads leave their vertices in the buffer** (a few percent of a
  layer's vertex buffer on a map with a converging rim). Compacting needs a
  second pass; measure before bothering.
- **Polygon region clipping/loop tessellation is unexercised beyond
  closure/winding unit tests** — the plan's own risk call (ship circle/wall
  first). `regionBoundaryLoop`'s polygon path emits the authored vertices
  verbatim (no resampling, since straight edges need none), and
  `clipCellAgainstLoop` treats it identically to circle/wall, but no map uses a
  polygon region yet to exercise it end-to-end. `region_wall_mesh`'s top/bottom
  cap fan (centroid-based) is ALSO unexercised for a concave polygon — a
  reflex corner could wind a fan triangle backwards; circle/wall are always
  convex so this is untested rather than known-broken. The spawn-zone overlay's
  fill (`render3d/spawn_zone_mesh.cpp`) fans from the centroid the same way and
  inherits exactly the same gap; no authored zone is a polygon yet.
- **Region surface-clip straddling detection is corner-based, so a hole
  small enough to graze a cell edge without ever containing a lattice corner
  is invisible to the clip entirely** (`terrain_mesh.cpp`'s `emitClippedCell`
  and its `any_touch` fast-path pre-check both decide "does this region touch
  this cell" by testing the 4 lattice corners against `pointInRegionFootprint`
  — never the cell's edges/interior directly). For the shipped cave shafts
  (radius 7-12 cells against a 1-cell-radius sagitta of a few tens of mm)
  this is unreachable in practice: a chord that shallow can't duck into a
  whole cell without touching a corner. It IS reachable for a small hole
  whose boundary happens to graze a cell edge near its midpoint — confirmed
  with a synthetic fixture (`shallowGrazeOnOneLatticeEdge` in
  `terrain_mesh_test.cc`) where the cell is rendered whole, missing the
  bite completely, rather than ragged. Fixing it means testing a cell's
  edges/interior against the region shape directly (or against the
  tessellated boundary loop's segments), not just its 4 corners.
- **`regionBoundaryLoop` never resamples a straight segment (a wall shape's
  flat sides, a polygon's authored edges) even when the layer surface it is
  pinned to varies non-linearly along that segment's real-world length** — only
  the two endpoints are ever resolved. Plan-view straightness has no curvature
  to refine, but the VERTICAL span can still swing between those two sparse
  samples on an undulating floor (`gen_cave.py`'s ~60 m wall/divider runs).
  `region_wall_mesh`'s per-vertex fix (each quad vertex now uses its own
  endpoint's resolved z, see below) removes the systematic gap/sliver this
  caused, but a residual few-hundred-mm deviation from the true mid-span floor
  can remain between the two sample points on a sharply undulating floor.
  Fixing it means resampling a straight segment by height curvature, not just
  plan-view curvature, in `world/volume_sample.cpp` (owned by the sim side of
  the map-volume-rework split, not render3d) — flagged here rather than
  duplicated into the renderer.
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
- **Volume-query cost is unmeasured.** On a map with layers or regions, every
  agent pays two `classifyVolumeContact` calls (each `solidIntervals` over every
  layer, plus up to nine footprint samples), two `nearestBoundaries` probes and
  one boundary sweep per tick, and every projectile a lighter version of the
  same — all allocating. Never profiled; measure before optimising — layer and
  region counts are both tiny today.
- **Map overview functionality**: from the game state, generate a simple 2D
  overview — map with symbols for agents, simplified projectiles — used as
  (a) a minimap, (b) a full map overlay for tactical reading and
  respawn-location setting, (c) a low-fidelity live "watch" view on the web
  interface. Blocks the two spawn-flow leftovers below, and the server status
  tab immediately below.
- **Server status tab in `--configure`** (user, 2026-08-04; scheduled to land
  **together with the map-overview "watch" view above**, which is its live-view
  half). `serve/ConfigServer` is a *launcher*: each start action `posix_spawn`s
  an independent child and keeps serving, but **nothing tracks or stops the
  children**. So a started server cannot be stopped from the panel, and
  starting another on the same port throws a runtime error the user has to
  resolve by hand. Wanted: a **per-running-server status tab** listing the
  servers this machine has launched, each with its settings **editable**, a
  **restart/stop** control, and the **live low-fidelity map view** as its
  preview pane. Needs the panel to own child handles (pid + port + config set)
  and survive its own restart (children outlive the panel today).
  **Separable and doable sooner if the port collision gets annoying**: track the
  spawned children, offer stop, and turn "port already in use" into a readable
  panel error instead of a runtime throw — none of that needs the map view.
- **`bot_teams` friendly fire needs a team mode now** (2026-08-04, with the
  join funnel). The debug bot trios still take `k_friend_bot_team` /
  `k_enemy_bot_team`, but the ego no longer inherits the friend team from
  `makeWorld` — it gets whatever team the funnel picks, which in a teamless
  mode can only be 0. So the friendly-fire playtest wants a mode with
  `team_count >= 2` (pick team 1) rather than `roam`. Wanted, if it grates:
  make the bot trios take the ego's own team + the next one, so the toggle
  works in any mode.
- **A never-spawned joiner cannot become a server-side spectator** (2026-08-04,
  with the join funnel). A joining client has no agent id until its first spawn
  request, so an F8 before that is only local (it gets the free-fly camera, and
  the host holds no spectator record for it). Harmless today — it is bodiless
  either way — but it means the host's spectator list misses a player who never
  spawned. Fix with an id minted at connect rather than at first spawn.
- **Local play does not consult spawn zones server-side** (2026-08-04,
  narrowed 2026-08-04: the PICKER now refuses an out-of-zone click on every
  path, local included, so a local pick lands in a zone in practice).
  Single-player local respawn still rebuilds its whole `GameServer` from
  `makeSpawnState` directly rather than going through `GameHost`, so it
  bypasses `selectSpawn` -- the safety net for a pick made before the team was
  known is missing there. Harmless today (zones only matter for team modes,
  which need a host), but "the server places you" is true for hosted play only.
- **A mirrored map cannot mirror a team's spawn zone** (2026-08-04). Zone
  mirroring is opt-in and the reflected copy keeps its team binding, so a
  symmetric two-base map must author both teams' zones by hand. A ctf-shaped
  map wants a "reflect and flip the team" convention instead; decide it with
  the first ctf map, not before.
- **Map objectives carry no logic** (2026-08-04). `MapObjective` /
  `ObjectiveKind::k_flag_stand` are baked, validated and round-tripped, but
  nothing reads them and every map's list is empty — deliberate: the format is
  ready so ctf/control need no format change. The flag entity, carry/capture
  rules and scoring are the mode work itself.
- **Spawn flow leftovers** (the flow itself is landed — see STATUS.md "Spawn
  flow"): picking a NEW spot during an active countdown is not treated as a
  re-pick/reset (the confirm is committed, further confirms ignored — the
  countdown is short); team-only spawn-marker visibility (today all markers
  are visible to everyone) belongs with the minimap work above.
- **Tutorial "mission" map** (placeholder, user 2026-08-03): a simple guided
  map teaching movement (ski/jet/attach) and gunplay — wanted alongside the
  ship-v0 deliverable ([PLAN-ship-v0.md](PLAN-ship-v0.md)) but out of its
  scope. Authoring only (PNG + manifest + structures); no scripting system
  implied — signage/geometry can carry the teaching.
- **Manifest prefabs section** (former map-format plan Phase 4): named groups
  of primitives in a local frame, instanced with position/yaw (and optionally
  a local mirror). The flat structure list suffices to ship; design prefab
  semantics with real authored maps in hand. Acceptance sketch: instancing
  round-trip tests; a house expressed as a prefab matches its hand-placed
  primitive list.
- **Structure-primitive backlog** (user 2026-07-20): full 3-axis orientation
  (yaw+pitch+roll — today yaw-only; a field addition, not a redesign) and
  "pipe corner" primitives connecting pipes of different orientations.

## Hygiene

- **`buildBillboardQuad` has no consumer**: implemented and tested
  (render3d/primitives) but nothing in the app calls it — wire it up for its
  intended camera-facing sprite use (particles/effects) or drop it.
- **Weapon tuning pass**: cooldown/launch-speed numbers beyond the CSV's
  qualitative rate-of-fire tags are invented placeholders (e.g. the Mortar
  cooldown) — schedule a balance pass when tuning starts in earnest.
- **Hermetic SDL3 + shader toolchain**: `//third_party/sdl3` is a stub linking
  the system `-lSDL3`, and `glsl_shader` genrules invoke system `glslc` +
  `python3` from PATH (tools/shaders/shader.bzl). Owned by
  [PLAN-packaging.md](PLAN-packaging.md) Phase 1 (SDL3 from source, pinned
  `glslc`, and `embed.py` rewritten as a host `cc_binary` to drop the
  `python3` dependency).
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
- **Omni-ski energy phases**: the energy-fed edge hold (grind self-terminates
  at 0 energy; a heavy downward attach sinks then levels), the speed-scaled
  rate-capped carve (a fast wall-dive levels within a sane distance; ground
  carving still costs speed to turn hard), the jet-gated active hold
  (attached + ski + jet holds height and costs energy; ski-alone does not),
  and edge-balancing atop rails/copings still working after all of it.
- **NW speed park**: top speed reached by ramp end; each wall angle and both
  pipe runs (incl. outside/top-of-pipe riding and the rotating-gap 270°
  segments) attachable from a run.
- **Compiled rolling-hills map feel**: the shipped `.fpsmap` now comes from
  the PNG source, not the generator (normals differ up to ~2.3°) — confirm
  ski feel is unchanged.
- **Prediction-buffer netcode** (needs a real `--host` + `--connect` pair, not
  simulated ping): agents glide sub-tick in both render paths with no
  capsule/nameplate/effect decoupling; remote projectiles render at full rate
  with correct trajectories and endings (no ghosts, no double own-shots); own
  predicted shots don't flicker between lean/full snapshots; every remote
  shot/blast produces a sound (~RTT delay is inherent, not a bug);
  reconnect/rejoin still converges.
- **Chat** (needs a real `--host` + `--connect` pair): Y/U open the field with
  mouselook released and nothing leaking into movement or firing, Enter sends,
  Escape cancels without sending, lines fade out at a readable pace, a team
  line never shows up on the other team, and a spectator still sees all-chat.
- **In-game config menu feel** (Escape; live rebinds/sensitivity/identity).
- Remote-entity interpolation + own-shot prediction feel.
- Correction smoothing feel on a jittery link.
- Two-machine LAN play generally (the transport only became LAN-capable after
  the INADDR_ANY fix; earlier "two-machine" tests were same-host).

