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
  height/normal layers + a flat structure list + a flat region list (below).
  Layer heights are **total everywhere** — no reserved sentinel value, so a
  layer authored down to height 0 is an ordinary surface. `MapLayer` also
  carries an optional per-cell `kinds` array (`{k_surface, k_hole}`, empty ==
  all surface) for a hole authored directly on that layer rather than carved
  by a region; `normals_xyz_m` always means the surface normal, never a wall.
  Change the layout freely and regenerate the checked-in assets.
- **Map authoring** (`world/map_compile` + `world/map_export`, build-time
  tools): a JSON manifest + one 16-bit grayscale PNG per layer bake into
  `.fpsmap` via `saveMap` — integer-mm affine height decode (pixel value 0
  carries no special meaning), central-difference normals, an optional
  per-layer 8-bit kind-mask PNG (mask value 1 = hole; a slab's ceiling/ground
  pair must carry identical masks), a `regions` array (below), compile-time
  mirroring (shared-seam terrain + structure/region reflection, `"mirror":
  false` opt-out per structure/region) and `ground_relative` placement.
  `ManifestSpec::placements`/`region_placements` must each be exactly as long
  as `structures`/`regions` — `bakeMap` fails loudly on a mismatch rather than
  faulting or silently defaulting. `map_export` is the inverse (any `.fpsmap`
  → PNG + manifest source; a layer with any hole also exports its kind-mask
  PNG). The game/server load `.fpsmap` unchanged; the tools' stb_image /
  nlohmann-json deps are visibility-restricted and never enter the sim graph.
- **Regions are the only vertical faces; walls are never map data.**
  `world/region.hpp` (`Region`, a flat POD, leaf header per GUIDELINES) names
  a plan-view shape (`k_circle` | `k_polygon` | `k_wall`, the last a thick
  line segment — flat sides + round caps), a sign (`k_void` carves solid away,
  `k_solid` fills a gap in) and a vertical extent (`k_layer_gap` follows both
  faces of the slab between `base_layer` and the next; `k_layer_offset` is
  `base_layer`'s own surface height + `[z_min_mm, z_max_mm]`; `k_z_span` is
  absolute world z). `GameMap::regions` + a shared `region_points` pool
  (polygon vertices) plus a bake-time per-cell region index
  (`region_index_offsets`/`region_index_ids`, a conservative AABB-overlap
  superset) are the only place a vertical face lives — every wall, shaft
  lining and divider in the game is one of these, never a per-cell record.
- **The renderer draws the same analytic curve the sim queries.**
  `world/volume_sample.{hpp,cpp}`'s `regionBoundaryLoop` tessellates a
  region's plan-view boundary into a closed loop at a fixed arc length (a
  circle's circumference, a wall shape's two straight sides + round caps, a
  polygon's own authored edges verbatim), each vertex carrying the shape's
  own outward normal and its vertical span resolved AT THAT EXACT POINT, so an
  extruded wall meets the interpolated slab surfaces exactly; `render3d/
  region_wall_mesh.{hpp,cpp}` extrudes that loop into the same `TerrainVertex`
  layout terrain/structure meshes use, flat-shaded, orientation flipped by
  `Region::sign` (a `k_void` shaft's visible face points inward toward its own
  axis, a `k_solid` divider's points outward) with the vertex winding flipped
  to match. Each wall quad vertex uses ITS OWN loop vertex's resolved z (never
  a value shared/flattened across a segment's two endpoints), so a wall over
  undulating terrain follows the floor/ceiling instead of gapping below the
  low end or clipping into rock at the high one. A `k_solid` region's own top
  and/or bottom gets a fan-triangulated cap (from the loop, over its centroid)
  wherever that face is floating rather than coinciding with a real layer
  surface terrain_mesh already draws (a `k_layer_gap` solid needs neither, a
  `k_layer_offset` solid needs a top always, a `k_z_span` solid needs both) --
  valid for any convex footprint (circle, wall/capsule), untested for a
  concave polygon (see ISSUES). `terrain_mesh.cpp`'s `buildTerrainChunks` clips
  a straddling cell against a `k_void`/`k_layer_gap` region's own boundary loop
  (`clipCellAgainstLoop`) rather than drawing it whole or dropping it at cell
  granularity, sharing the wall loop's own vertices so the two meet without a
  seam. A cell the loop crosses more than once no longer falls back to a
  coarse cell-center test that could drop the cell outright: `emitClippedCell`
  halves it into 4 and recurses until a sub-cell clips exactly, and FAILS
  CLOSED (draws the sub-cell unclipped, an overhang) at a fixed recursion
  depth rather than ever silently losing area. **Clipped-cell winding fixed**
  (the actual cause of the post-fix "holes still ragged" playtest report):
  the clipped polygon's kept region is frequently CONCAVE (a crescent when
  the loop's bite is deep), so `clipCellAgainstLoop` now ear-clips it instead
  of fan-triangulating from a fixed vertex/centroid (either can pick a locally
  reflex apex and flip a triangle backward even though the polygon's own net
  area stays positive -- invisible to an area test, but a backface cull sees
  it as a missing triangle); it also now detects whether the loop's own
  bite-side arc lands on the direct or the wraparound side of the two box-edge
  crossings and splices the arc in the matching direction (the loop's own CCW
  order has the WRONG handedness for a hole spliced into an outer polygon,
  and splicing it in unconditionally forward folded the polygon back on
  itself on roughly a third of straddling cells). `terrain_mesh_test.cc` adds
  `ClippedTrianglesWindConsistentlyWithStoredNormals` (every clipped triangle's
  geometric normal must agree with its stored per-vertex normal) and
  `ClippedLayersEmitNoDegenerateTriangles` on `hillyGroundWithRoundShaft`'s
  curved, real-cell-size geometry -- the winding bug reproduced there and
  nowhere on a flat fixture. A related but SEPARATE gap remains open (see
  ISSUES): straddling detection is corner-based, so a hole small enough to
  graze a cell edge without ever containing a lattice corner is invisible to
  the clip entirely. See ISSUES for what's still untouched (polygon regions
  end-to-end, both for clipping and the cap fan) and `regionBoundaryLoop`'s
  own straight-segment sampling granularity.
- **The shipped map is compiled, not generated.** `maps/rolling_hills_source/`
  (a 16-bit PNG + `rolling_hills.json`) is the source of truth; `map_compile`
  bakes it into `maps/rolling_hills_1600x1600.fpsmap`. `gen_rolling_hills` is
  **deprecated / out of the loop** (kept as the reference the source was
  exported from). Numeric convergence generator → compiled: height max 2.0 mm
  (= z_step/2), normals (central-diff vs analytic) mean 0.10° / p99 0.23° /
  max 2.28°. A gameplay playtest is still pending (GPU machine only).
- **`maps/testbed_source/`** (`gen_testbed.py`) compiles to `maps/testbed.fpsmap`:
  a small (41×41, 2 m cells) map built to show every region/renderer feature
  exactly once — a circular void shaft over hilly ground, a solid wall region
  as one vertical cavern side, a half-height solid wall divider, and a
  parity-only converging rim (no region) closing the cavern at the map edge.
  `world/testbed_map_test.cc` is a "baked integration fixture": an in-test
  builder of the identical geometry, checked against the compiled `.fpsmap`
  via `layerSurfaceAt`/`solidIntervals`/`nearestBoundaries` agreement.
- **`maps/cave_source/`** (`gen_cave.py`) compiles to `maps/cave.fpsmap`: a
  larger (101×101, 4 m cells) three-layer mountain — a domed cavern under a
  rock slab, its ceiling curving down to close against the floor at the outer
  rim on layer parity alone (no region, the converging-gap case). Five
  circular void regions (a central skylight + four side shafts) pierce the
  slab as the only exits; a solid wall region stands as one straight vertical
  cavern side, and a solid wall region with a `k_layer_offset` extent stands
  as a half-height divider that sections part of the cavern without reaching
  the ceiling. `world/cave_map_test.cc` is the matching baked integration
  fixture for this map, on the same pattern as the testbed's.
- **The world is solid volume, not faces** (`world/volume_sample.{hpp,cpp}`,
  physics-free leaf). `solidIntervals(map, x, y)` derives a column's sorted,
  disjoint solid z-intervals from **layer parity** — `(-inf, h0]`, `[h1, h2]`,
  … — then applies each overlapping region in stored order (a void subtracts its
  span, a solid adds it) and merges what touches. Support is the top of the
  interval at/below the body, a ceiling is the bottom of the one above, and
  being *inside* an interval means depenetrate. Every bound carries its
  provenance (`FaceId`: layer k | region r) and the face's own baked normal, so
  a region bound that coincides with a tilted layer surface reports that tilt
  rather than a flat cut. `layerSurfaceAt` is the per-layer bilinear sample and
  layer 0 is **bit-identical** to `sampleGround`, pinned by a sweep test a
  transposed-but-equal lerp order fails.
- **Support is footprint-aware, height is centre-sampled.** `bearingFace` runs
  the per-column rule at the disc's centre plus eight points around its radius:
  a face bears the body while ANY sample is resting on or embedded in it, and
  `prev_face` (the face that bore it last tick, a `step()` local, never
  serialized) wins while it still qualifies **and does not sit below the centre
  sample's own pick** — continuity may hold support UP across a rim, never drag
  it DOWN into a column the body has left. (That one-directional rule is the
  playtest fix: over a shaft the only face is the cave floor, and carrying it out
  past the rim on an overhanging ring sample put the ceiling clamp tens of metres
  below a body flying over the mountain top.) The height and normal reported
  are always the **centre** sample of the chosen face, so a capsule keeps its
  support while it overhangs a rim and loses it cleanly the instant the whole
  footprint clears — and on a region-free single layer the rule degenerates to
  exactly `sampleGround`, by construction rather than by special case. A
  `rest_tolerance_mm` band (physics passes `k_ground_epsilon_mm`) absorbs the
  gap between whole-millimetre authoritative z and a continuous face height.
- **Walls are never data — they are derived boundaries.** A region's plan-view
  shape (circle | thick segment | polygon) has an exact boundary curve;
  `nearestBoundaries` returns the closest point on it, the region's z span
  resolved **at that point**, a **signed** distance (positive = depth into the
  solid) and the outward normal. Two-sided by construction, so a solid divider
  blocks from either side — the defect the old one-sided baked wall plane could
  not fix. `sweepBoundaries` solves first contact in closed form: the disc
  touches a shape exactly while its centre's distance to that shape's skeleton
  is in `[half_width - radius, half_width + radius]`, so the crossing is the
  earliest root of a quadratic (endpoint) or a linear solve (side). No
  substepping, exact at any speed, curvature-exact on a round shaft.
- **One contact classification** (`physics/volume_contact.{hpp,cpp}`).
  `classifyVolumeContact` is the sim-side half of the split — `world/` answers
  geometry, physics answers what it means for a body. `step()`'s start- and
  end-of-tick contacts and `stepProjectile`'s ground block all run through it,
  so **slab tops are standable, shafts drop you through, and a round detonates
  on a ceiling** instead of flying through solid rock. Both call sites classify
  at the **start-of-tick z** with the end-of-tick x/y, passing the start
  column's bearing face forward, so a fast fall lands on the slab top it
  crossed and a body carried onto higher ground keeps the surface it walks on.
  `grounded` is "at the top of the bearing interval". A body inside a slab is
  depenetrated along the **least-penetration direction** — out of whichever of
  the interval's two bounds is nearer — which retires the long-standing "cannot
  be classified out of solid geometry" defect without translating a body the
  whole thickness of rock it barely entered. Least penetration governs a solid
  **region**'s volume too: a body dipped into a region's *exposed* top by less
  than its lateral penetration is landing on it, so `boundaryPushOuts` declines
  and the interval clamp lifts it — without that, a landing anywhere but the
  centreline of a region narrower than the body is ejected off the edge, and a
  divider's top is not a walkable surface at all. A top buried under more rock is
  never a landing and keeps resolving laterally.
- **No tick may move a body further vertically than its own motion**, plus one
  body height of depenetration. This is a *property* the tests enforce (the
  fixture flights, the void-exit sweep and the cave's own shaft exits all assert
  it) rather than a clamp in the sim: a resolution that would move a body
  further than that is not a depenetration, it is a fall, and the bug is
  upstream in whichever face was selected.
- **A cavern that converges shut encloses laterally** (`pinchDepth` /
  `clipPinch`). A wedge has no push-out: resolving it along a face normal still
  leaves the tangential slide that carried the body in. So where the void
  between the bearing layer and the one above it closes to less than the body,
  `step()` **and `stepProjectile()`** clip the tick's lateral motion at that
  crossing — closed form on `body_height - gap`, exact at any speed — and cancel
  the motion the body cannot spend. The rule is read against **each body's own
  vertical extent**: a capsule's height, a round's diameter, so a small round
  legitimately reaches columns a player does not fit in and is stopped exactly
  where the void closes to less than *it*. A body that already does not fit is
  **held**, never ejected,
  which is what makes a cavern enclose rather than spit. The depth is read from
  the two layers' own (total) heights rather than the merged intervals, so it
  stays continuous past the column where the faces cross; a single-layer map has
  no layer above the bearing one and provably never enters the path. A void
  bounded by a **region** needs none of this — a region boundary is a vertical
  face the boundary sweep already blocks. A round that nonetheless ends a tick
  with its centre inside the solid set (`insideSolid`) has entered rock no clamp
  can resolve it out of, so `stepProjectile` holds it at its start pose and
  counts a map impact — an exploding kind detonates there rather than being
  lifted onto the bearing face tens of metres above.
- **One face-support classification for structures and region walls.**
  `faceSupportsBody(normal, gap, ski_held, was_attached)` is the single gate —
  attach/detach band, walk cutoff, fresh-grab overhang refusal — and
  `classifyFaceSupport` competes structure primitives against region boundaries
  under it, returning one winner plus which kind it was. A structure bears the
  body when it is the higher surface; a region boundary is vertical, so it only
  ever bears a body no floor already bears. Both kinds are grabbed and refused
  on identical terms (`k_attach_stick_rebound_mm`), which gives shaft walls the
  grab refusal only structures used to have. No new `k_` constants, no wire
  change, and the two latches stay **separate**.
- **`validateLayerOrder()`** rejects at bake time a layer authored below the one
  beneath it (touching is legal — that is how a cavern closes), with a `1e-4 m`
  slack absorbing the float round-trip of two layers decoded from different
  integer-mm affines. Coincidence culling in `terrain_mesh.cpp` drops quads whose
  four corners match the layer below (most of a converging rim's quads, on a
  map that has one).
- **`PlayerState::wall_supported`** is the map-wall attach latch, wire format
  **v4**. Kept apart from `structure_supported` (rather than merged) because each
  latch is the `was_attached` input to its own hysteresis — one shared bool would
  let a wall ride silently widen a nearby structure's detach band. `attach_normal`
  is shared, since only one face is attached per tick. Mutual exclusion is
  structural, not conventional: `classifyFaceSupport` returns a single winner,
  and a region boundary is only admissible when nothing already bears the body
  (`!grounded` at tick start, `!on_ground_out` at tick end).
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
