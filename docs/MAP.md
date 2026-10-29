# Module map

One section per package: what it is for, the headers that define its public
surface (one-line gist each; the Doxygen in the header is the detail), and the
dependency direction that is allowed. Read this before opening code. Feature
detail lives in STATUS.md, not here. The orchestrator updates this file
whenever a module is added, moved or re-cut.

Everything is in namespace `unbound::`. Tests are gtest `*_test.cc` beside the
code they test; shared test support lives in `src/unbound/testing/`.

## Dependency direction (package level, from `scripts/dependency-graph.sh`)

```
structure <- world <- physics(:types | :sim) <- sync <- net <- server
                                   ^                         ^
                                   +-- preview, app          +-- client
state <- kinematics <- physics     (state -> common, game; kinematics -> state, modelling, common, game, structure)
state, kinematics <- render:api <- render:backend_2d, render:backend_3d
                  <- ui, audio, animation, overview         (never physics: check_structural_deps.sh assertion 11)
                     ui <- render:api (+ render:camera3d, see below)
config <- serve                platform <- net, serve, app
visibility -> world, kinematics, state, game;  <- app, tools/scene_viewer only
rules <- server, shell (spawn_select only), tutorial, app, tests/stress, tools/scene_viewer, tools/course_dims (spawn_state)   (rules -> state, game, kinematics, world)
tutorial <- app only   (tutorial -> game, kinematics, rules, server, shell, state, sync, ui, world; never physics, render, net or app)
shell <- app, tools/scene_viewer      (no SDL, no ImGui: assertion 14)
input:keymap <- common, state, common:suit      app depends on everything
game (//unbound/game) <- physics, overview, visibility, client, net, input, serve, sync, testing, render:(api, backend_2d,
                          hud, hud_bar_values, shield_regen, suit_render, entity_effects, melee_trail, weapon_pips,
                          backend_3d),
                          tools/scene_viewer, tools/info_stats, server, ui, app
common (//unbound/common) <- game, structure users, world, physics, audio, net, overview, ui, client,
                              render:* (api, backend_2d, backend_3d, hud, hud_bar_values,
                              hud_layout, hud_overlays_3d, melee_trail, minimap_layout, suit_render, view_cameras,
                              visuals), input, serve, server, sync, testing, tools/scene_viewer, tools/info_stats
modelling (//unbound/modelling) <- physics, animation, render:(entity_effects, entity_visual_tuning)  (modelling -> common only)
state (//unbound/state) <- kinematics, physics, sync, net, client, server, replay, preview, input, overview, render:*, ui, audio, animation, app, testing, tools/scene_viewer
structure (//unbound/structure) <- kinematics, world, physics, overview, render:(backend_2d, hud, structure_mesh), tools/scene_viewer
kinematics (//unbound/kinematics) <- physics, sync, client, server, preview, overview, render:*, ui, audio, animation, app, tools/scene_viewer, tools/info_stats
profile (//unbound/profile, std only: assertion 16) <- render:(api, hud, profile_rows, backend_3d, gpu_context), shell, app, tools/bench
                          (no sim-side library or binary reaches it: assertion 15)
```

- No `//unbound` target depends on anything in `//src` (assertion 13).
- Leaves: `common` (`//unbound/common`: pure types and definitions, no
  out-edge to `src/`; `check_structural_deps.sh` assertion 6), `game`
  (`//unbound/game`: common only; assertion 7), `modelling`
  (`//unbound/modelling`: common only; assertion 8), `structure`
  (`//unbound/structure`: nothing; assertion 12), `world` (structure, common), `platform` (OS only), `config` (world for `ModeKind`; its `:loadout_config` also game and common).
- `//unbound/<path>:<t>` shows in the graph as package `<path>`; a name that
  collides with a `//src/unbound` package makes the script exit 2. The query
  keeps every direct edge among cc targets, but not exec/tool deps (shader
  embedding, `map_compile`).
- Anything that only reads or transports `WorldState`/`PlayerInputState`
  depends on `//unbound/state` (and `//unbound/kinematics` for shared pure
  functions); `physics:types` holds the sim declarations and `physics:sim` the
  kernel, for code that advances the world (server, client prediction, app,
  preview, physics tests).
- **The graph is checked.** `scripts/dependency-graph.sh --check` (a wrapper
  over `scripts/depgraph.py`, unit-tested in `scripts/depgraph_test.py`) fails
  on any package cycle, any edge not allowed by `scripts/dependency_rules.txt`,
  and on `world` reaching stb. It then runs `scripts/check_structural_deps.sh`
  (raw `bazel query` assertions a package-level rules file cannot express) and
  `scripts/unused_deps.py --check` (allowlist `scripts/unused_deps_allow.txt`,
  tests in `scripts/unused_deps_test.py`). Run it before a merge; tighten the
  rules file when an edge is removed, never loosen it silently. The current
  diagram is `docs/graphs/packages.{dot,svg}`; regenerate with
  `scripts/dependency-graph.sh --out docs/graphs` (uses `dot` when installed).
- `tools/run_tests.sh` is the test command: the unit stage, then `//:smoke`
  (root `BUILD.bazel`; `manual` + `smoke` tagged timing probes).
- No renderer depends on `app`, and `backend_2d` / `backend_3d` never depend
  on each other. Known cycle-shaped leftovers: `ui:projectile_tracer` needs
  `render3d::Vec3`/`Vec4`, which live in `render/camera3d.hpp`, so
  `ui` -> `render:camera3d` and `render:backend_3d` -> `ui` exist until those
  types move into `render:api`. Files that came from `render3d/` keep the
  `unbound::render3d` namespace.
- `render:ski_dish` -> `animation` (the board lift is capped by
  `maxSkiFootLift` from `animation:body_motion_drive`) is listed in the rules.
- Nothing above `platform/` may `#ifdef` on the OS.

## Leaf packages outside `src/`

### `//unbound/common`
Pure types shared by every layer. One Bazel package, depends on nothing in `src/`.
Include the narrowest header and give the including target a direct
`//unbound/common:*` dep so the graph sees the edge.
- `fundamental_types.hpp`, `units.hpp` (every mp-units alias and helper, `TickPoint`, `toNanos`; add an alias here first), `types.hpp` (Vec2/3 doubles), `vec3.hpp` (typed vectors), `angle.hpp` (quantized uint16 turns), `interp.hpp` (sub-tick lerp), `enum.hpp`, `extension.hpp` (per-row optional extensions), `color.hpp`, `playback_speed.hpp` (playback-percent snapping shared with render), `sign_content.hpp` (`:sign_content`: `SignSource`, `SignContent`, what a map sign says).
- `weapon/` (`:weapon`): the enums `weapon_type`, `projectile_type`, `payload_type`, `impact_behavior`, `weapon_category_type` with their `*_description` headers; the tables `weapons.hpp` (`weapon::describe`, arm predicates, `weaponFromName`), `projectiles.hpp`, `payloads.hpp`, `impact_behaviors.hpp`, `weapon_categories.hpp`; per-row extensions `explosion`, `fuse`, `grapple`, `protector`, `marker`, `magazine`, `melee`, `spinup`, `damage_profile`, `shockwave` (boom blaster parts, pattern, energy cost); constexpr data `weapon_table.hpp` (catalogue, `pelletMix`), `pellet_mix.hpp` (`ShotgunPelletMix`), `melee_table.hpp`, `slot.hpp` (`InventorySlot`), `projectile_properties.hpp` (physics/yield per kind; what audio and render read). `projectile_palette.hpp` (`:projectile_palette`): projectile colour per payload, kind and weapon.
- `suit/` (`:suit`): `suit_type.hpp`, `suit_description.hpp` (`SuitDescription`, `WeaponCapacity`), `suits.hpp` (`k_suits`, `describe`, `suitFromName`).

### `//unbound/game`
Game rules over the `common` tables. Depends only on `common`. Layering: common <- game <- physics <- the rest. All in `inline namespace game`; its `namespace detail` stays `unbound::detail`.
- `game_mode` (`ModeKind`, `ModeRules`, `rulesFor`, `k_spectator_team`), `match_event` (`MatchEventKind`, `MatchEventData`), `match_phase`, `suit_cap` (`suitCap`, `suitCapAllows`: per-team suit caps from a mode's thirds), `bot_name` (`botDisplayName`), `arm_item` (`ArmItem`), `arm` (arm-item rules, spin-up and reload timings), `shock`, `shield`, `flag` (flag definitions and rule constants), `deployable` (`DeployableKind`, mine constants, ids), `deployable_choice` (deployable pick rules, read by `serve`).
- `knowledge.hpp` (enemy information rules: quarters of 500 ms, `DetectionSphere`, `detectionQuarters`, `quartersOfGathered`, laser track duration).
- `damage.hpp`: the force-to-hitpoints model (`bluntHitpoints`, `penetratingHitpoints`, `blastCentreHitpoints`).
- `weapon_rating.hpp` (size x profile dps rating), `loadout.hpp` (`Loadout`, `capacityHolds`, `weaponFitsLoadout`, validate/sanitize/default), `loadout_stats.hpp` (the loadout readout; the package's `.cpp`), `rubber_patch.hpp` (rubber patch lifetime and minimum bounce speed), `sign_text.hpp` (`:sign_text`: `signLines`, a sign's words from literal text or the weapon and suit tables).
- `voice_line.hpp` (the voice-line catalogue `k_voice_lines`, audiences team/all/nearby, placements radio/positional, `VoiceCall`, `VoiceDelivery`, hearing radius, rate constants, `VoiceRateState`), `voice_rate.hpp` (header-only sliding window: `voiceRateWaitNs`, `recordVoiceLine`).

### `//unbound/modelling`
Geometric facts of suits and weapons as integer mm data plus constexpr lookups. Depends only on `common`. Physics reads firing points from here; animation and render read thrusters, arm geometry, carrier arms and parts.
- `frame_offset.hpp` (`FrameOffsetMm`: right, up, forward).
- `weapon/` (`:weapon`): `weapon_part.hpp`, `round_size.hpp` (drawn round sizes, `isDiscLikeProjectile`), `weapon_geometry.hpp` (box and bore extents, `weaponParts`, muzzles and anchors, rail, folded extents).
- `suit/` (`:suit`): `suit_geometry.hpp` (`k_suit_geometries`, `suitGeometry`: eye height, thrusters, utility-arm root, throw offset, the large carrier arm, skeleton); `forearm_hull.hpp` (`//unbound/modelling:forearm_hull`: the forearm armour hull's rest geometry, ridge point, direction and normal; `render/suit_mesh` builds the drawn hull from it); `forearm_mounts.hpp` (`:forearm_mounts`: side-arm strap and pin sections, melee rail section); `tube_arms.hpp` (`//unbound/modelling:tube_arms`: per-suit tube and switch-key rows `k_tube_rows`, stow slots, attach points, mirror rules); `hold_table.hpp` (`//unbound/modelling:hold_table`: hold classes, the per-suit hold curves `k_hold_curves`, `holdAt`, the view-cover residual list); `body.hpp` + `body_proportions.hpp` (the derived body model, `bodyLandmarks`); `skeleton.hpp` (17 bones, one rest joint each); `thruster.hpp` (roles, pod radius, exhaust and flame constants), `thruster_field.hpp` (jet directions, per-suit fields of fire), `thruster_placement.hpp` (`derivedThrusterLayout`: every orb centre by rule from `BodyProportions`; `derivedThrusters`, `thrusterBone`), `thruster_mount.hpp` (arm-socket and pack-blend constants); `steady_pitch.hpp` (per suit and gun: the searched left-hand steady intervals); `gripper.hpp`, `hand.hpp`, `rail_claw.hpp`, `armor.hpp` (integer armour layouts).
- `:anatomy` (`anatomy.hpp`: `hasAnatomy`, the plain undersuit (the anatomy host) and helmet outside distances); `:body_solid` (`body_solid.hpp`: `bodyPartOutsideMm`, the exact per-part solid).

### `//unbound/structure`
Pure structure data, depends on nothing (assertion 12): `structure_primitive.hpp` (`StructureKind`, `ArcEdge`, `StructurePrimitive`: box, wedge, pipe, frustum, sphere, bend), `structure_style.hpp`, `layer_style.hpp`. The map (`world`) and its algorithms stay in `src/unbound/world`.

### `//unbound/test_support`
Test-only: `quantity_matchers.hpp` (gtest matchers for mp-units quantities), used by `//unbound` and `//src` tests alike.

### `//unbound/state`
The game state as pure data: one datum per header, data and enums plus trivial accessors, one Bazel target per header. Depends on `common` and `game` only (`check_structural_deps.sh` assertion 9). Entities are composed from a spawn part (fixed for a life; only a server action between steps changes it) and a live part (what `stepWorld` advances).
- `agent.hpp` (`AgentSpawn`, `AgentLive` with `AgentBody`/`AgentVitals`/`AgentSlots`/`AgentArm`/`AgentGrapple`/`AgentMelee`/`AgentLook`, `PlayerState { spawn, live }`, grapple enums), `rope.hpp` (`GrapplePhase`, `RopePivot`), `projectile.hpp` (`ProjectileSpawn`/`ProjectileLive`/`ProjectileScratch`/`ProjectileState`, `ProjectileMotion`), `deployable.hpp`, `flag.hpp`, `explosion.hpp`, `rubber_patch.hpp` (`RubberPatch`).
- `controls.hpp` (`PlayerControls`, `PlayerIntents`, `PlayerInputState`, the `AgentAction` family, `AgentInput`, `WorldInput`), `events.hpp` (`WorldStepEvents` and its event structs), `rules.hpp` (`MovementConstraint`, `SessionRules`), `world.hpp` (`WorldState`, `k_ego_agent_id`), `debug.hpp` (`PlayerDebugInfo`, `AgentDebugSample`), `agent_identity.hpp` (`AgentIdentity`: who an agent is to the players; roster, `k_player_info`/`k_roster` and render). `match.hpp` (`MatchState`: phase, clock, teams, ladder, scores, overtime, slice-wars owners), `stats.hpp` (`PlayerStats`, `StatsTable`), `match_stats.hpp` (`:match_stats`: `MatchStatsTracker`, `MatchStatsRow`, `StatHighlight`, `SummaryRow`, `MatchSummary`, awards and roles). `knowledge.hpp` (`KnowledgeSide`, `AgentKnowledge`, `TeamKnowledge`, `AgentInfo`: what a side knows of each enemy). `agent_presentation.hpp` (`AgentPresentation`, `FlagPresentation`, `WorldPresentation`, the per-step `PresentationSample`s: what viewers fold, never state or wire).
- Every user declares the header's target directly.

### `//unbound/kinematics`
Pure functions of the datums and the game tables that the sim and presentation both call, plus the shared game tuning. Depends on `state`, `modelling`, `common`, `game` and `structure` only; `check_structural_deps.sh` assertion 10 checks its libraries. One target per header.
- `tuning.hpp` (tick, gravity, aim frame and the game constants read outside physics), `volume.hpp` (`Capsule`, `Sphere`), `suit.hpp` (derived suit physics: capsule, thrust, friction, dash), `weapon.hpp` (table reads), `look_rig.hpp` (head and eye follow), `weapon_pose.hpp` (`WeaponAim`, the held gun and muzzle from the hold table, `throwOrigin`), `wrist_laser.hpp`, `weapon_ttk.hpp` (direct-hit damage, shot schedule, sustained DPS, time to kill; read by tools/info_stats), `jet_ground_effect.hpp`, `flag_standing_pose.hpp`, `presentation_fold.hpp` (`foldPresentation`, `foldWorldPresentation`, `presentationOf`).
- Rope geometry: `rope.hpp` (`ropePivotAxis`, `solvePivot`, `ropePath`).
- Queries over datums: `agent_queries.hpp` (`currentWeapon`, `grappleCordVisible`, `isOvercharged`), `flag.hpp`, `deployable.hpp` (extents, marker aim, live counts, `deployableSolid`), `explosion.hpp` (radius, payload, falloff), `rubber_patch.hpp` (`rubberPatchActive`, `rubberPatchRadius`), `projectile.hpp` (body, behaviour, payload, out-of-map fade), `constraint.hpp` (`effectiveConstraint`), `debug.hpp` (`agentDebugOf`), `knowledge.hpp` (`knowledgeSideFor`, `isKnowledgeSubject`, `infoFor`: the lookup render and overview read instead of visibility).

### `//unbound/profile`
The frame and scope recorder; std only, nothing outside itself. Threads install their own `ThreadProfile`; the sim never times itself through it (its phases come back as `WorldStepTiming`, recorded by `app:step_timing_scopes`).
- `profile_data.hpp` (`:data`: window, publish and budget constants, `ScopeEvent`, `FrameRecord`, `ThreadCapture`, `DurationStats`, `ScopeSummary`, `ThreadSummary`, `LiveProfile`), `summary.hpp` (`durationStats`, `summarize`), `thread_profile.hpp` (`ThreadProfile`, `install`/`current`, `nowNs`, RAII `Scope`, `FrameScope`), `capture_json.hpp` (`summaryJson`, `traceEventJson` for Perfetto, `writeCapture`).

## Packages under `src/unbound/`

### world
The map and everything derived from it, physics-free.
- `map_data.hpp` (`GameMap`: layers, structures, regions, spawn zones, objectives, signs; `.fpsmap` I/O; `effectivePlayBounds`; `buildRegionIndex`, exact-shape at interior vertices), `map_sign.hpp` (`MapSign`: position, cap height, optional yaw, colour, content), `terrain_square.hpp` (Torque two-triangle height rule), `region.hpp` (plan-view shapes, the only vertical faces), `spawn_zone.hpp` (`MapZone` capture|course, zone-ownership resolver), `play_bounds.hpp` (rectangle/circle play area, `clampToBounds`), `pipe_bend.hpp` (a bend's meridian frame: corner or bowl side, sweep-end faces), `box_section.hpp` (a box's plan section at a height, tapered-box validity), `structure_reflect.hpp` (`:structure_reflect`: mirror a structure in x or y, swapping local-y insets; used by the bake and `transformMapOrientation`), `structure_footprint.hpp`, `structure_contains.hpp`, `structure_bounds.hpp` (conservative world box per structure; the structure-span broad phase of `clearanceAlong`).
- `volume_sample.hpp` (solid intervals, boundaries, edge-inclusive plan-shape tests), `jet_clearance.hpp` (`clearanceAlong`, read by `physics:sim`).
- Colour: `team_palette.hpp` (canonical team/effect/player triples, `k_team_names`, `isNumberedTeam`), `color_scheme.hpp` (scheme and override data, `ColorViewer`), `color_resolve.hpp` (the role resolver; world-package visibility, only `color_palette` uses it), `color_palette.hpp` (`ColorPalette` and its lookups: the one colour header consumers include).
- `overview_terrain.hpp` (grey height-shade grid for minimap and spawn screen), `flat_map.hpp` (`flatGroundMap`: the shipped flat test floor; `testing::flatFloor` and the viewers' `--map flat` use it), `viewer_stage.hpp` (`:viewer_stage`, deps `common:suit`: `viewerStageMap`, the viewers' default stage, a grey pillar on moss-green hills with a render-only sky colour; `stageGroundHeightMm`).
- Dependency-free leaves: `score_rules` (per-mode score formula), `chat_command` (`/`-command parsing), `chat` (data + sanitizer), `chat_rate` (pure escalating chat cooldown: `ChatCooldown`, `tryChatLine`); `map_catalog.hpp` (`discoverMapNames`, filesystem).
- Build tools `map_compile` / `map_export` (`map_compile_lib.hpp`) bake `maps/<name>_source/` (JSON + 16-bit PNG) into `maps/<name>.fpsmap`; their stb/json deps never enter the game graph.

### overview
`overview.hpp` (`buildOverviewFrame`: agents, shots, blasts for the HUD minimap, map screens and browser watch view), `overview_structures.hpp` (structure footprints as the flat overviews draw them). With `OverviewSource::knowledge` it leaves out unknown enemies and marks sparse ones (`OverviewAgent::sparse`, not on the wire). Depends on `common`, `structure`, `state`, `kinematics`, `game`, `world`.

### physics
The deterministic simulation. `stepWorld(WorldState, WorldInput, map) -> WorldState` is pure, fixed point (int mm, mm/s), time is the affine `TickPoint` at 100 Hz. Suits are rows of `common:suit`; `step` reads `prev.spawn.suit_type`; static polymorphism only, no vtables. `replay_test` pins determinism.
- `:types`: `physics_world.hpp` (`stepWorld`, `step`), `entity.hpp`, `midair.hpp`, `impact_damage.hpp` (crash and landing damage), `ski_field.hpp` (ski surface, lock and edge rules), `constants.hpp` (physics-private tuning), `grapple_state.hpp` (`GrappleCastOutcome`). `world_state.hpp` (`stepWorld`, `WorldStepTiming`), `flag.hpp` (`initialFlags`), `projectile.hpp` (stepping and contact API), `explosion.hpp` (`applyExplosionForce`), `rubber_patch.hpp` (`touchesRubberPatch`, `rubberBounce`; defined in `:sim`). The datums live in `//unbound/state` and the shared pure functions in `//unbound/kinematics`; callers include those directly.
- `:sim` (algorithms): `movement`, `surface_contact`, `volume_contact`, `collision` (shape-agnostic primitives), `projectile.hpp` (`projectileBody`, behaviour, payload, contact rules), `action_gate.hpp` (gates, `spawnFromBasis`, `checkAuthoredActions`), `grapple.hpp` (cast, hook flight), `grapple_step.hpp` (rope pivots, band impulse, hook advance, cuts by damage), `deployable_step.hpp` (mine, protector, shield, marker steps), `flag_step.hpp` (`advanceFlags`, `launchFlag`), `flag_hit_volume.hpp`, `laser_ray.hpp` (the one eye-ray cast), `ballistic_aim.hpp` (heavy's elevation solve onto the laser mark), `shockwave.hpp` (`applyShockwavePushes`, the boom blaster's push pass).
- Physics never depends on animation.

### sync
Thread hand-off and serialization: `snapshot_buffer.hpp`, `background_worker.hpp` (`:background_worker`, std only, no deps: one thread running the latest submitted job, last result published), `latched_input_buffer.hpp` (render -> sim input, presses latch until consumed), `state_history.hpp` (rollback ring), `serialization.hpp` (versioned little-endian `WorldState`/input codec, range-checked), `byte_delta.hpp` (schema-agnostic delta codec).

### net
Transport and wire protocol: `channel.hpp` (the one deliberate runtime interface), `loopback_link.hpp` (lossy in-process link for tests), `udp_channel.hpp`, `fragment.hpp` (pure fragment codec: `fragmentPayload`, `FragmentAssembler`, the datagram size constants), `websocket_channel.hpp`, `port_mapping.hpp` (UPnP; the one includer of `//third_party/miniupnpc`), `peer.hpp`, `messages.hpp` (type-tagged datagrams), `game_events.hpp` (fire/attach/explosion/despawn events with map-generation stamps), `reliable_stream.hpp` (the one reliable channel). Tests include `net_session_test` (server + client through a real link) and per-transport session tests.

### server
The authoritative headless sim; no SDL, no render deps. `game_server.hpp` (`GameServer`: tick, inputs, roster; holds `MatchState` and applies the match through `rules`; `match()`, `matchStateData()`), `game_host.hpp` (`GameHost`: listen server over the wire protocol, event broadcast, admission, record feed), `spawn_select.hpp`, `chat_commands.hpp` (`/map /mode /restart /bot /kick /spec /team`), `server_command.hpp` (command variant), `bot_roster.hpp`. `server -> replay:format` only.

### rules
The match as pure functions of datums: `match.hpp` (`stepMatch`, `applyMatchAction`: `MatchState` plus `MatchContext` in, the next state, announcements and `WorldEdit`s out; `GameServer` applies the edits), `stats.hpp` (`foldStepStats`), `match_stats.hpp` (`:match_stats`: the match-stats fold over `MatchStatsTracker`, `countsForAccuracy`, row merge, resets, `buildSummaryRows`), `awards.hpp` (`:awards`: `roleOf`, `pickAwards`), `overtime.hpp` (CTF overtime verdict), `slice_wars.hpp` (slice-wars map contract; also read by both binaries' startup refusal), `spawn_gate.hpp` (`:spawn_gate`: respawn refusals, e.g. no team lives left, and their chat lines), `spawn_select.hpp`, `spawn_state.hpp` (`:spawn_state`: `makeSpawnState`, `makeSpawnStateOnSurface`, `k_spawn_height_above_ground_mm`; the one way a fresh agent's `PlayerState` is built, used by the session, the tutorial director, the stress harness and the tools). Deps state, game, kinematics, world; never physics, server, net, sync, app, render or ui.

### tutorial
The scripted tutorial, one package, namespace `unbound::tutorial`. `steps.hpp` (`:steps`, header-only: `Phase`, the constexpr course table `k_steps` with one `Step` row per phase: texts, target zone, `CompletionRule`, `EntryEffect`, task group, `Unlock` bits opened/closed, inventory and spawn slot, popup; derived `unlocksAt`, `gatesFor`, `targetZoneName`, `taskGroup*`, `weaponsForPhase`, `*VisibleForPhase`). A new lesson is a new row plus, where needed, a new rule or entry effect. `course.hpp` (`:course`: zone names, blockers, `CourseMap`/`resolveCourseMap` from the map's `k_course` zones, `bossLoadout`, tutor and boss ids, `k_tutorial_spawn_hold_s`), `boss.hpp` (`:boss`: `BossScript`, `bossInput`), `bots.hpp` (`:bots`: the scripted-agent roster `k_scripted_agents` — boss plus six target bots — and their hover, pair and ring scripts; depends on `:course`), `app_state.hpp` (`TutorialViewKind`, `TutorialAppState`: main thread to physics thread), `director.hpp` (`:director`: `TutorialDirector`, the phase machine between ticks on the physics thread, reading the table and the step's flag events; `rosterIdentities()` for the tutor and boss tags), `channels.hpp` (`TutorialChannels`: director pointer and app-state buffer for `runPhysicsThread`), `shell_state.hpp` (`:shell_state`: `TutorialShell`, the main-thread latches for the name dialog, popups and completion write). The view datum stays in `ui/tutorial_view`, the gate filter in `shell/tutorial_input`; The map `maps/tutorial_source/` is generated by `gen_tutorial.py` (`--check` in a py_test, never hand-edited; three layers for the tunnel, a hole mask at its ends, layers 0 and 1 buried under the surface elsewhere) and pinned by `:tutorial_map_test` (geometry and per-suit physics through `tools/course_dims`).

### client
Headless prediction and reconciliation: `game_client.hpp` (`GameClient`), `remote_projectile_reconstructor.hpp` (re-simulates remote rounds from fire events), `remote_explosion_feed.hpp`.

### replay
Recording and playback. Deps common, state, sync, net; nothing in replay reaches server, client, app or render.
- `replay_format.hpp` (`:format`, data leaf), `replay_codec.hpp` (`:codec`: encode, decode, scan, `ChainDecoder`), `stream_memory.hpp` + `recorder.hpp` (`:recorder`), `ring.hpp`, `summary.hpp`, `interpolate.hpp` + `reader.hpp` + `playback_clock.hpp` (`:playback`: `ReplayReader`, `PlaybackClock`; rule `replay -> common`), `recording_session.hpp` (file lifecycle, map roll, ring save, live buffer), `status.hpp` (`:status`, `replay::Status`, the recorder state the shell shows).
- `replay_info` binary: `bazel run //src/unbound/replay:replay_info -- FILE`.

### config
Config as data, SDL-free: `game_config.hpp` / `game_config_fields.hpp` (every `key = value` field of the nine domains: player, game, graphics, sound, hud, input, loadouts, recording, server), `config_section.hpp`, `window_mode.hpp`; `loadout_config.hpp` (`:loadout_config`: the loadouts domain to and from `Loadout`, shared by shell, app and serve); `player_set.hpp` (`:player_set`: player-name slugs, unique set names, installing a fresh player set). Bindings are scancode names resolved at the app edge. Files live in `configs/` (`default.*.cfg` shared, personal ones local). Also the crosshair-file helpers (`configs/<name>.crosshair.cfg`).

### serve
`config_server.hpp`: the loopback HTTP config/launcher UI, with the first-start wizard and the player nameplate; its page is `config_page/config_page.html`, embedded at build time by `config_page/embed_html.py`. `model_shot_spec.hpp` (`ModelShotSpec`: the model tab's request, its text and argv forms in one key table). `info_page/` (`:info_page` genrule, `make_info_page.py`): the static info page served at `/info` and built standalone as `info.html`, from `info_page.html`, the blog's `timeline.json`, the logo, `//guidance:design_docs` and the suit and weapon stats `//tools/info_stats` prints from the game's tables (`:info_stats_json`). `first_start.hpp` (`:first_start`, no sockets): player sets of a config dir, the wizard's display and key presets. Round-trips the same text form as the config files; owns the replays tab and `/replays`, `/replay_terrain`, `/replay_overview`, `/start replay`, and the `/crosshairs*` endpoints. Edges: `serve -> replay`, `serve -> render:hud_layout` (a parser leaf, for crosshair validation and the HUD fit), `serve -> render:ui_scale` (the display step fits at the logical viewport), and `serve -> config:loadout_config` (`/loadout_tables` default loadout tokens).

### platform
The OS seam: `socket.hpp` (+ `socket_types.hpp`, the OS-free handle leaf; `socket_os.hpp`, the OS headers and `sendBuffer`/`recvBuffer`/`bufferLen`, included from `.cpp`/`.cc` only), `process.hpp` (spawn, `runAndWait` with a timeout), `paths.hpp` (`resolveRuntimePath`: exe dir, cwd, install prefix), `windows_command_line.hpp` (pure `CreateProcessW` argument quoter, built everywhere). One implementation per OS, chosen by a `select()` with no default arm: `*_posix.cpp`, `*_windows.cpp`.

### input
`bindings.hpp` (`:bindings`, SDL-free: `InputBindings`, wheel notch helpers). `input_sampler.hpp` (`:input`, SDL key capture to `ActionLevels`). `keymap.hpp` (`:keymap`, deps `common` + `//unbound/state` only, no SDL, no config): `KeyMapper` turns action levels plus an `EgoContext` into the command fields of `PlayerInputState`. Edges, the dash double-tap window and attach hold/toggle live here, never in `step()`.

### audio
Procedural sound; all SDL-free except the player. `sound_types.hpp` (events, scene, listener), `sound_queue.hpp`, `spatial.hpp` (placement, Doppler, tape speed), `synth.hpp`, `sound_cues.hpp` (`cueRecipe`), `voice_budget.hpp`, `voice.hpp`, `sound_mixer.hpp`, `sound_player.hpp` (the SDL audio thread), `sample_bank.hpp` (`decodeWav` PCM16 mono, `resampleLinear`; the sampled `k_voice_line` plays from `VoiceSampleBank` in `sound_types.hpp`). No `audio -> physics` edge; it reads projectile yield data from `common:weapon`. The session-side feed is `app/sound_feed.hpp`.

### animation
Presentation poses that renderers draw and the simulation never reads. Depends on `state`, `kinematics`, `common`, `game`, `modelling`, never physics; `render:backend_2d`, `render:backend_3d`, `render:entity_effects`, `render:melee_trail` depend on it; tools and `app:main` reach it only through render. Physics must never depend on animation. Every pose takes a defaulted `BodyMotion` and follows the torso skeleton.
- Frames and body: `body_frame.hpp` (`detail::bodyPoint`, heading-frame placement), `skeleton_frame.hpp` (`BoneFrame`, `SkeletonPose`, `bonePoint`), `skeleton_pose.hpp` (`posedSkeleton`), `body_motion.hpp` (`BodyMotion`, torso skeleton pose), `body_motion_drive.hpp` (targets, hold, crouch, walk and stride), `body_pose.hpp` (`bodyPartPoses`, the drawn body), `body_overlap.hpp`, `sub_tick.hpp` (`subTickPoseState`, used by `shell:frame_scene`).
- Arms: `arm_chain.hpp` (bounded FABRIK, two-bone IK), `arm_rig.hpp` (utility-arm keyframes and FK), `arm_pose.hpp`, `arm_ready_pose.hpp` (the one ready/stow rule), `arm_layout.hpp` (arm-layout model and violation checks), `rail_arm.hpp` (two-segment arm on a rail), `large_arm_pose.hpp` (the heavy's large arm), `tube_switch.hpp` (tube switch paths, holders, tube curves, the switch lift weight), `tube_layout.hpp` (`:tube_layout`: the tube promise model and clearance report the tube search uses), `human_arm_pose.hpp` (`settledHoldArms`: grip at every pitch, steady and its eased release), `view_cover.hpp` (`:view_cover`: first-person view cover of the held set, 64x36 rays), `held_arm_model.hpp` (`:held_arm_model`: held cases, the human-arm violation report the hold and steady searches use), `weapon_blend.hpp` (`blendWeaponPose`), `grapple_pose.hpp`, `flag_grip.hpp`, `flag_pose.hpp`.
- Hands and grippers: `hand_pose.hpp`, `gripper_pose.hpp` (the 2D view draws only the utility gripper).
- Weapons: `weapon_motion.hpp` (drawn weapon motion, melee blade), `forearm_mount.hpp` (`:forearm_mount`: boxes on the posed forearm ridge: side-arm and melee rest, melee rail, melee grab hand axes; the snap itself is in `human_arm_pose.hpp`), `weapon_progress.hpp` (draw, stow and swing progress), `weapon_parts.hpp`.
- Thrusters: `thruster_mount.hpp` (stalks, arm sockets, integrated pack), `thruster_exhaust.hpp` (the direction-cell grid, jet directions, forbidden cones, open cells, the exhaust-column check; below both pack and firing), `thruster_housing.hpp` (rest exhaust columns, their carve, the orb housing solid; leaf), `pack_shell.hpp` (the pack body solid: spine, cowls, bosses, the bracket paths; a flame obstacle), `pack_wings.hpp` (the drawn pack shell: body plus shoulder wings carved by every firable exhaust and the stows; `packChestHousings`; above `thruster_firing` and `thruster_layout_check`), `thruster_firing.hpp` (which orbs fire; exhaust-column clearance, pack-aware), `thruster_clearance.hpp` (per-pod clear bits), `thruster_layout_check.hpp` (check poses, rest stow check, stow fit).
- Joint limits: `joint_angles.hpp`, `joint_limits.hpp` (table types and file format), `joint_limit_build.hpp` (package-private generator); the `:joint_limit_gen` tool bakes `<suit>.jlt` into the filegroup `:joint_limit_tables`.

### preview
Headless, pure, SDL-free; deps physics (`:sim`, `:types`), world, structure, common; nothing in render depends on it. `trajectory.hpp` (`predictTrajectory`: one agent stepped through the real `step()` with fixed controls), `marker_laser.hpp` (`castMarkerLaser`), `grapple_aim.hpp` (`previewGrappleAim`). Read by `app:preview_overlays`, `app:world_overlays` and `tools/scene_viewer`. The drawn shapes (`TrajectoryTube`, `MarkerBeam`) live in `render:api`.

### visibility
What a side senses of its enemies and the knowledge update; pure, SDL-free. `knowledge.hpp`: `sphereQuarters`, `visionCandidate`, `visionRayClear` (over `world:jet_clearance`), `laserTrackedAgents` (reads each agent's sim-resolved `look.laser_mark`; no ray), `stepKnowledge`, `KnowledgeTracker` (`due`, `held`). Deps world, kinematics, state, game. Only `app` (`local_knowledge`, `knowledge_worker`) and `tools/scene_viewer` depend on it; render and overview never (they read `kinematics:knowledge`). Shaped to run on the server later.

### render
One package, layers (`render_api/` and `render3d/` do not exist). Render code stays untyped (no mp-units); it crosses through `unbound/common/units.hpp` / `vec3.hpp` helpers. Rules: `render:*` never depends on `app`; the two backends never depend on each other (shared data goes to `:visuals` or the shared leaves).
- `:api`, the renderer-agnostic contract, SDL-free: `renderer_api.hpp` (abstract `Renderer`, `FrameScene`, `ViewMode`), `view_state.hpp` (HUD state, `PlaybackView`), `session_types.hpp` (roster, match, chat data the session publishes; names no `app` type), `camera_pose.hpp` (`CameraPose`, `Ray3d`, pitch limits), `look_at.hpp` (`bodyFramePoint`, `lookAtCameraPose`: a camera placed in a body's right/forward/up frame), `screenshot.hpp`. Leaves around it: `suit_model.hpp` (`SuitModel` body|capsule|mesh; the 2D view always draws capsules), `self_view.hpp` (`SelfView` none|low|med|high and `selfViewDraws`, the ego's first-person draw groups), `ended_round.hpp`. Backend selection is the `--//src/unbound/render:backend=both|2d|3d` flag (`:backend`, `:backend_2d_flag`, `:backend_3d_flag`, `:backend_both`).
- Shared leaves (both backends): tuning (`view_tuning`, `hud_overlay_tuning`, `entity_visual_tuning`, `bounds_grid_tuning`, `glow_tuning`, `ski_dish_tuning`), `suit_render.hpp`, `visuals.hpp` (the one team/entity palette, `weaponColor`, `TrailEntry`), `hud_common.hpp` (hit marker, spawn ring, scoreboard), `speed_unit.hpp`, `fov.hpp`, `map_view.hpp` (map zoom/pan), `ended_round`.
- Mesh builders (pure): `terrain_mesh`, `region_wall_faces` (world-only wall quads and caps), `region_wall_mesh` (unstyled), `styled_region_wall_mesh` (styled walls on `structure_mesh`), `structure_mesh`, `spawn_zone_mesh`, `bounds_grid_mesh`, `primitives`, `entity_vertex.hpp` (28-byte vertex), `surface_nets.hpp` (SDF mesher), `loft_mesh`, `mount_mesh` (arm sockets, the drawn pack shell and the orb housings by `surface_nets`; a tube builder), `segment_font` (20-segment stroke glyphs, `glyphMask`/`glyphStrokes`), `sign_mesh` (`signStrokes`: a sign's lines laid out as strokes), `suit_mesh.hpp` (undersuit and armour meshes per body part; mailed undersuit parts carry the mail tone), `mail_pattern.hpp` (CPU statement of the shaders' scale-mail pattern; leaf over `entity_vertex`), `plate_mesh.hpp` (faceted solids, two-layer shell plates on posts with an optional lit band; leaf under `suit_mesh`), `mannequin_mesh`, `anatomy_mesh`, `arm_mesh`.
- Shader/lighting data: `entity_shader_uniforms.hpp` (the one C++ mirror of the `entity` shader uniform blocks), `entity_lighting.hpp`, `contact_shadow.hpp`, `glow.hpp` (bloom maths), `rubber_patch_visual.hpp` (rubber patch blink, the fragment uniform block shared by terrain and structure shaders, the 2D slice circle).
- `debris_worker` (`DebrisWorker`: steps the death-debris field on its own `BackgroundWorker` thread with its own "debris" profile; `backend_3d` owns one only while debris is active; `Renderer::workerProfiles()`/`captureWorkers()` expose renderer worker threads to `app`).
- Pure presentation leaves: `melee_trail`, `disc_pose`, `bolt_pose`, `debris`, `hurt_ring`, `shield_flash`, `shield_regen`, `hover_mine_pose`, `overcharge_visual`, `weapon_pips`, `ski_dish`, `bounds_grid_*`.
- HUD (pure, ImGui-free unless noted): `hud_layout.hpp` (HUD element grammar, parse/serialize, `resolveHudRect`, `fitHudLines`, crosshair file; feeds `HudState::layout`/`crosshair`, read by `:hud`, `:api`, `app`, `config`, `serve`), `hud_row_geometry`, `hud_bar_values`, `score_clock`, `compass_layout`, `minimap_layout`, `knowledge_marker` (marker box and corner order, shared by flag and enemy markers), `keycaps`, `spectator_row`, `spectator_hud_geometry`, `profile_rows` (Profile window rows, header, `profileWindowRect`); `ui_scale.hpp` (`:ui_scale`, no deps: `uiViewport`, the logical UI viewport of at least 1280x720 every ImGui surface is laid out in, and its pixel scale); `hud.hpp` (`:hud`, ImGui drawing, shared by both backends). `imgui_ui_scale.hpp` (`:imgui_ui_scale`, ImGui: `applyUiViewport` per frame in both backends, `installUiFont` once per context).
- `:backend_2d`: `renderer.hpp` / `renderer.cpp` / `renderer2d_impl.cpp` (SDL_Renderer slice view). `:slice_ground` (pure, world only): `sliceGroundColumns`, the solid runs per sample column the slice view draws.
- `:backend_3d`: `renderer3d_impl.cpp`, `camera3d.hpp` (its header comment is the canonical 3D convention: SDL_GPU NDC is y-up), `camera_arm`, `view_cameras`, `entity_effects` (`SuitMeshTable`, per-agent draws; `course_prop`: the tutorial's rotating booth props, `coursePropEnvelope`, `coursePropParts`, drawn by `addCourseProp`), `hud_overlays_3d`, `entity_renderer`, `terrain_renderer`, `structure_renderer`, `spawn_zone_renderer`, `bounds_grid_renderer`, `star_renderer`, `skybox_renderer` (baked cubemap background), `sky.hpp` (`skyClearColor`, `drawsStarsAndSkybox`: a map's `sky_color` replaces stars and skybox), `bloom_renderer`, `heightfield_pick`, `gpu_context` (with `:present_mode`: `presentModeFor`, the vsync choice as a leaf). Shaders live in `render/shaders/` (GLSL plus the checked-in `.spv`; regenerate with `tools/shaders/recompile.sh`) and are embedded via `tools/shaders/shader.bzl`.

### ui
Pure, tested leaves that shape what the shell shows (namespace `unbound::ui`). Depends on `render:api` (and `render:camera3d`, see the leftover above), never on `app`.
`join_flow`, `join_prompt`, `duel_spawn`, `spectate`, `spectator_rows`, `spectator_camera` (free-fly / follow mode machine, picking), `scoreboard_layout`, `funnel_dialog_layout`, `spawn_marker`, `spawn_screen_exit`, `death_zoom`, `follow_announcement`, `projectile_tracer`, `bodiless_kind`, `session_derivations` (score rows, chat lines, event log, announcements from `render/session_types.hpp` data), `event_log`, `feed_timing` (the one hold/fade schedule of chat and event-log lines), `flag_announcement`, `flag_highlight`, `tutorial_view` (checklist, gates, key-name substitution; dependency-free), `voice_menu` (the constexpr VGS menu tree, `stepVoiceMenu`, `voiceMenuPath`, `voiceChatText`, `voiceMenuView`).

### shell
The frame shell's SDL- and ImGui-free modules (assertion 14), each a state datum plus per-step entry points; `shell.hpp` (`ShellState`, `makeShellState`, `stepShell`: the one call per frame, its fixed module order and cross-module reads in the `\detail`) aggregates them. `app` and `tools/scene_viewer` depend on it, it depends on nothing in app. `keys.hpp` (`KeyCode`/`KeyMods`/`MouseButton` constants equal to SDL's, `ShellBindings`, `matches`), `frame_inputs.hpp` (`ShellEvent`, `FrameInputs`: one frame's pumped input), `frame_pacing.hpp` (`frameWaitNs`: the per-frame wait for `max_render_fps`), `session_datums.hpp` (`SessionView`, `LocalPlayerView`, the request structs the session threads read), `requests.hpp` (`ShellRequests`, `RequestState`, `issue`: one frame's requests with their ids, published at frame end), `hot_reload.hpp` (HUD layouts and crosshair set polled from disk each second), `hud_state.hpp` (`buildHudState`, shared with `tools/scene_viewer`), `color_settings.hpp` (`colorSettingsFromConfig`; the shell owns and refreshes `ShellState::palette`, passed `const&` to render, ui and app), `routing.hpp` (`routeEventStep`: classifies each event into `ShellCommand`s for stepShell to perform, gates read from a live `RouteContext`), `killcam.hpp` (kill-cam input classification), `controls.hpp` (`updateControls`: action levels and ego context into the player's input, modal gate, FOV, hold/toggle keys; helpers `ego_context`, `sim_input_gate`, `hold_or_toggle`, `fov_input`, `tutorial_input`), `cameras.hpp` (`CameraState` and its frame updates: mouselook, views, kill-cam save/restore, watching, spectator, listener; helpers `view_cycle`, `view_policy` (also linked by `app:server_main`), `mouselook_pitch`, `debug_spectate` (F5's body-input route from the spectator view)), `death.hpp` (`DeathState`: death edge, grace, held respawn and its release, kill-cam and zoom requests for the cameras), `screen_state.hpp` (`ScreenState`: app mode), `frame_assembly.hpp` (HUD inputs and scene for the frame: layout choice, HUD pointer and drags, sub-tick, names, replay label, death-zoom pose), `frame_scene.hpp` (world-facing `FrameScene`, shared with `tools/scene_viewer`), `replay_label.hpp`, `spawn_hold.hpp`, helpers moved with their users (`hud_weapon_keys`, `follow_camera_pose`, `mouse_mode`, `mouse_sensitivity`), `funnel_state.hpp` and `funnel.hpp` (`FunnelState`: team, loadout and spawn picks, remembered spot, map screen, watching, spawn-screen exit; panel actions apply the next frame), `loadout_notice.hpp`, `playback_command.hpp`, `time_scale.hpp`, `death_cause.hpp`, `connect_progress.hpp`.

### app
The shell binary. Binaries: `//src/unbound/app:main` (client; selects the backends by the `render:backend_*` labels) and `:server_main` (dedicated server, links no SDL). `main.cpp` is minimal orchestration by intent.
- Session: `session.hpp` (the per-role thread mains: local / host / joining client), `session_view.hpp` (`SessionViewBuilder`; `SessionView` itself is in `shell:session_datums`), `session_feed.hpp` (view helpers shared with the replay thread; live spooling), `replay_thread.hpp`, `local_death.hpp`, `round_ledger.hpp`, `host_port_mapping.hpp`.
- Scene and HUD building: `preview_overlays.hpp` (`buildPreviewOverlays`, the synchronous form the scene viewer uses; `PreviewOverlayCache`, the client's per-frame part: own path, own beam on the live look, grapple aim), `world_overlays.hpp` (`buildWorldOverlayParts`: uncoloured world overlays; `assembleOverlays`: colours them and merges the frame part), `overlays_worker.hpp` (`OverlaysWorker`: world overlays plus a `BallisticTiltCache` on its own `BackgroundWorker` thread with its own "overlays" profile), `local_knowledge.hpp` (`updateLocalKnowledge`: collects and submits the local side's knowledge, world built only when due), `knowledge_worker.hpp` (`KnowledgeWorker`: `KnowledgeTracker` on its own `BackgroundWorker` thread with its own "knowledge" profile, epochs reset on a map change), `ballistic_tilt.hpp`, `sound_feed.hpp`, `mine_sound_edges.hpp`, `voice_feed.hpp` (a delivered voice line to its chat line and sound event), `voice_samples.hpp` (`loadVoiceSamples` from `sounds/` at start-up).
- Profiling: `live_profile.hpp` (`ProfileInstall`, `LiveProfilePublisher`: the 500 ms live-summary republish shared by main and the four session mains), `step_timing_scopes.hpp` (`recordStepTiming`: `WorldStepTiming` phases as `sim.*` scopes).
- Input and config bridge: `frame_pump.hpp` (polls SDL once per frame into `shell::FrameInputs`, resolves world picks), `binding_resolve.hpp` (config key names to `InputBindings` and `ShellBindings`), `binding_capture.hpp`, `config_menu.hpp`, `cli_args.hpp` (also the first-start guard), `launch.hpp` (also `renderModelShot`: the panel's model shot as a child run); `offscreen_renderer.hpp` (hidden window, ImGui context and 3D renderer for one-off PNGs, shared with `tools/scene_viewer`), `model_shot.hpp` (`--model-shot`: one agent on the viewer stage's pillar, loadout by tokens, in-hand slot, team and flag, rendered to a PNG with a body-frame look-at camera); small pure leaves `window_mode_apply`, `screenshot_writer`.
- Panels: `loadout_screen` (+ `_row`, `loadout_panel_model`), `shell_panels` (name dialog, connecting box, funnel panel, spawn button, tutorial popups).
- Tutorial front end: `tutorial_front.hpp` (`TutorialFrontEnd`: owns the director, its app-state buffer, the `TutorialShell`, the name dialog and the run's config set; `main.cpp` holds at most one and calls `begin`, `channels`, `update`, `dialogOpen`, `publishAppState`, `drawDialogs`). The tutorial itself is the `tutorial` package.

### testing
Test-only support (quantity matchers are in `//unbound/test_support`): `map_fixtures.hpp` (small in-C++ map builders), `net_test_util.hpp`, `equirect_fixture.hpp` (synthetic skybox image).

### dist (top level, no C++)
Packaging via `rules_pkg`. `:data` (maps, default configs, README, the `unbound.portable` marker) builds everywhere and is checked by `:layout_test`; `:windows_bin` and `:unbound_windows_zip` are `target_compatible_with` Windows and take the DLL from `//third_party/sdl3:runtime_dll`. Nothing depends on it.

## Tests and tools outside `src/unbound/`

- `tests/render_sim`: render helpers checked against a real `stepWorld` (a `render` test may not reach physics: `check_structural_deps.sh` assertions 5 and 11). Animation tests that step the world live in `//src/unbound/app`.
- `tests/stress`: many scripted clients against a `GameHost` over UDP (`maps/cave_stress`), writes `stress_report.csv`.
- `tools/scene_viewer/`: the agents' eye. `scene_viewer` (`testonly`) boots the 3D renderer on a scripted scene and writes screenshots; `scene_script.hpp` (pure CLI-to-`SceneScript` grammar); `scene_runner` (no SDL/GPU: builds map and world from a script, steps it) shared with the sandbox-runnable `scene_trace` binary, which writes a plain-text integer-only state trace (format in STATUS "Scene trajectories"); `scenes/*.sh` are canned scripts. `scene_viewer` depends on `app` (`frame_scene`, `session`, `screenshot_writer`), `render`, `ui`, `overview`, `physics`, `world`, `structure`, `common`, `config`, `platform`, `testing`; never `net`/`serve`.
- `tools/logo/`: `make_logo.py` (stdlib only) generates the logo (`docs/art/logo/unbound_logo.svg`, `unbound_mark.svg`) and `src/unbound/serve/logo_svg.hpp` (full logo, mark, glyph wordmark, five nav icons; ids prefixed per SVG); never hand-edit the outputs. Letter, shield and spike rules are in its module docstring. `:make_logo_check_test` (`--check`: outputs current) and `:make_logo_test` (the docstring contract). No C++ deps; `serve` embeds the header, `info_page` reads it.
- `tools/bench/` (`testonly`, no SDL, sandbox-runnable): `bench` runs a scripted scene (the `scene_viewer` grammar) or a replay file headless with the sim and client frame work (`client_frame_work.hpp`: the client's previews path, knowledge on a `KnowledgeWorker`, overlays and tilts on an `OverlaysWorker`, with `--debris` a `DebrisWorker`, all settled after each main frame) under the profiler (threads sim, main, knowledge, overlays, and debris with `--debris`) and writes `summary.json`/`trace.json`; `bench_args.hpp`, `bench_runner.hpp`; `scenarios/*.sh` (skatepark baseline, knowledge, laser, firefight, debris); `compare.py` diffs two summaries (exit 1 on a regression). `tools/profile.sh` wraps a scenario or the game in perf or callgrind with `--config=profile`.
- `tools/info_stats/`: `info_stats` prints `k_suits`, `k_weapons` and the kinematics derived from them (thrust, dash, overcharge, ski layer, ground-effect range) as JSON; the info page's equipment tab and its inline numbers are built from it. Deps `common`, `game`, `kinematics`.
- `tools/arm_layout/`: deterministic `search` binary that produces the utility-arm rows and, with `--hold [--report]`/`--steady`/`--tubes [--suit S] [--report]`, the hold curves and their residuals (`hold_search.hpp`), the steady intervals and the tube rows (`tube_search.hpp`) (tools sit above every module).
- `tools/course_dims/`: deterministic headless probes (`maneuvers.hpp`: probe map, `runScripted` (a per-tick `Controller`, mid-air starts) and `runManeuver` on it, both through the real `GameServer::tick()`, platform flight, disc jump, jet climb, per-suit search); `course_dims` prints each suit's disc-jump and jump-jet reach and jet climb as JSON, the source of the tutorial map's physics-derived distances. Deps server, world, rules (spawn state), common, game, kinematics, state.
- `tools/`: `format_and_tidy.sh` (pre-commit), `run_tests.sh`, `gen_compile_commands.py`, `install_git_hooks.sh`, `shaders/`, `toolchain/`, `windows/`, `docker/` (`Dockerfile`: the portable Linux dev image; `run.sh` runs a command in it; `.devcontainer/` wraps it). `scripts/`: `dependency-graph.sh`, `depgraph.py`, `check_structural_deps.sh`, `unused_deps.py`, `usage_gauge.py` (advisory token spend), `check_docs_refs.py`.

## Data outside `src/`

- `maps/`: one `<name>_source/` per map (JSON + 16-bit PNG), baked into `<name>.fpsmap` by `//maps` genrules. Sources are checked in; `.fpsmap` files are build products (`bazel build //...`). Tools, the browser map editor and `./run_map_editor` are documented in `maps/tools/README.md`.
- `sounds/`: sampled sounds as PCM16 mono WAV (`//sounds:voice_samples`, `voice/*.wav`), a data dep of `app:main`, found via `resolveRuntimePath("sounds")`, packaged by `dist` `:data_sounds`.
- `configs/`: `default.*.cfg` are shared (filegroup `//configs:default_cfgs`, pinned complete by `config/default_config_files_test`); other names are personal and gitignored.
- `guidance/`: the game-design source of truth (human-owned).
