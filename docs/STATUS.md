# Status

Cold-start handover: read after `docs/MAP.md`. Current state only: what exists, where it lives, the invariants that bite.
This file is the index everyone reads whole (cap 30 KB). The full per-area detail lives in `docs/status/<area>.md`: open only the area you touch, as named under each heading below.
Detail elsewhere: packages and dependency rules in MAP; behaviour, numbers and tuning in the named headers' Doxygen; keys in `docs/KEYS.md`; what a human still has to confirm in `docs/PLAYTEST.md`; open defects in `docs/issues/`.
When behaviour changes, rewrite the affected bullet in place, in the area file and, if the summary here no longer holds, here too; a new number goes into its header, not here.

## Build, run, test

- Toolchain: C++20, Bazel bzlmod (Bazelisk), clang-21 pinned in `.bazelrc`; other machines run `tools/toolchain/select-compiler.sh`. `-ffp-contract=off` is required for determinism. External headers are `-isystem` on Linux (no warnings).
- Windows: clang-cl via execution platform `//:x64_windows_clang` + `--extra_toolchains` (not `--compiler`); the Windows arms are unproven. `kernel_identity_test` and `//maps/tools:ter_to_source_test` are Linux-only.
- Hermetic deps in `MODULE.bazel`; SDL3 is CMake-built (`rules_foreign_cc`; X11, Wayland, ALSA, PulseAudio, PipeWire loaded at run time, -dev headers needed at build; `//third_party/sdl3:sdl3` is a `select` with no default arm).
- Shaders: checked-in SPIR-V beside the GLSL in `src/unbound/render/shaders/`; the build never runs `glslc`: after a shader edit run `tools/shaders/recompile.sh` and commit the `.spv` (`--check` names stale ones).
- Binaries: `//src/unbound/app:main` (client; flags in `app/cli_args.hpp`) and `:server_main` (headless, links no SDL/ImGui); both run `runDedicatedServer`. `unbound.portable` beside the exe makes a bare start open the browser panel.
- Build stamp: `.bazelrc`'s `--workspace_status_command` (`tools/workspace_status.sh`/`.bat`, always exit 0) gives `STABLE_GIT_COMMIT`; `--//src/unbound/app:build_note=<text>` adds a note line; both show on the HUD (`docs/status/presentation.md`).
- Packages: `//dist:unbound_windows_zip`, `//dist:unbound_linux_tar` (SDL beside the client), `//dist:unbound_server_linux_tar` (no SDL); the client packages carry `map_compile`, and four `unbound-maps-raw-*.zip` hold the map sources for the editor in a shipped folder; the client and server packages carry `LICENSE.md` and `THIRD-PARTY-NOTICES.txt` (`//dist/notices:components_test` fails on a linked third-party part without a notice); `tools/package-linux.sh` builds the Linux files in the `tools/docker/` image (glibc 2.43 floor).
- CI (`.github/workflows/`, GitHub-hosted runners): `gate.yml` runs `tools/merge_gate.sh` with smoke in the `tools/docker/` image on every push to `main` and on demand per branch (Bazel disk cache through `actions/cache`); `release.yml` uploads the Linux, server, classic and Windows packages to a draft release. A `.smoke-deferred` file (feature branches only) makes `tools/run_tests.sh` skip smoke unless `UNBOUND_SMOKE=1`; on `main` it fails the run.
- Maps are build products: `maps/<name>_source/` -> `map_compile` -> `.map.ubd` (after a build refresh `./play`'s copies: `cp -f bazel-bin/maps/*.map.ubd maps/`); `//maps:all` is a data dep of both binaries; `//dist` ships `//maps:default` only; classic packs (T1, T2, TA) are separate downloads. Every map bake reruns when the `map_compile` binary changes; it holds only the weapon and suit names of `k_weapons` and `k_suits`, so a tuning edit to those rows rebakes nothing. Classic ports and their converters: `docs/status/maps.md`.
- Config dir `--config-dir` > `UNBOUND_CONFIG_DIR` > `configs`. GPU debug mode is off unless `UNBOUND_GPU_DEBUG` is set to anything but empty or `0` (`render/gpu_debug.hpp`); the scene viewer's `--gpu-debug` sets it.
- Tests: `tools/run_tests.sh` = `tools/shaders/recompile.sh --check` (a stale checked-in `.spv` fails; skipped without `glslc`), `bazel test //...`, then `//:smoke` (wall-time probes and load-dependent tests, tagged `manual`) only if that passed; a plan is checked with `bazel test //...` alone, the full script runs at the end of a series or before a push. Merge gates in CLAUDE.md. A `guidance/deviation-*.md` must pin a CSV row in the info page's format, else `serve:info_page` fails.
- `.bazelignore` excludes `.claude` (worktree symlinks) and the git-ignored scratch trees `generated`, `replays` and `screenshots` (a BUILD file under them never enters `//...`); `layering_check` is off.
- Scene viewer (`tools/scene_viewer`, testonly; grammar in `scene_script.hpp`): runs only outside the sandbox as a lone plain command (no chain, pipe, redirect, env prefix); exit 2 bad argument, 3 no GPU. Flags, pitfalls and what it cannot show: `docs/status/maps.md` "Maps, world, editor, tools".

## Current versions

- Snapshot format `k_snapshot_format_version` = 90 (`sync/serialization.hpp`). Bump on a layout or decode-range change; old files and peers fail.
- Kernel identity `k_kernel_identity_hash` = `0xa27bce140504434c` and `k_ski_lock_identity_hash` = `0xf4e7191e57183c9c` (the second rides a ski lock on a stacked map; `physics/kernel_identity_test.cc`). Changes with sim behaviour, snapshot layout or any snapshot version bump (the version byte is in the hashed header).
- Game version `k_game_version` = 2653B (`unbound/common/game_version.hpp`, the last row of `k_game_versions`; format YYCWA: ISO week-year, ISO week, letter A-Z). Shown on the HUD stamp, the browser panel and info page top bars and the host start-up line; carried in the Hello, the join refusal and the server-info reply; stored in every replay header next to the snapshot version; a replay from another version or snapshot fails to load. Cut only at a series end (`docs/ORCHESTRATION.md`, "Game version cut").
- `.map.ubd`: dev format with a hand-bumped version after the magic (`k_map_format_version`); a stale file fails with the rebake hint; bump it and rebake all on layout change. Wire: the Hello carries the game version; a mismatch is refused (k_version_mismatch).
- Config: `default.<domain>.cfg` lists every descriptor key (pinned by `config/default_config_files_test`); a new field is one descriptor edit plus the default file.

## Features by area

Each heading names its detail file. The bullets here are the map of the area; the file holds the rules, edge cases and open-issue pointers.

### Simulation and movement: `docs/status/simulation.md`
- `stepWorld(WorldState, WorldInput, map) -> WorldState` is pure, fixed point (int mm, mm/s), 100 Hz; ego, bots and joiners share it. State is pure data (`//unbound/state`), entities `{spawn, live}`; presentation is neither state nor wire (`PresentationSample`, `GameClient::presentation`). `WorldStepEvents` (`state/events.hpp`) is the deterministic side channel, not in snapshots.
- The world is a solid volume (`world/volume_sample.hpp`): layers by parity, then regions; structures are the shapes in `world/`; play bounds clamp suits, not projectiles.
- Damage is momentum-based (`game/damage.hpp`, `game/direct_hit.hpp`, `game/contact.hpp`, `game/armor_hit.hpp`); order buckler, shield, armor. Surface, crash and bounce contacts share `resolveContactVelocity`; the ski approach field softens shallow landings.
- Movement: input is commands (`state/controls.hpp`, `input/keymap.hpp`); jet, dash, jump, overcharge in the physics headers and suit rows; step-up (`physics/step_up.hpp`), ski field and wall lock (`physics/ski_field.hpp`), grapple (`grapple*`, `rope`).

### Suits, weapons, flags, deployables: `docs/status/combat.md`
- Suit rows in `common/suit`; caps `game/suit_cap.hpp`; loadouts `game/loadout.hpp` (`weaponFitsLoadout` is the one filter); arm items (grenade, turrets, arm weapon, grapple, flag).
- Weapon definitions in `common/weapon`; each special weapon (sword, baton, speed lance, buckler, boom blaster, wrist laser and ballistic aim) has its behaviour in its own header, listed in the detail file. A free round's contact lies on its flown path (`stepProjectile`).
- Flags: touches (`resolveFlagTouches`: capture > grab > return), thrown and launched flags, forced drops, event origins (`FlagEventOrigin`), planted-flag launches; MERC (team 0) flags exist only while flag scoring counts (`server/flag_presence.hpp`, detail in `docs/status/modes.md`). Deployables via `deployPlacement`/`placementBlocked`.

### Arms, animation, rig: `docs/status/animation.md`
- `//unbound/modelling` is integer-mm geometry; sim-visible geometry changes the kernel hash, presentation poses must not.
- One `WeaponAim` (`kinematics/weapon_pose.hpp`) serves sim and both renderers; per-suit hold table (`suit/hold_table.hpp`); rounds leave `heldGunMuzzleAnchor`, throws `throwOrigin`, both at the tick-start pose.
- Pose rules in `//src/unbound/animation` (3D only): look rig, ground lean, arm and hand follow, thruster slew, flag reach, hand carry, flight tuck. Relation tests bind every geometry change: run them before re-tuning a body number.

### Game modes and match flow: `docs/status/modes.md`
- `ModeRules` presets by `game_mode` (roam, tdm, ctf, duel, shootout, slice_wars; default ctf on `dangerous_crossing_ta`, no bots); `MatchState` stepped by `rules/match.hpp` (warmup -> live -> intermission, ready voting, countdowns); shootout in `rules/shootout.hpp`; ladder, overtime, slice wars in `rules/`.
- Teams: team 0 is MERC; `assignTeam`/`assignSpectator` are the only team changes; `damageLands` is the single friendly-fire rule; mode changes keep teams per `teamKeptAcrossModeChange`.
- Stats, awards, roles and CTF role points (`rules/match_stats.hpp`, `rules/awards.hpp`, `rules/role_points.hpp`, `game/player_role.hpp`); scoreboard SCORE rule. Tutorial in `tutorial/`.

### Netcode, server, replay: `docs/status/network.md`
- Server-authoritative; tick-tagged inputs, late actions back-dated within a window; remotes predicted with their carried controls and no actions; remote rounds rebuilt from fire events (`RemoteProjectileReconstructor`, `RemoteExplosionFeed`).
- Snapshots: one kind at 20 Hz, per viewer, as keyed record-delta parts (`sync/record_delta`, `net/snapshot_intake`); Welcome rules and loadouts on the reliable stream (`net/reliable_stream`); `k_inputs` as delta batches. Launch clearance `physics/launch_clearance.hpp`.
- `Channel` (`UdpChannel` cookie-gated, `LoopbackLink`); `GameHost` keeps a `Joiner` per client, only `releaseJoiner` calls `removeAgent`. Session threads publish one `SnapshotBuffer<SessionView>`.
- `GameServer` is pure (roster, stats, modes, ladder, chat); spawns via `selectSpawn`; chat commands `server/chat_commands.hpp` (verb-first grammar `world/command_grammar.hpp`; host bare, admins `/force`, anyone `/vote`; rule-setting keys as command words stored for the next map or mode change, presets rabbit/ftdm as mode names; votes `server/vote.hpp`; client chat field has history and Tab completion, `ui/chat_history`, `ui/chat_completion`); spot callouts `rules/spotting.hpp`; spawn gating and local respawn.
- Replays in `replay/` (host, joined client and local play record; restart on every same-map world rebuild); spectator cameras `ui/spectator_camera.hpp`; kill-cam `shell/killcam.hpp`.

### Rendering, HUD, UI, audio: `docs/status/presentation.md`
- 2D draws every suit as a capsule. 3D (SDL_GPU): conventions in `render/camera3d.hpp`; frustum culling, instanced entity draws (`render/entity_instances.hpp`), reversed-Z, bloom; sun shadows, scene light from the map's `skybox.sun`, local point lights, jet trails; mesh suits by faction and mesh quality; camera boom and first-person rules.
- NVIDIA near cutoff: A/B branches `ab/depth-*` pushed, awaiting the NVIDIA session.
- Colour roles `world/team_palette.hpp`; only the shell builds `ShellState::palette`.
- HUD is data (`render/hud_layout.hpp`, `configs/default.hud.cfg`); crosshair `render/crosshair_weapon.hpp`; enemy knowledge `visibility/knowledge.hpp`; join funnel `ui/join_flow.hpp`; config menu `app/config_menu.*`; voice menu `ui/voice_menu.hpp`.
- Audio: own thread fed by `session/sound_feed.hpp`; no device = silent.

### Config, front end, server browser: `docs/status/config.md`
- One descriptor table (`config/game_config_fields.*`) drives parse, serialize, `GET /schema` and both editors; `active.cfg` selects per domain, `default` is read-only. Browser panel `serve/ConfigServer` (`--configure`, loopback only), first-start wizard `serve/first_start`.

### Maps, world, editor, tools: `docs/status/maps.md`
- Maps in `maps/*_source/`, baked by `bakeMap` (`map_compile [--refine N]`); refine, terrain paints, layer fades, skybox and sun, callouts, region loops and carving: rules in the detail file.
- Classic ports (T1, T2, TA) exist as original-density stems and refined default postfix maps; converters in `maps/tools/` (README there).
- Editor `./run_map_editor`; scene viewer and its pitfalls; profiling (`//unbound/profile`, F3) and bench (`tools/bench`; a bench beside another build measures the build).

## Non-obvious constraints

- Every decoded wire coordinate and velocity is range-checked (`sync/serialization.hpp`) and throws beyond it.
- Anything the sim reads must be serialized or re-applied after `applySnapshot`; `constraint`, `phase`, `friendly_fire` are the unserialized ones.
- A serialized-field change bumps the snapshot version, rewrites the kernel hash and invalidates replays: do all three together. An agent field also needs a row in `sync/agent_fields.hpp`, a line in `sync/agent_walk.hpp` and a retrained table (`bazel run //tools/entry_tables -- train`); until then its entries are stored whole, correct but several times larger, and `agent_fields_test` fails.
- Snapshots to a joined client carry no explosions and, of agents' rounds, only its own; the rest comes as events. Anything that must survive loss goes through the reliable stream.
- Bodiless is two states (owed funnel vs asked-to-watch); gating funnel keys on `app_mode == k_playing` alone strands watchers. Nothing spawns before a team is chosen.
- Determinism: no wall clock in the sim, no unordered-container iteration in the kernel, hash pinned for Linux clang only; replays are one-binary deterministic.
- A tick may not depenetrate a body further than its own motion plus one body height: fix the face selection, not a clamp.
- Render is untyped (no mp-units) and crosses via `common/units.hpp`/`vec3.hpp`; authoritative state is typed; wire structs and damage/hitpoints are deliberately untyped.
- Gotchas: `normalized()` integer-divides integer reps; `scene_runner`'s `agentCapsuleCentre` mirrors `grapple_step.cpp`; `physics/projectile.hpp` repeats `projectile_properties.hpp` constants.
