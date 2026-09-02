# Module map

One screen per package under `src/unbound/`: what it is for, the headers that
define its public surface, and the dependency direction that is allowed. Read
this before opening code; open STATUS.md only for the section a task points at.
Owner: the orchestrator, updated whenever a module is added, moved or re-cut.

Everything is in namespace `unbound::`. Tests are gtest `*_test.cc` beside the
code they test (77 test targets in total). Shared test support lives in
`src/unbound/testing/`.

## Dependency direction (package level, from `bazel query`, 2026-09-02)

```
core  <- world <- physics(:types | :sim) <- sync <- net <- server
                                   ^          ^      ^
                                   |          |      +-- client
                                   |          +--------- audio
                                   +-------------------- render_api <- render (2D)
                                                                    <- render3d
config <- serve                platform <- net, serve, app
app depends on everything; input <- core, physics
```

- Leaves: `core` (no deps), `world` (core only), `platform` (OS only),
  `config` (world only, for `ModeKind`).
- `physics:types` is data and declarations; `physics:sim` is the kernel. Anything
  that only reads or transports `WorldState`/`PlayerInputState` depends on
  `:types`; only code that *advances* the world (server, client prediction,
  physics tests) depends on `:sim`.
- **Known smell:** `render` and `render3d` depend on `app` (the tuning leaves
  `app:view_tuning`, `app:hud_overlay_tuning`, `app:entity_visual_tuning`,
  `app:suit_render`, and friends), while `app` depends on both renderers. That
  is a package-level cycle and a `housekeep-architecture` backlog item; do not
  add new edges from a renderer into `app`.
- Nothing above `platform/` may `#ifdef` on the OS.

## Packages

### core
Dependency-free value types and helpers. `types.hpp` (Vec2/3 doubles),
`vec3.hpp` (typed vectors), `units.hpp` (every mp-units alias, e.g.
`MilliMeterF64`; add the alias here first), `angle.hpp` (quantized uint16 turns),
`interp.hpp` (sub-tick lerp). Tests: `angle_test`, `interp_test`.

### world
The map and everything derived from it, physics-free. `map_data.hpp`
(`GameMap`, layers, structures, regions, spawn zones, objectives; `.fpsmap` I/O),
`region.hpp` (plan-view shapes, the only vertical faces), `spawn_zone.hpp`,
`structure_primitive.hpp` (box / wedge / pipe), `volume_sample.hpp`
(`solidIntervals`, `nearestBoundaries`, `sweepBoundaries`, `regionBoundaryLoop`),
`game_mode.hpp` and `match_event.hpp` (dependency-free leaves), `chat.hpp`
(data + sanitizer). Build tools `map_compile` / `map_export` bake
`maps/<name>_source/` (JSON + 16-bit PNG) into `maps/<name>.fpsmap`; their
stb/json deps never enter the game graph. Tests include the baked integration
fixtures `testbed_map_test`, `cave_map_test`.

### physics
The deterministic simulation. `:types` headers: `state.hpp` (`PlayerState`,
`PlayerInputState`), `world_state.hpp` (`WorldState`, `WorldInput`),
`physics_world.hpp` (`stepWorld` declaration), `entity.hpp`, `suit.hpp`,
`weapon.hpp`, `projectile_kind.hpp` (data leaf) / `projectile.hpp` (algorithms),
`explosion.hpp`, `events.hpp` (`WorldStepEvents`: damage, deaths, fire),
`movement.hpp`, `movement_constraint.hpp` (clamped slice vs. free heading),
`surface_contact.hpp`, `volume_contact.hpp`, `collision.hpp`, `match_phase.hpp`,
`slot.hpp`, `constants.hpp` / `sim_constants.hpp` (tuning `k_` values).
Invariants: `stepWorld(WorldState, WorldInput, map) -> WorldState` is pure, fixed
point (int mm, mm/s), time is the affine `TickPoint` at 100 Hz. Suits are CRTP,
no vtables. 13 test targets, `replay_test` pins determinism.

### sync
Thread hand-off and serialization. `snapshot_buffer.hpp` (generic, dep-free),
`latched_input_buffer.hpp` (render -> sim input, presses latch until consumed),
`state_history.hpp` (rollback ring), `serialization.hpp` (versioned
little-endian `WorldState`/input encode/decode, bounds- and range-checked),
`byte_delta.hpp` (schema-agnostic delta codec).

### net
Transport and wire protocol. `channel.hpp` (the one deliberate runtime
interface), `loopback_link.hpp` (deterministic lossy in-process link for tests),
`udp_channel.hpp`, `websocket_channel.hpp`, `peer.hpp`, `messages.hpp`
(type-tagged datagrams: hello/welcome, snapshots full/lean, spawn, events, acks,
chat, stats), `reliable_events.hpp` (sender ring + receiver dedup/order),
`reliable_stream.hpp`. Tests include `net_session_test` (server + client
through a real link) and per-transport session tests.

### server
The authoritative headless sim. `game_server.hpp` (`GameServer`: tick, inputs,
roster, stats, modes), `spawn_select.hpp` (`selectSpawn`, `spawnPickAllowed`;
pure, team-aware placement over spawn zones), `game_host.hpp` (`GameHost`:
listen server over the wire protocol, event broadcast, admission). No SDL, no
render deps, by construction.

### client
Prediction and reconciliation, headless. `game_client.hpp` (`GameClient`:
tick-tagged inputs, snapshot apply, replay), `remote_projectile_reconstructor.hpp`
(re-simulates remote rounds from fire events), `remote_explosion_feed.hpp`
(explosions from the reliable event stream).

### config
"Config as data": `game_config.hpp` / `game_config_fields.hpp` (every
`key = value` field for graphics, hud, input, loadouts, player, server),
`config_section.hpp`. Bindings are scancode names resolved at the app edge.
SDL-free. Files live in `configs/` (`default.*.cfg` shared, personal ones local).

### serve
The loopback HTTP config/launcher UI the binary serves (`config_server.hpp`).
Round-trips the same text form as the config files.

### platform
The OS seam: `socket.hpp` (+ `socket_types.hpp` data leaf), `process.hpp`,
`paths.hpp` (`resolveRuntimePath`: exe dir, then cwd, then install prefix). One
implementation per OS chosen by a `select()` with no default arm; POSIX only
today, a Windows arm is additive.

### render_api
The renderer-agnostic contract the session hands to any backend: `renderer.hpp`
(abstract `Renderer`, `FrameScene`, `RenderColor`, `ViewMode`), `view_state.hpp`,
`screenshot.hpp`. SDL-free. Backend selection (`both` / `2d` / `3d`) is a Bazel
flag here.

### render (2D) and render3d (SDL_GPU)
`render/renderer.hpp`, `render/hud.hpp`, `render/visuals.hpp` (the one team and
entity palette). `render3d/camera3d.hpp` (its header comment is the canonical
3D convention: SDL_GPU NDC is y-up on every backend), `camera_arm.hpp`,
`gpu_context.hpp`, mesh builders (`terrain_mesh`, `region_wall_mesh`,
`structure_mesh`, `spawn_zone_mesh`, `primitives`) and their renderers,
`heightfield_pick.hpp`, shaders under `render3d/shaders/` embedded via
`tools/shaders/shader.bzl`. Render code stays untyped (no mp-units); it crosses
through `core/units.hpp` helpers.

### audio
`sound.hpp` (event vocabulary + producer queue, SDL-free), `sound_player.hpp`
(the SDL audio thread). Reads projectile yield data, hence the `physics:sim` dep.

### input
`input_sampler.hpp`: SDL key capture to `PlayerInputState`. The planned
key-mapping module (backlog) will sit between this and physics.

### app
The shell. `session.hpp` (the three per-role thread mains: local / host /
joining client, `LocalPlayerView`, `publishWorld`), `main.cpp` (minimal
orchestration by intent), `cli_args.hpp` (dependency-free argv parsing shared by
both binaries), `launch.hpp` (child-process spawner for the panel), plus many
small pure leaves each with a test: `join_flow`, `join_prompt`, `duel_spawn`,
`spectate`, `sim_input_gate`, `mouselook_pitch`, `mouse_sensitivity`,
`attach_support`, `scoreboard_layout`, `funnel_dialog_layout`, `spawn_marker`,
`projectile_tracer`, `view_cameras`, `suit_render`, `config_menu`,
`screenshot_writer`, and the tuning leaves the renderers read. Binaries:
`//src/unbound/app:main` (client) and `:server_main` (dedicated server, links no
SDL).

### testing
Test-only support: `quantity_matchers.hpp` (`EXPECT_QUANTITY_EQ/NEAR`),
`map_fixtures.hpp` (small in-C++ map builders, one volume property each),
`net_test_util.hpp` (flat map, agent and input factories, world signature).

### tests/stress
`stress_client`, `stress_harness`, `stress_test`: many scripted clients against a
`GameHost` over UDP (`maps/cave_stress`), writes `stress_report.csv`.

## Data outside `src/`

- `maps/`: sources are checked in, `.fpsmap` files are build products
  (`bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/` to run the game).
- `configs/`: `default.*.cfg` are shared; other names are personal and gitignored.
- `csvs/`: the game-design source of truth (human-owned).
- `tools/`: `format_and_tidy.sh` (pre-commit), `gen_compile_commands.py`,
  `shaders/` (GLSL to SPIR-V embedding), `toolchain/` (compiler selection,
  Windows notes). `scripts/`: `dependency-graph.sh` (package graph to SVG),
  `usage_gauge.py` (advisory token spend).
