# Status quo

Where the code *is* — no history, no rationale beyond what explains the current
shape. For the destination see [TARGET.md](TARGET.md); for open defects see
[ISSUES.md](ISSUES.md); for style see [GUIDELINES.md](GUIDELINES.md).

## Build & run

- **C++20, Bazel (bzlmod), clang-21** pinned in `.bazelrc` (clang-22 has an open
  mp-units regression — do not unpin without checking upstream).
- SDL3 (system `-lSDL3`) + Dear ImGui (`SDL_Renderer` backend for the 2D
  path, `SDLGPU3` backend for the 3D path); mp-units (http_archive) for typed
  physics. Shaders: GLSL → SPIR-V via system `glslc`, embedded as C++ arrays
  (`tools/shaders/shader.bzl` `glsl_shader` macro → `k_<name>_spv[]`).
- `bazel build //...`, `bazel test //...`. Run the client via `./play` from the
  repo root (map paths are relative). Lint/format run via the pre-commit hook —
  do not run clang-format/clang-tidy by hand.
- **Map assets are build products, not checked in.** `maps/<name>_source/` (JSON
  manifest + 16-bit PNG layers) is the source of truth; `//maps` bakes it with
  `map_compile`. Tests take the baked output as a data dep, so they always run
  against the geometry the source describes. `./play` reads a relative path, so
  materialize them once after a source change:
  `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`
  (`/maps/*.fpsmap` is gitignored). `map_compile`'s visibility is limited to
  `//maps` so its stb/json deps stay out of the game graph.
- Modes: `./play` (local), `--host`, `--connect IP [--port N]`, `--serve`
  (dedicated headless server), `--configure` (browser launcher).
- **`physics` dep split** (`:types` = data/interface headers, `:sim` = the
  kernel `.cpp`s, `:physics` = back-compat alias to `:sim`): every SDL-gated
  target (`render`, `input`, `app:hud_overlay_tuning/suit_render/
  hud_overlays/entity_effects/view_cameras/main`) is now on the minimal dep.
  `render` and `audio:sound` stayed on `:sim` — both call
  `physicsPropertiesForProjectile`/`yieldPropertiesForProjectile`, declared in
  `:types`' `projectile.hpp` but defined in `projectile.cpp` (a `:sim` source),
  so the linker requires the kernel lib even though the call sites are pure
  data lookups. `bazel query 'rdeps(//src/..., //src/fpsz/physics:sim)'`
  therefore still lists app-layer targets (`main`, `hud_overlays`,
  `entity_effects`, `suit_render`, `view_cameras`, `session`, ...) —
  transitively through `render`/`audio:sound`/`server`, not because they call
  the kernel directly.
- **`layering_check`**: every `cc_test` that includes `gtest/gtest.h` now
  declares `@googletest//:gtest` directly (mechanical, done). The feature
  itself is **not** on in `.bazelrc` — even `//src/fpsz/physics:types` alone
  fails under `--features=layering_check` because `fmt` (pulled in via
  mp-units) doesn't declare its own transitive STL includes as a module; that
  needs a hermetic/patched `fmt`, out of scope without touching third_party.

## What works today

**Simulation core** (`src/fpsz/physics`, `sync`)
- Pure `stepWorld(WorldState, WorldInput, map) -> WorldState` at 100 Hz;
  deterministic and replayable on one binary (`replay_test`). Multi-agent: ego
  + bots + one joiner, all through the same kernel.
- **Game-event stream** (`physics/events.hpp`): `stepWorld` optionally emits
  `WorldStepEvents` (damage {source, target, amount} + deaths {killer, victim})
  — a deterministic side-channel (never in snapshots, nullptr on the client/
  replay path). `applyDamage` returns health removed; the collision/explosion
  resolvers report attributed damage; `stepWorld` attributes kills at the
  prune. The reusable stream sounds and the remote-round-density fix will share.
- Suits (light/medium/heavy, CRTP `step<Suit>`, no vtables) and weapons (melee,
  chaingun, disc, grenade, mortar). Shield + armor + damage (shield-first),
  death = agent removed from the world.
- **Movement constraint** (`physics/movement_constraint.hpp`): the session is
  either **clamped** to a vertical plane (the slice — default, the classic
  behavior) or **unclamped** (free heading: accel follows the input's
  quantized `view_yaw`, W/S forward/back + A/D strafe, momentum world-space;
  pitch never tilts thrust). Unclamped skiing is **directional along the
  held-key axis relative to the heading** (forward = yaw, diagonals = yaw±45°,
  side = yaw±90° — as if on a virtual slice along that axis); with no keys
  held it free-slides omnidirectionally. Discs uniquely ignore gravity
  (per-kind `affectedByGravity`).
- **Structure-face attach (wall/pipe wall-ride)** — unclamped only, explicit
  **press-to-attach / release-to-detach**. The grab is decided **at the contact
  itself**, inside the structure sweep in `step()` — at ski speed the body covers
  far more than the attach band per tick, so a start-of-tick band test misses
  almost every approach. Conditions are just: ski key held, the contacted face not
  overhanging (`normal.z ≥ -k_attach_overhang_slack`). **No speed requirement and
  no approach requirement.** The contact resolves with the ordinary landing model
  (`resolveImpactVelocity`, identical to a terrain landing); if the resulting
  outward rebound would separate the body more than `k_attach_stick_rebound_mm`
  in one tick the grab is refused — the ordinary obstacle bounce stands and the
  transient `PlayerState::attach_refused` one-shot fires (cosmetic, not
  serialized). Releasing ski detaches that same tick (`structure_supported`
  clears, the body falls); there is no speed-based peel-off. While attached, the
  attachment constrains only the normal direction: gravity acts along the face
  in full, friction is omnidirectional (`skiOmnidirectionalAccel`) — with no
  movement key at all it's a plain slide, not a magnetized rail. Any held
  movement key (W/A/S/D) builds a surface-relative ride line (`wallRideLine`:
  view-forward projected onto the face — or, on a considerably rolled/steep
  face, the horizontal default, per `faceForwardDir` — rotated 45° up/down the
  face by left/right; forward/back alone sit at that baseline unrotated, so
  holding forward across a plumb wall commits to a horizontal line) and two
  things carve onto it: the velocity (`skiSteerAccel`, speed-preserving) and the
  **acceleration itself** (`filterOffLineAccel`) — every tangential force
  (gravity included, not just friction) has its off-line component diminished
  to `k_ski_offline_accel_fraction` of itself, the anisotropic ski-edge carve.
  A down-angled line accelerates under gravity, an up-angled one decelerates;
  terrain skiing keeps the friction-only filter instead
  (see ISSUES.md "Directional ski filter differs..."). `structure_supported`
  + `attach_normal` are the authoritative attach latch the HUD arrow reads.
- **Staying on the face** is three cooperating pieces, all attached-ride only.
  The swept push-out is the hard constraint; `k_attach_track_spring` pulls the
  body up a real capsule-to-face gap so a face curving away doesn't drift out of
  the detach band; and `rotateVelocityOntoFace` re-tangents the velocity onto the
  settled face **speed-preservingly** each tick, so a curving ride doesn't bleed
  energy the way an impact model would. Whether the attachment holds at all is
  the **adhesion budget** (`requiredAttachPull` vs `k_attach_adhesion_max`): it
  charges only *tension* — following a face that curves away, plus gravity's
  outward component past vertical — since a face curving into the body pushes
  for free. Exceed it and the ride lets go ballistically. That one shape-agnostic
  rule covers convex seams and past-vertical pipe rides alike, so
  `classifyStructureSupport` answers pure geometry and `step()` owns the dynamics.
- **Structure primitives** (`world/structure_primitive.hpp`, `.fpsmap`):
  yaw-only box / wedge / **thick-walled pipe**. A pipe's `radius_mm` is the ride
  surface; `thickness_mm` (default 300) extrudes the wall to the non-ride side
  (outward for concave, inward for convex), and `arc_edge` finishes each sweep
  end with a flat cut or a rounded lip (coping). Rendered solid (inner + outer
  shells, annular end faces, edge caps — `render3d/structure_mesh`) and collided
  solid (`capsuleArcOverlap` pushes out of the nearest of the two shells / end
  cap; the ride face stays at `radius_mm` so Phase 2 support is unchanged).
- **Map format** (`world/map_data`, `.fpsmap`): a single **unversioned DEV
  format** (magic `FPSZMAPD`) — the repo is the version of record, no in-file
  version or backward-compat readers (see GUIDELINES). Header + extent + N
  height/normal layers + a flat structure list; a NaN layer height marks a
  NO-SURFACE hole on layers past 0. Change the layout freely and regenerate the
  checked-in assets.
- **Map authoring** (`world/map_compile` + `world/map_export`, build-time
  tools): a JSON manifest + one 16-bit grayscale PNG per layer bake into
  `.fpsmap` via `saveMap` — integer-mm affine height decode, central-difference
  normals, multi-layer hole-mask validation, compile-time mirroring (shared-
  seam terrain + structure reflection, `"mirror": false` opt-out) and
  `ground_relative` placement. `map_export` is the inverse (any `.fpsmap` →
  PNG + manifest source). The game/server load `.fpsmap` unchanged; the tools'
  stb_image / nlohmann-json deps are visibility-restricted and never enter the
  sim graph.
- **The shipped map is compiled, not generated.** `maps/rolling_hills_source/`
  (a 16-bit PNG + `rolling_hills.json`) is the source of truth; `map_compile`
  bakes it into `maps/rolling_hills_1600x1600.fpsmap`. `gen_rolling_hills` is
  **deprecated / out of the loop** (kept as the reference the source was
  exported from). Numeric convergence generator → compiled: height max 2.0 mm
  (= z_step/2), normals (central-diff vs analytic) mean 0.10° / p99 0.23° /
  max 2.28°. A gameplay playtest is still pending (GPU machine only).
- **Multi-layer + vertical walls.** `maps/cave_source/` (`gen_cave.py`) compiles
  to `maps/cave.fpsmap`: a 3-layer cavern whose four side shafts are lined with
  vertical **walls** and one open skylight. **Walls are first-class sparse
  records**, not a per-cell kind: `MapLayer.walls` is a `std::vector<WallCell>`
  sorted ascending by cell index, each carrying its own `bottom_m`/`top_m` span
  and a **full 3-component** outward unit normal. `CellKind` is therefore only
  `{k_surface, k_hole}`, and `normals_xyz_m` **always** means the surface normal —
  so a shaft's rim cell keeps its walkable top (the defect this shape deleted).
  Lookup is `findWallCell` (`lower_bound` on the sorted vector); the footprint
  probe does one `lower_bound` per row of its column box, never a full scan.
  `validateWallRecords()` rejects at bake time anything unsorted, non-unit, or
  non-horizontal (`|n.z| > 1e-6`) — the sim's verticality assumption is enforced
  at the seam rather than assumed, so slanted walls (which the record shape
  already permits) cannot arrive silently. Also rejected: a wall with no adjacent
  opening, one on the NO-SURFACE sentinel, or one whose span does not rise to the
  layer above. `map_export` round-trips walls (kind-mask PNGs reconstructed from
  the records). Only prefabs remain for the map format itself — see
  PLAN-map-format.md.
- **Multi-layer sampling** (`world/layer_sample.{hpp,cpp}`, physics-free leaf).
  `sampleLayerFace(map, layer, x, y)` is the per-layer generalization of
  `sampleGround` — layer 0 is **bit-identical** to it, pinned by a sweep test
  that a transposed-but-equal lerp order fails. `sampleColumn(map, x, y, z)`
  selects three independent optionals against a body's z: the highest surface at
  or below (`support`), the lowest above (`ceiling`), and the wall segment
  spanning it. **Interpolation contract:** a quad blends bilinearly only when all
  four cells are `k_surface`, otherwise the nearest cell alone — a hole has no
  height to blend (see ISSUES for the faceting this costs near a rim). A
  non-finite height is no face, so a hole's NaN cannot escape. A rim column
  reports **both** its walkable surface and its wall, since walls no longer
  displace the surface normal. `sampleFootprintWalls` adds the radius-aware
  probe: a body inside a shaft is over the hole cell and its own column reports
  no wall, so the walls must be gathered from the neighbouring rim columns.
- **Multi-layer ground contact** (`physics/layer_contact.{hpp,cpp}`).
  `classifyLayerContact` is the sim-side half of that split — `world/` answers
  geometry, physics answers what it means for a body. `step()`'s start- and
  end-of-tick contacts and `stepProjectile`'s ground block all run through it, so
  **slab tops are standable, holes drop you through, and a round detonates on a
  ceiling** instead of flying through solid rock. A ceiling is an upward blocker
  only, never support (its baked up-normal is negated to face the body below);
  the ceiling clamp resolves before the ground snap, so a gap shorter than the
  body leaves it on the floor rather than shoved under it. Both call sites
  classify at the **start-of-tick z** with the end-of-tick x/y — the faces
  bounding the gap the body was travelling in, so a fast fall lands on the slab
  top it crossed. No new `PlayerState` state and no wire bump: which face bears
  the body is a pure z comparison against faces that are disjoint in z, so there
  is nothing to hysteresise. Terrain-only trajectories are byte-identical, pinned
  in `replay_test`.
- **Shaft walls block and ride.** A wall cell is a solid rim cell, so its face
  lies on the **boundary** of the cell's owned square, not at its column: the
  face is the tightest plane carrying the baked normal that still contains that
  square (`offset = dot(column, n) + half_cell * (|n.x| + |n.y|)`). Axis-aligned
  rim cells give exactly the shaft boundary; a diagonal corner cell gives a 45°
  chamfer that is inert because the two edge planes bind first. The plane is
  **one-sided** — the format stores a face, not a slab — so a body already behind
  it is left alone rather than shoved into the shaft. Two functions, no shared
  state: `sweepWallContacts` (geometry + motion → push-out) and
  `classifyWallSupport` (geometry + intent → support), the same split
  `classifyStructureSupport` draws. **Tunneling is closed-form, not substepped**:
  a wall is a plane, so the crossing solves analytically from the signed
  distances at both ends of the tick, and one probe over the widened swept volume
  covers the whole path. A mid-sweep crossing clips x/y only and leaves z to the
  ground/ceiling clamps — clipping the fall too would stall a body sliding down
  the wall every tick. **The ride is the pipe-wall ride, not a second
  implementation:** `classifyWallSupport` feeds `normal0`/`grounded`/`attach_gap`
  exactly as structure support does, and `structure_support_active` generalized
  to `face_support_active` at all five ride sites. No new `k_` constants — the
  attach band, walk cutoff and overhang slack matched semantically, so the user's
  tuning surface stays one set of knobs.
- **Converging layers enclose (organic cave closure).** Where a ceiling layer
  curves down onto the floor, the two faces form a **wedge**, and a wedge cannot
  be solved by a push-out along the face normal — a push-out permits tangential
  sliding, keeping `1/(1+s²)` of the motion per tick, which at the shipped map's
  closure (`|n_h| = 0.0455`) cancels **0.2%**. The body sails through. So the
  contact resolves as two halves: the existing **vertical** head clamp, plus a
  **lateral closed-form clip** on `closure = ground.height + body_height -
  ceiling.height` (how far the head reaches past a column's ceiling while the
  feet are on its ground). Positive closure means the column is solid; the tick's
  lateral motion is clipped where closure would cross zero, and the into-face
  horizontal velocity is cancelled along the ceiling normal's horizontal part.
  The invariant is **closure may never increase past zero** — exact at any speed
  (no tunnelling), and it **blocks without ejecting**, so a body already in a
  too-tight column is held rather than flung out. Measured on `cave.fpsmap`: all
  3588 closed columns now name the cavern ceiling (was 0), no jet from a closed
  column rises, and walk rays halt in all four directions exactly where the gap
  equals body height, penetrating ≤ 0.1 mm with zero drift over 1000 further
  ticks.
- **The ceiling is anchored to the support, not to the body's z.** A face at
  exactly z is `support` (lowest layer wins the tie), and a second face at that
  same height is still the `ceiling` — a resting body's feet are always exactly
  on its ground, so a z-anchored split let one rounded millimetre put a coincident
  pair on the wrong side and promote the next face (40 m of rock up) to headroom.
  The two faces bound a gap in the *map*, a property of the faces rather than of
  where in the gap the body sits. A ceiling may therefore be **below** the body:
  that is the map saying the body is inside solid geometry, and it resolves back
  out. `support` is consequently the **bearing face** — highest at or below z, or
  the lowest above it when the body is under everything — a promotion that now
  lives in `sampleColumn` alone.
- **`validateLayerOrder()`** rejects at bake time a layer authored below the one
  beneath it (touching is legal — that is how a cavern closes), with a `1e-4 m`
  slack absorbing the float round-trip of two layers decoded from different
  integer-mm affines. Coincidence culling in `terrain_mesh.cpp` drops quads whose
  four corners match the layer below (3204 of layer 1's 8788 on `cave.fpsmap`).
- **`PlayerState::wall_supported`** is the map-wall attach latch, wire format
  **v4**. Kept apart from `structure_supported` (rather than merged) because each
  latch is the `was_attached` input to its own hysteresis — one shared bool would
  let a wall ride silently widen a nearby structure's detach band. `attach_normal`
  is shared, since only one face is attached per tick. Mutual exclusion is
  structural, not conventional: the wall branch requires `!grounded` at tick
  start and `!structure_supported_out && !on_ground_out` at tick end.
- Input carries quantized
  `view_yaw`/`view_pitch` (`core/angle.hpp`, uint16 turns) + `move_forward/
  back` — wire format v2. Reachable from gameplay in local play (side/third/
  first views, live Z/V toggles) and in networked play when the server-announced
  session is unclamped.
- Fixed-point authoritative state (int mm / mm-s), affine `TickPoint` time.
  Collision has a sweep-and-prune broad-phase for ball-vs-ball.
- `StateHistory` ring (rollback), versioned little-endian serialization with
  bounds-checked, range-checked decode.

**Netcode** (`src/fpsz/net`, `server`, `client`, `app/session`)
- Server-authoritative + client prediction/reconciliation. **Tick-tagged
  input**: the client stamps each input with the tick it produces, the server
  applies it at exactly that tick — a correct prediction reconciles as a
  bit-identical no-op (`net_session_test`).
- **Adaptive client lead** from a ping/pong-measured RTT. **Render-side
  correction smoothing** (mispredictions ease out, teleports snap).
- **Remote-entity interpolation** (delayed-clock snapshot playback) + **own-shot
  prediction** (own projectiles from the predicted world, instant + full rate).
- **Delta-compressed snapshots** vs the client-acked baseline (`sync/byte_delta`),
  loss-safe (deltas name their base; no ack ⇒ fulls).
- **Latched input hand-off** (`sync/latched_input_buffer`) — sub-tick clicks
  never lost between the 240 fps sampler and the 100 Hz sim.
- **Liveness**: client reconnects forever (incl. host restart); host drops
  timed-out joiners (no ghost bodies).
- **Transports behind one `Channel` interface**: `UdpChannel` (Hello-latch
  admission, INADDR_ANY, out-of-band server-info query responder) and
  `WebSocketChannel` (full RFC 6455 server+client, non-blocking, own
  SHA-1/base64). `ws_session_test` drives a full session over WebSockets
  unchanged. `LoopbackLink` is the deterministic in-process test/sim link.
- **Identity**: name + color are join metadata (`k_player_info`/`k_roster`,
  never in snapshots); rendered as nameplates above health bars, bots derive
  `bot_<suit>` locally.
- **Server browser query**: `k_server_info_request`/`k_server_info` answered
  out-of-band (name/map/player-count/max) without disturbing the session.
- **Session clamp announcement** (`k_session_info`): the server owns whether the
  session is clamped (`server_clamp = none | y0`, default `none`/unclamped) and
  announces it — at join and on the roster cadence, so late joiners and
  reconnects converge. The client feeds it to `GameClient::setConstraintOverride`
  (snapshots omit the constraint) and gates its third/first view toggles on it:
  an unclamped session lets each client's view drive a free heading, a clamped
  one locks the heading and keeps the old shared y=0 slice.
- **Player stats + scoreboard.** `GameServer::stats()` accumulates per-agent
  kills/deaths/damage dealt/taken/top-speed authoritatively from the event
  stream (keyed by stable id, persist across respawn). The host broadcasts them
  as `k_stats` on the roster cadence; every client renders a **Tab-held
  scoreboard** overlay (stats joined with the roster for names, bots named
  locally). Still not folded into the server-browser summary.

**Sound** (`src/fpsz/audio`)
- Sounds "render" on their own thread (`runSoundThread`, SDL **stereo** audio),
  fed a `SoundQueue` the session threads push into — the audio counterpart of the
  render loop. Tones are synthesized (no asset files). Events carry an
  **origin** (your own predicted shots sound **local** and instant; others'
  shots + explosions get a **remote** confirmation), a **`play_at_ns`** target
  on the shared steady_clock, and the source **`ProjectileKind` + world
  position**.
- **3D placement.** A pure, unit-tested `spatialize(listener, source)` maps to
  `{gain, pan}`: gain is inverse-distance with a near-clamp and a linear taper to
  0 at a max-audible cutoff; pan is the bearing on the listener's right vector
  (equal-power stereo). The ego's pose (position + facing yaw) is published each
  frame from `main.cpp` (`SnapshotBuffer<ListenerPose>`, app-side, never
  serialized) and read by the sound thread. Local ego-origin sounds stay full +
  centered. `SoundMixer` renders interleaved L/R.
- **Per-weapon / per-load timbre.** `synthesize()` is a pure, unit-tested map:
  each `ProjectileKind` gets a distinct fire timbre, and explosion oomph (lower
  fundamental + longer decay + more amplitude/body/noise) scales from the
  projectile's own blast figure (`yieldPropertiesForProjectile().
  explosion_peak_damage`) — the sim's single source of truth, no duplicated
  table.
- **Continuous loops.** Sustained jet (bassy thruster) + attach (low hum) voices
  driven by `PlayerState.jetting` / `structure_supported`, sampled per audible
  agent each frame into a `LoopQueue` replace-set; the sound thread cross-fades
  them in/out (attack/release, no click) and tracks each moving source's pan.
  Remote agents' loops ride the same snapshot flags + position (no wire change).
- Producers split by authority: the host and local non-networked path push
  straight from the once-per-tick `stepWorld` **event stream** (`events()` /
  `pushEventSounds`, typed `FireEvent`/`ExplosionEvent`); the predicted client /
  local-networked path keeps the idempotent `SoundDiffer` (replay-safe). No
  device ⇒ silent, still playable. Not yet: occlusion/reflections, kill/death
  sounds, asset samples.

**3D renderer** (`src/fpsz/render3d`, selected by `render_mode = 3d` in
`fpsz.cfg`; `2d` is the default and permanent)
- Custom renderer on **SDL_GPU** (Vulkan on Linux); one render pass per frame
  (color + D32 depth) with scene draws before the ImGui HUD (`GpuContext`).
  Feature parity with the 2D view, playtest-verified.
- **Binding conventions live in `render3d/camera3d.hpp`'s header comment**
  (read before touching render3d): double math, world mm, RH z-up,
  column-major `Mat4`, depth 0..1, and **no y-flip anywhere — SDL_GPU NDC is
  y-up on all backends** (baking the classic Vulkan flip mirrors the image).
- Terrain: chunked mesh straight from the heightmap layer (positions mm +
  stored normals), height/slope-shaded + distance fog; entities: per-suit
  capsules, projectile/explosion/trail spheres (opaque + depth-sorted
  translucent passes); shield shell + bar overlay; nameplates/health bars via
  `worldToScreen` + ImGui foreground list.
- Cameras: gameplay **chase camera** with slice-plane mouse aiming (the aim
  world point is identical to the 2D `screenToWorld` result — the sim can't
  tell the views apart), **F5 fly camera** (debug), tilted top-down
  **map-select camera** with ray-heightfield spawn picking
  (`heightfield_pick`), **F3** debug force widget (top-right, view-rotated,
  fixed scale) + at-ego ground normal.
- **Shared visual data** (projectile palette, fade curves, shield colors, bar
  geometry, debug styles) has one source: `render/visuals.hpp`; both render
  paths consume it. (hud.cpp's weapon colors are a deliberate separate
  retune.)

**Views, toggles & speed-perception aids** (both render paths)
- **Z** = first ↔ third person (from 2D it swaps the backend to 3D and enters
  mouselook, session permitting); **X** = side view, cycling mouselook →
  side-3D → side-2D → side-3D (**runtime SDL_Renderer ↔ SDL_GPU backend
  swap** on the live window, executed at frame-top; `render_mode` is only the
  launch default). A 2D-rendering listen-host always clamps its served
  session (unclamped + 2D view = agents drift off the visual plane).
- **Trails are time-windowed continuous streaks in BOTH paths** (single
  source: `render/visuals.hpp` "Trails" section): per-kind projectile windows
  (chaingun 100 ms … grenade/mortar 500 ms), ego/jet trail 500 ms in the
  effect color, sub-tick interpolated projectile head in 3D — no discrete
  fading dots anywhere.
- 3D terrain: 5 m bright grid + subtle topo contour lines (constants atop
  `terrain.frag`); fixed star field (deterministic directions, point-list
  pipeline) for relative-speed feel; opaque bottom-cap ski glow in the
  effect color (no shield-shell blend conflict).
- **Hit-confirm marker**: red X overlay for 500 ms on confirmed damage to
  another agent, at the crosshair in mouselook views, at the cursor in side/2D.
  Authoritative paths read it from the tick's damage events directly; a networked
  client (no damage events of its own) gets a `k_hit_confirm` one-shot from the
  host. Ping readout in the Timing tab.

**App & front end** (`src/fpsz/app`, `render`, `config`, `serve`, `input`)
- `main.cpp` is the app shell (SDL/ImGui window, input sampling, render loop);
  the three per-role sim thread mains + the dedicated server live in
  `app/session.{hpp,cpp}` (SDL-free).
- **Config as data, single source of truth** (`config/GameConfig`): every field
  is declared once in a descriptor table (`config/game_config_fields.hpp`: key,
  `ConfigSection`, kind, constraints, member pointer). `parseGameConfig`/
  `serializeGameConfig` and a generated JSON schema (`configSchemaJson()`, served
  at `GET /schema`) all derive from that one table — adding a field is a
  one-place edit. Bad values warn-and-default, never block launch.
- **Per-domain named configs** (`config/game_config.*`, `configs/` dir): the
  config is split across six domains — `graphics`, `input`, `player`, `server`,
  `hud`, `loadouts` (one per `ConfigSection`) — each a `<name>.<domain>.cfg`
  text file. The config directory resolves `--config-dir` > `FPSZ_CONFIG_DIR` >
  `configs/`; a `default.<domain>.cfg` per domain is checked in (`hud`/
  `loadouts` are placeholders). `active.cfg` selects which named config each
  domain loads (absent/partial = `default`); `--config-set <name>` overrides all
  six at once. A legacy single `fpsz.cfg` auto-migrates on first run (split six
  ways + backup kept). A stray cross-domain key inside a domain file is a hard
  error, not warn-and-default. `main.cpp` assembles the six into one merged
  `GameConfig` via `loadGameConfigFromDomains` — its in-memory shape is
  unchanged.
- **Browser panel** (`serve/ConfigServer`, `--configure`): loopback-only HTTP
  server, tabbed UI whose controls **render from `GET /schema`** (typed inputs:
  number w/ min-max, color picker, enum select, in-browser key capture) rather
  than a hardcoded field list; per-domain load/save/selector via `GET /configs`,
  `GET`/`POST /configs/<domain>/<name>`, `POST /configs/active` (`GET`/`POST
  /config` remain as a merged-view convenience). It is a **launcher** — each
  start action spawns an independent game/server child (`posix_spawn` of this
  binary with flags) and keeps serving, so one window can run a server and join
  it repeatedly.
- **In-game config menu** (`app/config_menu.*`, `bind_open_menu`, default
  Escape): a **schema-driven ImGui** modal — the native counterpart of the
  browser panel, walking the same `fieldDescriptors()` table in-process (int/
  double→`DragInt`/`DragFloat` with click-to-type and descriptor min/max clamp,
  color→ColorEdit3, enum→combo, string→InputText, keybind→two-slot capture
  reading raw `SDL_Scancode`), grouped by domain with per-domain load/save-as
  (save-as defaults to the selected config's name) + a global Save. While open
  it releases mouselook capture (both 2D and the 3D mouselook/fly-camera
  consumers) and freezes ego input (the sim keeps running). **Live-apply**:
  `input` rebinds re-resolve via the startup `binding_resolve` path; **mouse
  look sensitivity** (`mouse_dpi` + `mouse_cm_per_360`, converted by the pure
  `app/mouse_sensitivity.hpp` `mouseRadiansPerPixel`) is read off `config` at
  the mouselook site every frame, so a slider drag retunes the look mid-turn;
  and player
  **identity** (name / `player_color` / `effect_color`) republishes to the
  running session — local, host and client — via an `IdentityRequest`
  (`app/session.*`, same request-id pattern as respawn/constraint), so the
  roster/nameplate/capsule colors update without a restart.
  `master_volume_percent` (whole percent, 0-100) also applies live despite
  sitting in the otherwise launch-only `graphics`
  domain: the render loop republishes it to the sound thread's
  `SnapshotBuffer<float>` on change (`audio/sound_player.*`), so the menu
  annotates that one field "(live)" inside the section's "restart to apply"
  header. The rest of launch-only `graphics`/`server` (window/backend/net) are
  marked "restart to apply" at domain granularity. Works under both render
  backends. (Feel is playtest-pending — see ISSUES.md.)
- **Dedicated server** (`--serve`): headless, no window, no local ego — bots +
  one joiner slot over UDP. First step of the client/server split.

## Known non-obvious constraints

- A **clamped** networked session (`server_clamp = y0`) uses one fixed shared
  slice at y=0 (the 2D reduction of a 3D plane). An **unclamped** session (the
  default) lets each client's view pick its heading; a side/2D client on an
  unclamped server keeps its local slice-direction heading but has no hard
  plane clamp (an explosion can push it off-plane and nothing snaps it back).
- `max_players` is carried in server info but **not yet enforced** — the host
  serves a **single joiner** today.
- The **WebSocket transport has no app consumer yet** (no browser JS client);
  it is proven by tests and ready for one.
- **mp-units**: authoritative state (positions/velocities/time/mass/durations)
  is fully typed. The physics dimension sub-island (`volume.hpp` `Capsule`/
  `Sphere`, suit/projectile radii and heights, explosion blast/proximity radii)
  and `world/map_data`'s interface (`sampleGround`, `GroundSample::height_mm`)
  are typed `MilliMeterF64` (`core/units.hpp`, + `milliMetersF64`/
  `toMillimetersF64` boundary helpers). Explosion impulse (`peak_impulse`) is
  typed `MomentumF64` (kg·mm/s) — dividing by a suit's `KilogramF64` mass
  yields a velocity delta that mp-units validates dimensionally.
  Render/app/wire stay untyped by design, crossing via those helpers; the
  `.fpsmap` stored format is unaffected. See
  `docs/ANALYSIS-mpunits-expansion.md` for the scoping rationale and what's
  deliberately NOT typed (render, wire structs, damage/hitpoints).
- `WorldState::constraint` is **not serialized** — deserialized snapshots
  default to clamped, so both the local predicted-client path and a networked
  joiner re-apply the session clamp after every `applySnapshot` via
  `GameClient::setConstraintOverride` (fed from `k_session_info` on the wire).
