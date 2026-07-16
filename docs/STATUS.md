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
- Modes: `./play` (local), `--host`, `--connect IP [--port N]`, `--serve`
  (dedicated headless server), `--configure` (browser launcher).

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
  quantized `view_yaw`, W/S forward/back + A/D strafe, omnidirectional ski,
  momentum world-space; pitch never tilts thrust). Input carries quantized
  `view_yaw`/`view_pitch` (`core/angle.hpp`, uint16 turns) + `move_forward/
  back` — wire format v2. Unclamped is replay-tested but not yet reachable
  from gameplay (first-person plan Phase 2 wires it).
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
- **Player stats + scoreboard.** `GameServer::stats()` accumulates per-agent
  kills/deaths/damage dealt/taken/top-speed authoritatively from the event
  stream (keyed by stable id, persist across respawn). The host broadcasts them
  as `k_stats` on the roster cadence; every client renders a **Tab-held
  scoreboard** overlay (stats joined with the roster for names, bots named
  locally). Still not folded into the server-browser summary.

**Sound** (`src/fpsz/audio`)
- Sounds "render" on their own thread (`runSoundThread`, SDL audio), fed a
  `SoundQueue` the session threads push into — the audio counterpart of the
  render loop. Tones are synthesized (no asset files); `synthesize()` is a pure
  kind/origin→ToneSpec map (unit-tested). Events carry an **origin** (your own
  predicted shots sound **local** and instant; others' shots + explosions get a
  **remote** confirmation) and a **`play_at_ns`** target on the shared
  steady_clock.
- A pure, unit-tested **`SoundMixer`** schedules each tone at its `play_at_ns`
  and **mixes** overlapping ones into one stream (a hit and its remote
  confirmation sound at once) — replacing the old concatenate-and-drop-bursts.
- Producers split by authority: the host and local non-networked path push
  straight from the once-per-tick `stepWorld` **event stream** (`events()` /
  `pushEventSounds`, typed `FireEvent`/`ExplosionEvent`); the predicted client /
  local-networked path keeps the idempotent `SoundDiffer` (replay-safe). No
  device ⇒ silent, still playable. Kinds: fire, explosion. Not yet: the
  look-ahead lead (schedule impacts a few ticks early), kill/death sounds.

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

**App & front end** (`src/fpsz/app`, `render`, `config`, `serve`, `input`)
- `main.cpp` is the app shell (SDL/ImGui window, input sampling, render loop);
  the three per-role sim thread mains + the dedicated server live in
  `app/session.{hpp,cpp}` (SDL-free).
- **Config as data** (`config/GameConfig`, `fpsz.cfg` seeded on first run):
  key bindings (2 slots each, keyboard + mouse), resolution, render-fps cap,
  player name/color, map, net port, server name, max players. Bad values
  warn-and-default, never block launch.
- **Browser panel** (`serve/ConfigServer`, `--configure`): loopback-only HTTP
  server, tabbed UI (player / settings / hud placeholder / key bindings with
  in-browser key capture / loadouts placeholder / play with live server query /
  serve). It is a **launcher** — each start action spawns an independent
  game/server child (`posix_spawn` of this binary with flags) and keeps
  serving, so one window can run a server and join it repeatedly.
- **Dedicated server** (`--serve`): headless, no window, no local ego — bots +
  one joiner slot over UDP. First step of the client/server split.

## Known non-obvious constraints

- Networked play currently uses **one fixed shared slice at y=0** (the 2D
  reduction of a 3D plane); per-player slice selection stays in single-player.
- `max_players` is carried in server info but **not yet enforced** — the host
  serves a **single joiner** today.
- The **WebSocket transport has no app consumer yet** (no browser JS client);
  it is proven by tests and ready for one.
- mp-units migration: time/mass/durations are typed; **the Vec3 space-affine
  pass (positions/velocities) is still ahead**.
- `WorldState::constraint` is **not serialized** — deserialized snapshots
  default to clamped. Local play runs the predicted-client path, so any
  live unclamp must be re-applied after `applySnapshot` (see
  PLAN-first-person.md Phase 2 note / Phase 4 landmine).
