# Status

Cold-start handover: read after `docs/MAP.md`. Current state only, kept to what an agent needs before touching an area: what exists, where it lives, the invariants that bite.
Detail lives elsewhere: packages and dependency rules in MAP; behaviour, numbers and tuning in the named headers' Doxygen and the tables they point to; keys in `docs/KEYS.md`; what a human still has to confirm in `docs/PLAYTEST.md`; open defects in `docs/issues/`.
When behaviour changes, rewrite the affected bullet in place; a new number goes into its header, not here.

## Build, run, test

- Toolchain: C++20, Bazel bzlmod (`.bazelversion`, Bazelisk), clang-21 pinned in `.bazelrc` (clang-22 has an open mp-units regression); other machines run `tools/toolchain/select-compiler.sh`. `-ffp-contract=off` is a determinism requirement; never drop it. On Linux external repositories' include paths are `-isystem` (`--features=external_include_paths`), so their headers raise no warnings.
- Windows: clang-cl via execution platform `//:x64_windows_clang` + `--extra_toolchains` (not `--compiler`); the Windows arms (`platform/*_windows.cpp`, `//dist:unbound_windows_zip`) are unproven. `kernel_identity_test` and `//maps/tools:ter_to_source_test` are Linux-only.
- Hermetic deps in `MODULE.bazel`; SDL3 is CMake-built (`rules_foreign_cc`, X11 + ALSA only; `//third_party/sdl3:sdl3` is a `select` with no default arm). Docker dev image in `tools/docker/`.
- Shaders: checked-in SPIR-V beside the GLSL in `src/unbound/render/shaders/`; the build never runs `glslc`: after a shader edit run `tools/shaders/recompile.sh` and commit the `.spv` (`--check` names stale ones).
- Binaries: `//src/unbound/app:main` (client; flags in `app/cli_args.hpp`) and `:server_main` (headless, links no SDL/ImGui); both run `runDedicatedServer`. `unbound.portable` beside the exe makes a bare start open the browser panel.
- Maps are build products: `maps/<name>_source/` -> `map_compile` -> `.fpsmap`; `//maps:all_fpsmaps` is a data dep of both binaries and `scene_viewer`. Runtime paths: `platform::resolveRuntimePath`; config dir `--config-dir` > `UNBOUND_CONFIG_DIR` > `configs`.
- Tests: `tools/run_tests.sh` = `bazel test //...`, then `//:smoke` only if that passed. Merge gates in CLAUDE.md. A `guidance/deviation-*.md` must pin a CSV row in the info page's format, else `serve:info_page` fails.
- `.bazelignore` excludes `.claude` (worktree symlinks); `layering_check` is off (`fmt` via mp-units).

## Current versions

- Snapshot format `k_snapshot_format_version` = 75 (`sync/serialization.hpp`). Bump on a layout or decode-range change; old files and peers fail.
- Kernel identity `k_kernel_identity_hash` = `0x3f8d16a57bd03d60` (`physics/kernel_identity_test.cc`). Changes only with sim behaviour or snapshot layout.
- Replay `k_replay_format_version` = 5 (`replay/replay_format.hpp`); the header stores the snapshot version, so a snapshot bump invalidates recordings.
- `.fpsmap`: unversioned dev format; rebake all on change. Wire: no protocol version.
- Config: `default.<domain>.cfg` lists every descriptor key (pinned by `config/default_config_files_test`); a new field is one descriptor edit plus the default file.

## Features by area

### Simulation core and determinism
- `stepWorld(WorldState, WorldInput, map) -> WorldState` is pure, fixed point (int mm, mm/s), affine `TickPoint` at 100 Hz; ego, bots and joiners share it. `replay_test` pins two-run determinism.
- State is pure data (`//unbound/state`); entities are `{spawn, live}` (projectiles add step-local `scratch`); `spawn` changes only by a server action between steps. Presentation is neither state nor wire: `stepWorld` emits `PresentationSample`s; a joined client derives remote presentation from snapshots (`GameClient::presentation`).
- `WorldStepEvents` (`state/events.hpp`) is the deterministic side channel (damage, deaths, fire, explosions, deployables); not in snapshots; null on client and replay paths.
- Re-applied after every `applySnapshot`, never serialized: `rules.constraint` (from `k_session_info`), `phase` and `rules.friendly_fire` (from `k_sim_rules`). Transient: `ProjectileScratch`, the tick's impact hitpoints, `prev_face`.
- The world is a solid volume (`world/volume_sample.hpp`): layers by parity, then regions in order; regions are the only vertical faces. Structures are the shapes in `world/` (box, wedge, pipe, bend, frustum, sphere); deployables are solids. Play bounds (`world/play_bounds.hpp`) clamp suits, not projectiles.
- Damage is momentum-based (`game/damage.hpp`; direct hits `game/direct_hit.hpp`; armor reduction per damage instance `game/armor_hit.hpp`), shield first for weapons, armor only for landing, crash and surface damage; surface contacts go through `resolveLandingVelocity` and `physics/impact_damage.hpp`. A projectile's identity is its `weapon`; body, behaviour and payload derive from that weapon's rows.
- Weapon budget: `game/weapon_rating.hpp` (dps by size, with exemptions); `game/weapon_ttk.hpp` is the readout behind the info page, card, signs and browser (`shownDps`).
- Gotchas: `normalized()` integer-divides integer reps; `scene_runner`'s `agentCapsuleCentre` mirrors `grapple_step.cpp`; `physics/projectile.hpp` repeats `projectile_properties.hpp` constants.

### Movement
- Input is commands: `PlayerInputState` and `PlayerControls` (`state/controls.hpp`); edges and the dash window live in `input/keymap.hpp` `KeyMapper`, not in `step()`.
- Jet with ground effect, dash, jump, air drag and overcharge: rules and numbers in the physics headers and the suit rows (MAP). A fresh jet press needs a minimum of energy; a running burn drains to 0. An overcharge that cancels a committed throw mid-swing refunds the item and clears the arm cooldown (`armThrowRefunded`); a round's direct-hit gates use its own `owner_team`, not the firer's current team.
- Ski field (`physics/ski_field.hpp`): hover over the nearest surface, edge modes by held keys. Wall lock on steep faces: the side keys steer the line up or down the face; structure and region locks need board clearance.
- Grapple (physics `grapple*`, kinematics `rope`): hook, elastic band, rope wrapping edges; damaging rounds and blasts cut it.
- Flag carry adds the flag's mass share to the carrier's velocity change. Spawn hold pins a fresh body (`spawn_hold_remaining_ns`) until release.

### Suits and loadouts
- Light, medium and heavy rows in `common/suit`; suit caps per team in `game/suit_cap.hpp`.
- `game/loadout.hpp`: weapon positions by suit, melee, arm; `weaponFitsLoadout` is the one filter, `carrierClass` picks the carrier, side arms ride the side-arm carrier only. Loadout config keys `loadout_N_*` (N = 1..9); screen on L.
- Arm items (`ArmItem`): grenade, protector turret (heavy), marker turret, arm weapon, grapple, flag; `armCanHandleFlag` decides who can carry a flag. The grenade pouch carries over death.

### Weapons, projectiles, deployables
- Definitions and tables in `common/weapon` (MAP); fired grenades fly as `k_launcher_grenade` with kinetic payloads. Spin-up, magazines (`stepMagazine`), wrist crossbows (side arms are 23 cm long, the crossbow's half-limbs 88 mm, capped by the light suit's first-person view ray, `look_pitch_view_test`), melee (`resolveMeleeHits`), shock lance, speed lance (hold to deploy; `kinematics/speed_lance.hpp`, drawn by `animation/speed_lance_pose.hpp` in 3D and 2D; while out both hands hold it, the guns at their rests and no reload or laser arm; rigid to the view at every pitch, so a steep downward look runs it through the own left leg) and boom blaster (`shockwave.hpp`): behaviour in their headers.
- Round behaviour by kind: impact rounds end on first contact, bouncy ones bounce then explode, sticky ones stick or attach and count down; rounds leave the map edge and fade, the flag stays in. Rubber payload: a timed bounce patch on the wire.
- A flying (thrown or launched) flag is caught by an enemy who touches it and intercepted home by its own team (`resolveFlagTouches`, origin k_air); its launcher cannot take it for `k_flag_owner_catch_grace_ns` (250 ms).
- Flag events carry their origin (`FlagEventOrigin` in `state/events.hpp`: stand, ground, air, timer); only a timer return means no agent, so agent 0 (the ego) grabbing, dropping, throwing or returning is announced and credited. `stepMatch` maps the origin into the `detail` byte of k_flag_taken and k_flag_returned (`game/match_event.hpp`); the event log and the flag announcement word it as grabbed, picked up or caught, and returned, intercepted or a nameless timed return (`ui/event_log.hpp`, `ui/flag_announcement.hpp`).
- Forced flag drops (`DamageEvent::flag_drop`, `applyForcedFlagDrops` right after projectile collisions); never on self-hit, spawn-held or suppressed targets.
- Wrist laser and laser ballistic aim (`kinematics/wrist_laser.hpp`, `physics/ballistic_aim.hpp`): a warm-up gates both; `castLaserRay` serves sim and preview, and the preview's `castMarkerLaser` pulls a terrain or structure hit back to the surface (within 10 mm). In 3D a wrist laser that hits something ends in a dot of its colour about 6 px across at any distance (`addLaserHitDot`); open sky and turret beams draw none. Off while the left hand is busy (`kinematics/left_hand.hpp` `leftHandBusy`: speed lance out, melee swing, slot draw, pistol magazine change or shotgun break), for every carrier including the large carrier's always-on laser; the warm-up restarts once the hand is free.
- Deployables (`DeployableState`): boxes, mines, protector, marker; placement through `deployPlacement`/`placementBlocked` (blocked = nothing placed, refunded). Mines are team 0. Flag: `physics/flag*.hpp`, `resolveFlagTouches` (capture > grab > return). A flag that comes to rest keeps the normal of the surface it landed on (`FlagLive::plant_normal`, on the wire; the drawn flag stays upright). A planted flag takes half the flying flag's push share (`k_planted_flag_impulse_scale` against `k_flag_impulse_scale`, `game/flag.hpp`), sums the tick's blasts (aimed at the cloth's centre, its centre of mass) and shockwave pushes, and launches with the whole sum when it points more than `k_flag_unearth_min_elevation` above its plant surface (`plantedFlagLaunchVelocity`); no threshold.

### Arms, animation, rig
- `//unbound/modelling` holds integer-mm geometry: core body for no-clip promises, drawn body, envelope for clearance rules. Sim-visible geometry lives here and changes the kernel hash; presentation poses must not.
- One `WeaponAim` (`kinematics/weapon_pose.hpp`) serves sim and both renderers; guns are held by the per-suit hold table (`suit/hold_table.hpp`), rounds leave `heldGunMuzzleAnchor`'s muzzle, throws leave `throwOrigin`. The look rig poses head and body from view pitch.
- Pose rules in `//src/unbound/animation` (utility arm, tube arms, hands, side-arm snap, thrusters, pack wings), 3D only. Relation tests (reach, clearance, grip) bind every later geometry change, several with thin margins: run them before re-tuning a body number.

### Game modes, match flow (`rules`, `game/game_mode.hpp`)
- `ModeRules` presets by `game_mode`: roam, tdm, ctf, duel, slice_wars; the shipped and compiled default is the duel on `drop` with no bots; server keys in the config schema, 0 keeps the preset.
- `MatchState` stepped by `rules/match.hpp`; no phase in `WorldState`; warmup -> live -> intermission. Ready per warmup (`SetReady`, `ForceReady`, `readyTally`, `readyPassed` in `rules/match.hpp`, wrapped by `GameServer`): a team passes when more than half of its ladder humans are ready, teams counted separately, bots and spectators never count; entering warmup, leaving the ladder or spectating clears it. Players set it with `/ready` (toggle) and `/force ready` (passes the warmup whoever is ready); `GameHost` broadcasts each change with the per-team tally. Warmup lasts at least `warmup_s`; with counting humans present it then waits for ready (no clock: `phase_ends_ns` 0), runs a `k_ready_countdown_s` (3 s) countdown announced as `k_countdown` 3, 2, 1 banners, and goes live ("GO" in continuous modes, the round banner in round-based ones). Without counting humans (local play, bots only) warmup ends on its clock as before. Joiners get the new phase with the next periodic match-state send (ISSUE 26-11-03-15). Teamless `k_kills` (arena) ends when one agent's tally (`MatchState::agent_kills`, `killLimitWinner`) reaches `score_limit`, and that agent, the ego included, is the named winner; a shared top tally at the limit ends it too and names the damage-weighted top scorer (sudden death decided, ISSUE 26-11-03-20). Teamless `k_lives` never ends the match. Going live from warmup emits `ResetFlags` in every mode: flags go home and every carrier gets its own arm item back (pouch refilled after). Scoring kinds, lives, CTF overtime (`rules/overtime.hpp`), duel ladder and slice wars (`rules/slice_wars.hpp`, map contract `sliceWarsLayoutError`) live in `rules/`.
- Teams: `team_id` 0 is MERC (the FFA team); `assignTeam`/`assignSpectator` are the only ways to change team; `damageLands` is the single friendly-fire rule.
- Match end, summary and stats: `rules/match_stats.hpp`, `rules/awards.hpp`, `shell/match_summary`. Highlights include each player's longest completed flag pass (throw to an air catch by the thrower or a teammate, as hang time); it is on the wire, and the CTF summary names the longest one as the "Longest pass" award (seconds and tenths, truncated). Scores (`world/score_rules.hpp`) are computed by host or local, never by clients.
- Tutorial (`tutorial/`, generated map): `tutorial::k_steps` is the course; capturing CORE's flag home ends it and sets `tutorial_completed`.

### Netcode and prediction (`net`, `sync`, `client`)
- Server-authoritative; inputs are tick-tagged and applied at exactly that tick, so correct prediction reconciles bit-identically. Discrete actions are client-authored and accepted late within a window with back-dating, else rejected; snapshots carry the highest action seq.
- Snapshots: lean (agents only) and full on a 20 Hz cadence, every fourth full; a joiner's first one is a raw full. Every later one is a `k_delta_snapshot` (a keyed record delta, `sync/record_delta`, against the records of the newest tick that joiner acked) when that tick is still in the host's one shared ring of the last 64 cadence snapshots and the delta datagram is shorter, else a raw `k_snapshot`. An ack counts only for a tick that joiner was sent; `changeMap` clears the ring and every joiner's acks. Every network snapshot is per viewer (`k_per_viewer`): the joiner's own agent in owner form, every other agent (the listen host's included) in public form without `prev_position`, the jet and ski-lock drains and `aim_target` (a remote's aim target is not sent; the client fills `prev_position = position`, drains 0, no aim target); the ring holds one public full and lean set per tick plus one owner record per joined agent, and a delta's base is the acked snapshot as that joiner received it. Network snapshots also carry `k_expiry_ticks`: the listed running countdowns (agent, deployable, flag) travel as the tick they expire on (0 when idle; non-current slots' cooldown and reload at half rate), so a running countdown costs nothing in a delta. Clients decode both kinds through `net/snapshot_baselines` and remember and ack every snapshot they apply. Bandwidth (stress harness, 32 clients, 15 s, `drop`): about 50 KB/s server out per client. Full is tested by bits (`(sections & k_full) == k_full`), never by mask equality. Loadouts travel in `k_agent_loadouts`, not snapshots.
- One reliable stream per joiner (`net/reliable_stream`) for everything that must survive loss; snapshots and inputs are fire-and-forget. Encode/decode helpers own their `MessageType` byte; never strip or prepend tags by hand.
- Remote rounds are re-simulated from fire events (`RemoteProjectileReconstructor`); `RemoteExplosionFeed` is the sole source of remote explosions. Game events (`net/game_events`) are varints of only the fields each kind carries (tick as a zigzag difference to the previous event, projectile id folded with its owner); at most 92 bytes each, 12 per datagram, typically 12 to 24.
- `Channel` is peer-addressed (`UdpChannel`, `WebSocketChannel`, `LoopbackLink`); `UdpChannel` is Hello-gated with a cookie challenge and fragments above 1200 bytes. Out-of-band queries (`sendQuery`, the browser panel's server info, overview and terrain) carry the same address-bound token: an unknown sender gets the 9-byte challenge first, so a panel query takes two round trips (ISSUE 26-11-03-21).
- `GameHost` keeps a `Joiner` per client; one client's drop resets only its state; never special-case joiner 0. Only `GameHost::releaseJoiner` calls `removeAgent`; team changes and spectating use `removeBody` (row kept).
- Identity (`AgentIdentity`, `player_uid`) rides `k_player_info`/`k_roster`, never snapshots; unauthenticated.
- Session threads (`app/session.hpp`, replay thread) publish one `SnapshotBuffer<SessionView>`; `LocalPlayerView::world_tick` drives the render clock (a bodiless view's state is default-constructed).

### Server, admission, commands
- `GameServer` is pure: roster, stats, modes, ladder, chat. Spawns go through `selectSpawn` (`spawn_select.hpp`); the client refuses out-of-zone picks with `spawnPickAllowed`.
- Chat commands (`server/chat_commands.hpp`, list in `docs/KEYS.md`): prefix `/`, `\` or `!` plus a letter; every change sits under `/force` (map, mode, restart, bot spawn, `<player> kick|spec|core|deep|merc`), `/map` and `/mode` only list, `/help` prints `k_chat_command_help`. Maps named in `maps/internal_maps.txt` (`world/map_catalog.hpp`: `MapCatalog`, `discoverMapCatalog`) are internal: a server config may start on one, but `/map` and `/force map` see only the listed maps; the unlisted `/dev_test_map [<map>]` reaches every map. `/vote <map> [<mode>]` and `/vote <player> kick|spec|core|deep|merc` run one vote at a time in `GameHost` (rule in `server/vote.hpp`): the caller counts yes, more than half of all humans passes it at once, it fails when yes is out of reach or after 30 s without a ballot, a map change cancels it; the passed proposal runs as the matching `/force` command (a map vote may switch the mode in the same rebuild). Every line is ordinary server chat. They run between ticks, one per line; a map change re-Welcomes joiners bodiless, no reconnect.
- K requests suicide; after a death the sim holds the respawn until a reliable `k_spawn_release`. Local play respawns only the ego, in place (`app/local_respawn.hpp` `respawnLocalEgo`: `selectSpawn`, the spawn gate, `GameServer::resetAgent`); the match, its clock and lives go on, and dead bots stay down as on the host (ISSUE 26-11-03-18). A team at 0 lives in live gets no body, first spawns included (`rules/spawn_gate.hpp`); a switch onto a team with lives is allowed. In a mode with teams nobody gets a body before a team pick: `GameHost` answers a joiner's spawn request without one with "pick a team first" and an id-less Welcome; the host starts bodiless at the session (`spectateLocal`).

### Replay, spectating, kill-cam
- Recording and playback in `replay/` (`ReplayReader`, `interpolateWorld`, `PlaybackClock`); files under `replays/`. Live spooling keeps the match in memory for watchers.
- Spectator cameras: `ui/spectator_camera.hpp`; debug spectate (F5, 3D): `shell/debug_spectate.hpp`. Kill-cam: `app/killcam.hpp`, `local_death.hpp`.

### Rendering 2D
- Every suit draws as a capsule; no body parts, hands, carrier arms or debris. Slice ground: `render/slice_ground.hpp`. The scene viewer cannot shoot 2D.

### Rendering 3D (SDL_GPU)
- Conventions in `render/camera3d.hpp`'s header comment: double math, world mm, RH z-up, depth 0..1, no y-flip. One render pass, scene before the ImGui HUD; glow is a bloom chain the HUD skips.
- `suit_model` = `body` | `capsule` | `mesh` (default mesh); faction looks for mesh suits in `render/faction_style.hpp`; each faction's flag pole and T-bar is one rigid mesh in its material language (`render/flag_mesh.hpp`: MERC faceted hex prisms with edge strips and a ball, CORE a grown tube whose two arms split at the top, DEEP a ringed rod with chevron plates), drawn with the team palette (thruster roots `render/thruster_root`, pack `render/pack_ridge`). Cameras: first person on the posed head (`self_view`; where no wrist is drawn, at none, low and capsule levels, the own wrist beam enters from the screen border along its line, `render/screen_edge_beam.hpp`), third-person ports, spring-arm chase, top-down map select.
- Colour roles: `world/team_palette.hpp` (MERC 0, CORE 1, DEEP 2); only the shell builds `ShellState::palette`, consumers take it `const&`.
- Trails, shield flash and death debris (renderer-only, own worker thread) in `render/`; previews (trajectory, laser, grapple aim) are 3D-only and local (`preview/`, `app:overlays_worker`). While a grapple charges, its aim help draws the hook's predicted flight (sampled every 5th tick) as a thin rope-coloured line to an orb: opaque on a hold, translucent grey on ground, none on a miss; there is no reach shell.

### HUD, menus, UI
- The HUD is data: `hud_element_1..64`, grammar in `render/hud_layout.hpp`; the shipped layout is `configs/default.hud.cfg` (`defaultHudLines()` is only the schema seed); hot-reloaded. `configs/default.hud.cfg` is overlap-free at every logical viewport from 1280x720.
- UI scale: `render/ui_scale.hpp`. Crosshairs: `configs/<name>.crosshair.cfg`, most specific group wins.
- Enemy information (`visibility/knowledge.hpp`, client-local worker) decides what is drawn of enemies; teammates, spectators and replays see all.
- Join funnel (`ui/join_flow.hpp`): team -> loadout -> spawn; `canRequestSpawn` is the one gate; the spawn screen's panel column is `ui/funnel_panels.hpp`.
- Menus: in-game config menu (`app/config_menu.*`, schema-driven; some fields live-apply, the rest restart); voice menu `ui/voice_menu.hpp`. Frame pacing: `render/present_mode.hpp`, `shell/frame_pacing.hpp`.

### Audio
- Own thread, synthesized cues and sampled voice lines, placement, Doppler, voice budget, a mixer that plays any replay speed. Fed by `app/sound_feed.hpp` on every live path. No device = silent.

### Config, front end, server browser
- One descriptor table (`config/game_config_fields.*`) drives parse, serialize, `GET /schema` and both editors; bad values warn and default. `active.cfg` selects per domain; `default` is read-only. Shipped `default.*.cfg` may differ from code defaults.
- Browser panel (`serve/ConfigServer`, `--configure`): loopback-only HTTP; play stays locked until `tutorial_completed`. First start opens a wizard (`serve/first_start`).
- `main.cpp`: the shell steps before the panels; session threads are SDL-free.

### Maps, world, editor, tools
- Maps in `maps/*_source/` (list: `ls maps`); manifest validated by `bakeMap`, inverted by `map_export`. Drawn terrain is clipped along region edges (`render/terrain_mesh.hpp`), cells crossed by a single edge included. A void region that cuts drawn terrain near the surface renders badly (issue 26-10-26-16): avoid it in map data.
- Editor: `./run_map_editor` (`maps/tools/map_editor_server.py`); `maps/tools/map_pack.py` converts `_source/` <-> `.unbmap`; both in `maps/tools/README.md`.
- Scene viewer (`tools/scene_viewer`, testonly; grammar in `scene_script.hpp`): PNGs into `generated/sv/<slug>/`; runs only outside the sandbox and only as a plain command, each call alone (no chain, pipe, redirect or env prefix), exit 2 bad argument, 3 no GPU. Pitfalls: shot times off the 10 ms tick are dropped silently (count the PNGs); `--camera free` is body-relative without `--camera-frame world`; `--hud default` is the schema seed, use `--hud configs/default.hud.cfg`; `--map flat` is a 400 m floor with invisible edge walls; orbit cameras centre on the torso; the chaingun needs its spin-up before a shot; `--menu loadout` needs a throwaway `UNBOUND_CONFIG_DIR` for non-default rows. It cannot show 2D, a tutorial phase, chat, the browser panel or match banners. `scene_runner`/`scene_trace` run inside the sandbox and write a per-tick trace.
- Profiling (`//unbound/profile`, threads in MAP, F3, `--profile-out DIR`) and bench (`tools/bench`, sandbox-runnable, `compare.py A B`); a bench beside another build measures the build.

## Non-obvious constraints

- Every decoded wire coordinate and velocity is range-checked (`sync/serialization.hpp`) and throws beyond it.
- Anything the sim reads must be serialized or re-applied after `applySnapshot`; `constraint`, `phase`, `friendly_fire` are the unserialized ones.
- A serialized-field change bumps the snapshot version, rewrites the kernel hash and invalidates replays: do all three together.
- Lean snapshots carry no projectile/explosion sections: empty means absent. Anything that must survive loss goes through the reliable stream.
- Bodiless is two states (owed funnel vs asked-to-watch); gating funnel keys on `app_mode == k_playing` alone strands watchers. Nothing spawns before a team is chosen.
- Determinism: no wall clock in the sim, no unordered-container iteration in the kernel, hash pinned for Linux clang only; replays are one-binary deterministic.
- A tick may not depenetrate a body further than its own motion plus one body height: fix the face selection, not a clamp.
- Render is untyped (no mp-units) and crosses via `common/units.hpp`/`vec3.hpp`; authoritative state is typed; wire structs and damage/hitpoints are deliberately untyped.
