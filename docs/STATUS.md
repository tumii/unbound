# Status quo

Where the code *is* — no history, no rationale beyond what explains the current
shape. For the destination see [TARGET.md](TARGET.md); for open defects see
[ISSUES.md](ISSUES.md); for style see [GUIDELINES.md](GUIDELINES.md).

## Build & run

- **C++20, Bazel (bzlmod), clang-21** pinned in `.bazelrc` (clang-22 has an open
  mp-units regression — do not unpin without checking upstream).
- **Windows build (landed 2026-09-09, PLAN-organize-windows-test; not yet
  compiled on a Windows box — PLAYTEST §BD).** `.bazelrc` is split into
  `build:linux` / `build:windows` under `common --enable_platform_specific_config`
  (Windows: clang-cl, `/std:c++20`, `/O2`, `/clang:-ffp-contract=off`,
  `/D_USE_MATH_DEFINES`, `--enable_runfiles`; machine settings such as
  `--output_user_root` and the disk cache go to `%USERPROFILE%\.bazelrc`, written
  by `tools/windows/setup.ps1`). `platform/socket_windows.cpp` and
  `process_windows.cpp` exist; every socket call site above `platform/` uses
  the `sendBuffer`/`recvBuffer`/`bufferLen` adapters (MAP.md "platform").
  `//maps/tools:ter_to_source_test` is Linux-only. `WINDOWS.md` (repo root) is
  the non-developer tutorial; `tools/windows/{setup,build,play,test}.ps1` are
  the scripts it quotes. Its Stage B run on a real Windows box is also the
  mp-units-on-clang-cl gate that PLAN-packaging Phase 2 waits on.
- **Hermetic SDL3 and shaders** (landed 2026-09-02, design in git history of
  `docs/plans/PLAN-hermetic-toolchain.md`). SDL3 3.4.14 is fetched as an
  `http_archive` and CMake-built by `rules_foreign_cc` 0.15.1 into a shared
  `libSDL3.so.0` (`//third_party/sdl3:sdl3_linux`, backends X11 + ALSA only —
  see ISSUES "Hygiene"); `//third_party/sdl3:sdl3` is a `select` with a Linux
  arm and a Windows arm (`cc_import` of SDL's prebuilt VC zip) and **no
  default**. CMake/Ninja come from `rules_foreign_cc`'s `tools` extension
  (root-module version tags are ignored by 0.15.1, so `MODULE.bazel` names its
  defaults 3.31.8 / 1.13.0). Dear ImGui (`SDL_Renderer` backend for the 2D
  path, `SDLGPU3` for 3D); mp-units (http_archive) for typed physics. Shaders
  are **checked in as SPIR-V** (`render3d/shaders/*.spv`, next to their GLSL);
  `glsl_shader(name, spv)` in `tools/shaders/shader.bzl` embeds them via the
  host `//tools/shaders:embed` (golden-tested) as `k_<name>_spv[]`. The build
  never runs `glslc`; after editing a `.vert`/`.frag` run
  `tools/shaders/recompile.sh` (needs `glslc` on PATH) and commit the `.spv`;
  `recompile.sh --check` fails naming any stale one.
- `bazel build //...`, `tools/run_tests.sh` (since 2026-09-29, PLAN-test-and-deps-hygiene
  `eebef38`: `bazel test //...`, then the manual `//:smoke` stage holding the wall-clock
  `collision_performance_test`, which `//...` no longer runs; stops after a failing first stage),
  and `scripts/dependency-graph.sh --check` (package-graph rules + structural `bazel query`
  assertions + `scripts/unused_deps.py --check`; part of every merge since the 2026-09-03 re-cut —
  MAP.md "Dependency direction"). The wrapper stops at the 11 pre-existing disallowed render
  edges before reaching the later stages, so run `python3 scripts/unused_deps.py --check` directly
  until those are fixed. `unused_deps.py` reports first-party deps none of whose headers a target's
  files include, minus `scripts/unused_deps_allow.txt` (each line with a reason: link-only `:sim`
  deps of simulation runners, symbols used without an include, umbrella re-exports); it cannot see
  free functions or templates reached transitively (module docstring "limits").
  Run the client via `./play` from the repo root. Lint/format run via the pre-commit hook — do not run
  clang-format/clang-tidy by hand. `.bazelignore` excludes `.claude`: agent
  worktrees live under `.claude/worktrees/` and carry their own `bazel-*`
  convenience symlinks into the output base, which made `//...` fail to load
  packages and fake a red tree.
- **Two binaries**: `//src/unbound/app:main` (the client — game, listen-server,
  browser launcher, config panel) and `//src/unbound/app:server_main` → the
  **dedicated headless server**, which links **no SDL, no ImGui, no shaders**
  (`bazel query 'somepath(//src/unbound/app:server_main, //third_party/sdl3)'` is
  empty, and `ldd` on it names only libstdc++/libm/libgcc/libc — keep both
  true). It is a thin `main()` over the same `runDedicatedServer` in the
  SDL-free `app:session` that the client's `--serve` runs, so the two serve
  identically. The client keeps `--serve` so the launcher's "start a server"
  button is unchanged. Run it with
  `./bazel-bin/src/unbound/app/server_main [--port N] [--config <name>]`; it takes
  the same config/map resolution as the client and runs until killed.
- **Per-structure colour, grid and outline** (landed 2026-09-13 `b955180`,
  PLAN-structure-style; design in git history of
  `docs/plans/PLAN-structure-style.md`; PLAYTEST §BJ). `world/structure_style.hpp`
  `StructureStyle` (fill, grid, outline RGBA) on `GameMap::structure_style`
  (manifest `structure_fill_color` / `structure_grid_color` /
  `structure_outline_color`) and per `StructurePrimitive::style` (per-structure
  `fill_color` / `grid_color` / `outline_color` override), baked into `.fpsmap`
  (dev format, all maps rebaked by `bazel build //...`), exported and
  round-tripped by the browser editor. Defaults: bright grey fill, a faint darker
  1 m world x/y grid mixed in before lighting (so it stays darker on shaded
  faces), no outline; the old wall z-lines are gone (developer decision).
  `render/structure_mesh` emits `StructureVertex` (40 B: position, normal, four
  per-face crease-edge distances) and one `StructureBatch` per structure;
  `structure.vert`/`structure.frag` draw the grid and a crease outline with a
  screen-space floor (`max(k_min_line_width_mm, fwidth · 1.25 px)`, per
  component, smoothstep AA) so it never dashes at range; `StructureRenderer`
  draws one indexed range per run of equal style (`mergeStructureBatches`).
  Developer round `a03cacc` (2026-09-13): the grid is drawn in each structure's
  own frame (a yawed deck's lines follow its edges, a pipe gets axis lines and
  1 m rings) from a structure-local vertex position, and the default grid is
  only ≈7 % darker than the fill.
  `rolling_hills` sets a neon purple outline. Scene viewer `--box-style
  <fill>,<grid>,<outline>` styles the `--box` cube. Art critic 2026-09-13 (two
  rounds): outline continuous at 20 m and 1080p, grid polarity right, override
  demonstrated; leftovers in ISSUES "Structure style leftovers".
- **Layer style and map orientation at bake** (`d5a967b`, PLAN-improve-maps-again,
  design in git history of `docs/plans/PLAN-improve-maps-again.md`). Every
  `MapLayer` carries a `LayerStyle` (`world/layer_style.hpp`: fill, grid and
  height-line RGBA; defaults reproduce the old grey look bit for bit) that
  travels through `.fpsmap` and is pushed per layer by `TerrainRenderer`
  (`TerrainFragUniforms`/`makeTerrainFragUniforms`, `terrain.frag`); the 2D
  backend, minimap and structures keep their fixed greys. Manifests take
  `fill_color`/`grid_color`/`height_line_color`, `flip_x` and
  `rotate_quarter_turns`; `bakeMap` applies `transformMapOrientation` (grid,
  normals, structures, zones, polygon winding, `width_m`/`depth_m` swap,
  skybox yaw +90·k) so every classic map has team 1 south and team 2 north.
  `maps/tools/ter_to_source.py`: `spawn_boxes` (behind the flag, ≥ 50 m,
  a quarter of base-to-base deep, `--rezone` rewrites an existing manifest),
  T2 bridge interiors become deck blocks, `.mis` interior yaw is negated
  (mission angles are CW). The eleven classic maps carry per-map colours and
  the art-critic's placements (`docs/audits/2026-09-06-placement.md`): exact
  T2 interiors with per-object sizes, T1 copies without bridges, `_ta` bases
  moved to their real sites (katabatic_ta pending), arx_novena_ta a
  point-symmetric aqueduct pair; `rolling_hills` green grid/brown lines,
  `cave` triangles south/north.
- **Map assets are build products, not checked in.** `maps/<name>_source/` (JSON
  manifest + 16-bit PNG layers) is the source of truth; `//maps` bakes it with
  `map_compile`. Tests take the baked output as a data dep, so they always run
  against the geometry the source describes. Both binaries resolve the map
  through the run-tree search below, so materialize them once after a source
  change:
  `bazel build //...`
  (`/maps/*.fpsmap` is gitignored). `map_compile`'s visibility is limited to
  `//maps` so its stb/json deps stay out of the game graph.
- Modes: `./play` (local), `--host`, `--connect IP [--port N]`, `--serve`
  (dedicated headless server), `--configure` (browser launcher). Argv parsing
  is `app:cli_args` — dependency-free, unit-tested, and shared by both
  binaries; `app:launch` (the panel's child-process spawner) is client-only.
- **`src/unbound/platform/` is the OS seam**: every platform-specific call in the
  codebase lives behind `socket.hpp` (+ the `socket_types.hpp` data leaf),
  `process.hpp` and `paths.hpp`. One header, one implementation `.cpp` per OS,
  chosen by a Bazel `select()` on `@platforms//os` with **no default arm**, so
  an unsupported target OS fails at analysis naming the missing file. No
  virtual shim interface and no `#ifdef` above the package. Only the POSIX arm
  exists today; a Windows arm is purely additive.
- **Assets resolve relative to the executable**, via
  `platform::resolveRuntimePath`: `<exe_dir>/<p>`, then `./<p>`, then a
  compiled-in `UNBOUND_INSTALL_PREFIX` (empty by default). First match wins; no
  match returns `<p>` unchanged, so a first run still *creates* `configs/` in
  the working directory. This is why an unzipped tree works from any CWD **and**
  why `./play` from the repo root still finds `./maps` (the `./play` symlink
  resolves into `bazel-out`, which has no `maps/` beside it, so it falls to the
  CWD arm). Config keeps its own chain **in front**: `--config-dir` >
  `UNBOUND_CONFIG_DIR` > the resolved `configs`.
- **`physics` dep split** (`:types` = data/interface headers, `:sim` = the
  kernel `.cpp`s; the `:physics` alias was deleted 2026-09-03 and the two
  projectile accessors below moved into the constexpr
  `physics/projectile_properties.hpp`, so `render` and `audio` are on `:types`
  now — the rest of this entry is history): every SDL-gated
  target (`render`, `input`, `app:hud_overlay_tuning/suit_render/
  hud_overlays/entity_effects/view_cameras/main`) is now on the minimal dep.
  `render` and `audio:sound` stayed on `:sim` — both call
  `physicsPropertiesForProjectile`/`yieldPropertiesForProjectile`, declared in
  `:types`' `projectile.hpp` but defined in `projectile.cpp` (a `:sim` source),
  so the linker requires the kernel lib even though the call sites are pure
  data lookups. `bazel query 'rdeps(//src/..., //src/unbound/physics:sim)'`
  therefore still lists app-layer targets (`main`, `hud_overlays`,
  `entity_effects`, `suit_render`, `view_cameras`, `session`, ...) —
  transitively through `render`/`audio:sound`/`server`, not because they call
  the kernel directly.
- **`layering_check`**: a `cc_test` that includes `gtest/gtest.h` should declare
  `@googletest//:gtest` directly. Mostly done, but **seven targets still do
  not** (re-checked 2026-08-15): `core:interp_test`,
  `client:remote_projectile_reconstructor_test`,
  `client:remote_explosion_feed_test`, `net:reliable_events_test`,
  `world:region_test`, `world:map_compile_test`, `render_api:renderer_test`.
  They build today (the dep arrives transitively through `gtest_main`), so this
  is convention drift, not breakage. The feature
  itself is **not** on in `.bazelrc` — even `//src/unbound/physics:types` alone
  fails under `--features=layering_check` because `fmt` (pulled in via
  mp-units) doesn't declare its own transitive STL includes as a module; that
  needs a hermetic/patched `fmt`, out of scope without touching third_party.

## What works today

**Keyframed utility arm, hanging weapon arms, 5-segment carrier pairs** (landed 2026-09-29
`110137f`, PLAN-utility-arm-rig; design in git history of that plan plus run log
`docs/reports/2026-09-28-arms-view-series.md` D13, O5–O8; PLAYTEST §EO). Supersedes the utility-arm
and pair parts of "Carrier arms" below.
- Utility arm: 250/250/500 mm, radius 35 mm on every suit, posed by forward kinematics from named
  keyframes (`pose:arm_rig`, `armPose`); FABRIK, z-bands and the idle-railgun drop are gone. The
  throw winds up to fling-ready, swings to the release, which lands on `throwOrigin` on the tick the
  grenade spawns, then follows through and returns via fling-ready. Placing items are held into the
  view by their top-rear edge. Flags within reach are reached for, pulled in over 300 ms from where
  they stood (`FlagState::grabbed_at`/`grabbed_from`, snapshot v53) and carried behind the head.
  The throw point moved (sim change, kernel hash re-pinned).
- The arm-slot railgun and the heavy's large weapon hang from a two-segment arm (250/250) and are
  gripped along their underside when fired; the grip is out of reach at steep downward aims on
  medium and heavy (O5).
- Carrier pairs: 5 short segments (lengths by rule: light 120, medium 160/170, heavy 210/220 mm),
  rests central behind the pack (superseded by PLAN-weapon-stow-and-equip, see below), a hand-over to the right hand at the flank,
  a deterministic reach-hint search that keeps pairs off the torso and the other rest box (except
  the medium default loadout, O6). Idle hang angles by rule: light 35°, medium 60°, heavy 50°.

**CTF overtime** (landed 2026-09-28 `5ae87a1`, PLAN-ctf-overtime; design in git history of that
plan; PLAYTEST §EN)
- Server key `ctf_overtime_min` (server section, -1..600, default 5): -1 = sudden death without a
  clock, 0 = no overtime, N = sudden death of N minutes; `ModeRules::overtime_min`, set only by
  the CTF preset and key (`/mode ctf` applies the configured value).
- A CTF clock that runs out on a tie starts sudden death (first capture decides; a timed one that
  runs out tied is a draw). A clock that runs out while a deciding flag is carried continues
  without a clock until no deciding flag is carried, then decides again (a tying capture starts
  sudden death once). Rules in `server:overtime`, state in `GameServer::overtime()`.
- One-shot `MatchEventKind::k_overtime` ("OVERTIME" banner, not in the event log);
  `MatchStateData::overtime` on the wire (snapshot v52); the score box reads `overtime m:ss` or
  `overtime` (`render:score_clock`). A joined client's score row can lag the banner by up to
  2 s (match state rebroadcast interval).

**Grapple aim help and the marker turret** (landed 2026-09-28 `f6414c0`, PLAN-arm-aim-aids;
design in git history of that plan plus run log `docs/reports/2026-09-28-arms-view-series.md`
D7, D8, D10, D11; PLAYTEST §EM)
- Grapple aim (`preview:grapple_aim`, `render::GrappleAimOverlay`): while the grapple charges, a
  faint grapple-coloured shell of the grapple's reach and an orb at the exact point a release
  would grab (grapple colour: holds; grey: ground, won't hold; none: miss). Local only.
- Marker turret (`ArmItem::k_marker_turret`, `DeployableKind::k_marker_turret`,
  `weapon::Marker`): placed like the protector; `stepMarker` locks a laser onto the nearest
  visible live, non-spawn-held enemy within 100 m under turret turn limits (`turnYawLimited`,
  shared with the protector); `marked_agent` on the wire (snapshot v51). Every client draws the
  beams (`markerTeamColor`); the owner's team also sees the marked enemy's path tube, starting
  outside its body (none while it stands).
- Fixes (PLAN-marker-turret-fixes merged 2026-10-01 `f5cc1a0`; design in `git show f5cc1a0^1:docs/plans/PLAN-marker-turret-fixes.md`; run log D29, D30): `turnYawLimited` lands exactly on the target and zeroes the rate when the target is within this step and brakes on the step-ahead error (protector and marker; no dither, no sweep past); `stepMarker` sets `tracked_agent` and a beam is drawn only while it tracks (snapshot format 57); a placement whose solid overlaps any live deployable (`placementBlocked`, any kind, owner or team, the replaced own protector excepted) places nothing and refunds the pouch slot; a lean snapshot's deployables are adopted by the client (they were overwritten by the predicted ones, so joiners learned of deployables only from full snapshots). Kernel identity hash `0x8ec29a4db18edd3a`. PLAYTEST §GH.
- Turrets cost grenade slots per unit (`grenade_slots_per_unit`; marker 1/2/2, protector 0/0/1
  per light/medium/heavy); live placed items hold their pouch slot until destroyed, also across
  respawns. The marker arm grabs, returns and captures flags (`armCanHandleFlag`, developer).
- Laser cast shared by sim and preview: `physics:sim` `castLaserRay`.
- Compact marker (PLAN-marker-compact merged 2026-09-30 `ab0e66b`; PLAYTEST §FP): a 30×30×20 cm box
  (`deployableHalfExtents` 150/150/100 mm) with a 5 cm team-coloured emitter ball resting on its top face
  (`k_marker_emitter_radius_mm`), no barrel; `markerEmitterPoint` is the ball centre and both the sim ray and the
  drawn beam start there. `render::deployableShieldShellBox` computes the shield shell for box, mine and
  marker (the marker's shell encloses the ball). Kernel hash `0xb0540d2aef9c76f1`.

**Third-person view ports, a ski dish, a crosshair per projectile family** (landed 2026-09-28
`5422e54`, PLAN-ego-view-polish; design in git history of that plan plus run log
`docs/reports/2026-09-28-arms-view-series.md`; PLAYTEST §EL)
- Three third-person ports (graphics `third_<n>_{enabled,distance_m,height_m,side_m}`, live;
  defaults: centre 3.0 m back 0.6 m above the head, left and right shoulder 2.5 m back, 0.2 m
  below the head top, 1.0 m to the side). Z cycles first person and the enabled ports; four
  unbound direct keys (KEYS). The wheel scales every port with one shared factor. Following
  spectators use the same cycle (`spectate_view` is the only view state). Scene viewer
  `--camera third --third-port N` (ignores `--distance`).
- Since PLAN-ski-dish-and-disc-glow (`0785930`, 2026-10-01): the dish blends its shape and axis toward the target over ~50 ms (`approachSkiDishShape`, `SkiDishHoldEntry::shown`), tilt stays per frame; discs and shurikens draw a shaded body (`k_disc_body_shade`) with a translucent halo ring (`discHaloPose`, glow `k_glow_disc_halo`), and the disc trail is dimmed (`k_disc_tracer_alpha_scale`). PLAYTEST §GM.
- Ski dish (`render:ski_dish`): a translucent spherical cap under a skiing agent, 4r round when
  skiing omnidirectionally, 6r × 2r along `AgentBody::ski_axis` when steering (an axis without
  sign, on the wire since snapshot v50), tilted to the ground, a structure face or a wall;
  replaces the opaque ski glow in 3D and 2D (2D: a slice profile). It is lifted out of the
  terrain at 17 sample points by up to rim height + 30 mm (a deviation from the plan, reviewer
  G1). It follows `body.skiing` (start-of-tick contact, so false on landing ticks), with a render-side hold of 100 ms plus a 50 ms fade per agent (`3854e1d`), so it does not blink.
- Default crosshairs: disc, shuriken (box + dot), impaler (box + centre line), bolt (impaler EX),
  grenade/thumper ladder, mortar (`kind:mortar`, longer, thicker ladder), railgun, default.

**Folding impaler limbs, a strapped sword stub** (landed 2026-09-28 `fbc98e0`,
PLAN-folding-weapons; design in git history of that plan; PLAYTEST §EK)
- Impaler limbs are pairs of half-limbs hinged on the spine. `weaponOpenFraction` opens them on
  the switch in, folds them back along the spine on the switch away and at rest, and folds them
  in over the first 20 % of a magazine reload and out over the last 20 %.
- Every rest (small, medium, large, forearm straps) uses `weaponFoldedHalfExtents`; the hands
  grip the impaler's spine (`weaponGripHalfExtents`) on the sidearm, small and medium carriers.
- The sword is strapped as a 200 mm stub and extends to full reach over the first 20 % of the
  swing (`meleeBladePose`); the swing trail keeps the full sim-range arc (`meleeBladeReachPose`).
- 2D draws the fold but, as before, shows no limb length (only the forward/up face).

**Carrier arms, back and forearm rests, a human-sized utility arm** (landed 2026-09-28
`b26d6ba`, PLAN-weapon-carrier-arms; design in git history of that plan plus run log
`docs/reports/2026-09-28-weapon-holding.md` D2–D6; PLAYTEST §EJ)
- `modelling:suit` `CarrierArms`/`CarrierRests` replace the idle mounts: a thin small pair and a
  medium pair (3 segments) on the pack's sides, one large arm (2 segments) on its top left,
  present per the suit's capacity. Small and medium weapons rest upright behind the pack, muzzle
  up, top faces toward each other; the large weapon lies back over the left shoulder; the
  sidearm and the sword are strapped along the right / left forearm (sword pointing back).
- `pose:carrier_arm` `carrierArmPoses`: pairs hold a resting gun at its bottom and muzzle end,
  carry it to the hands during a switch, let go and fold flat once it is held (developer
  decision), and take it back on a switch away; the large arm never lets go. Drawn in 3D for
  every agent and view (`addCarrierArms`); the 2D view does not draw them.
- Utility arm derived from the body: segments 190/240/270 mm, radius 4/5 of the human arm, root
  right of centre on the heavy; the throw release point moved in (grenades spawn 18/40/60 cm
  lower; kernel hash changed); the idle arm-slot weapon is gripped 1/5 along its box.

**Weapons held in the hands, fired by their carrier, pivoting at the shoulders** (landed
2026-09-28 `89b8fdd`, PLAN-held-weapon-poses; design in git history of that plan; PLAYTEST §EI)
- `//unbound/game:loadout` `carrierClass`: each carried weapon rides one of the suit's carriers
  (sidearm, small, medium, large; melee; arm), largest first, smallest fit. Rounds leave the
  carrier's mount (fire-by-carrier): a medium weapon on the heavy's large carrier fires from the
  left shoulder. New `FiringMount::k_sidearm`: the right hand stretched forward.
- `firingPoint` turns every non-throw mount about the line through both shoulder joints (level
  aim unchanged); `k_throw` stays eye-rigid. Kernel hash changed. Insets re-derived under the
  pivot (chaingun S/M/L 70/200/250, disc S/M 80/180, shuriken S/M 60/160, grenade launcher
  S/M 20/110 mm); the clearance contract ranges over carriers and excludes the holding arm parts.
- `pose:human_arm` `humanArmPoses` (two-bone IK, `solveTwoBone`): right hand on the grip (rear
  third of the bottom face, wrist one hand radius below), left hand steadying under the left edge
  or ready, left arm stretched along the aim for large and arm weapons, left hand on the sword
  while swinging, linear blend during a switch. `posedBodyPartPoses` draws them in 3D and 2D
  third person; first person draws the ego's elbows, forearms and hands (body model only). The
  sword runs from the left hand to the unchanged reach tip.

**Trajectory tube (C) and marker laser (V)** (landed 2026-09-28 `c70d6c4`,
PLAN-trajectory-preview; design in git history of that plan; PLAYTEST §EH)
- Holding C shows the ego's next 2 s as a translucent tube of capsule radius along the capsule
  centre, predicted by the real `step()` with the frame's held controls (`preview/trajectory.hpp`;
  no other agents, projectiles, grapple tether, collisions or damage in the prediction).
- Holding V shines a beam in the ego's effect colour from the wrist laser box on top of the left fist
  (`wristLaserPoint`, PLAN-wrist-laser) to the first agent or solid on the eye ray (1 km since PLAN-ski-lock-lean-and-laser-range `8101184`, was 500 m); a hit
  agent's path draws as a tube from controls inferred from its state (jet/ski/attach flags, no
  direction keys). Networked since PLAN-wrist-laser (see below): other players see the beam. Both keys hold by default;
  `trajectory_preview_toggle` / `marker_laser_toggle` make them toggles. 3D only.
- `app:preview_overlays` `PreviewOverlayCache`: at most one prediction per shown path per tick.
  Scene viewer `--predict <i>` (agent i's path from its scripted keys) and `--laser`.

**Rounds leave the drawn barrel; the aim point is replicated** (landed 2026-09-28 `b5a2f53`,
PLAN-weapon-muzzle-alignment; design in git history of that plan; PLAYTEST §EF)
- One aim model for sim and both renderers (`physics/weapon_pose.hpp`): `WeaponAim` = frame
  (eye → aim point) + target; the held box points from its muzzle anchor to the target
  (`roundDirection`), rounds leave `muzzlePoint` toward the target. Remote agents are posed with
  `weaponAimOf`; the side-view peer's gun now follows its cursor for everyone.
- Steep aims (PLAN-steady-aim-frame, merged 2026-09-29 `8096fea`; design in the plan's git
  history): for an aim point more than 75° above or below the eye the frame's heading blends
  (smoothstep, 75°..85°) from the target's azimuth to the view yaw along the shorter arc, and the
  elevation is capped at 89° (`k_aim_frame_*` in `sim_constants.hpp`; the first-person pitch limit
  is tied to it by a static_assert). The one discontinuity is a steep target exactly behind the view
  yaw: side view (view yaw along the slice) hits it when the cursor is steeply up or down behind
  that direction (ISSUES "Steady-aim-frame leftovers" (a)). Near vertical (> ~87.4°) the weapon and
  firing bases (`firingPoint`, `muzzlePoint`, the held and grapple boxes) take
  their roll from the frame's heading via `detail::aimBasis(aim_dir, heading)` instead of world +x,
  so the gun's roll no longer depends on the world yaw; these are sim spawn origins too.
  `buildFrameScene` moves `look.aim_target` by the same whole-mm offset as the sub-tick position
  blend (bots, remotes, follow target). The own body in first and third person is posed with
  `weaponAimForLook(state, pick, look_heading_yaw, look_view_pitch)` toward the crosshair point
  picked on the drawn frame's own camera (`crosshairPick`, since `5400b88`), so the viewmodel stays
  fixed to the camera between ticks; side view and 2D keep their own picks.
- `PlayerControls::aim_target` (optional, on the wire every tick) replaces the intents field;
  `step()` copies it to `AgentLook::aim_target`. Wire/snapshot version 49 (presence byte + point).
  Unset → 1 km along the view (`effectiveAimTarget`).
- `modelling:weapon` `weaponMuzzles`/`weaponMuzzleAnchor`: chaingun L (two cluster ring tops) and
  shotgun (two barrels) alternate per shot by the author's spawn count (`muzzleIndexForShot`), no
  new state. Per-weapon `forward` insets keep every legal suit/weapon pair clear of its own body
  at pitch 0…+45° (`weapon_clearance_test`); chaingun_m 130, chaingun_l 110 mm, others ≤ 100.
- The stored projectile velocity is rounded to whole mm/s per axis (documented bound in
  `spawnFromBasis`). Scene viewer aims from the eye; scenes `weapons_h_chaingun_l_alternate.sh`
  (top camera), `weapons_i_near_target_side.sh`.

**Mortar arming** (PLAN-mortar-arming merged 2026-10-01 `690ce09`; design in the plan's git history): the mortar shell arms at 0.5 s (`weapon::Fuse::arm_delay`, `ContactRule::armed`) and bounces for 1 s; an unarmed shell that touches an agent deals its kinetic direct-hit damage, bounces off and keeps flying (no blast); restitution 0.15 (0.75x). Simulation change: replays with a mortar fired inside the new windows play differently. The CSV mortar row ("explodes on impact after min 2s") is for the developer to update. Unconfirmed by a human: PLAYTEST §GE.

**Death debris** (PLAN-death-debris merged 2026-10-01 `6b5e2a3`; design in the plan's git history, `git show 6b5e2a3^1:docs/plans/PLAN-death-debris.md`; run log D24, D26): a suit that leaves the world (killed, kicked, spectated) breaks into its drawn parts (body parts plus palms, `render/debris.hpp`), thrown by the blast that killed it and by its own momentum, tumbling, bouncing and coming to rest on terrain and structures (rest only after a mostly downward hit; no piece ends inside a solid), held 3 s and faded over 2 s. Renderer only, per renderer, never in the simulation or on the wire. Graphics setting `death_debris` (default on, live). Pictures `/tmp/unbound_sv/death-debris/` (`after_r3` and `r3_*` are the merged state). Unconfirmed by a human: PLAYTEST §GD. Since PLAN-2d-capsule-world (`a9cc4e4`) the 3D backend only.

**The 2D slice view is a capsule world** (PLAN-2d-capsule-world merged 2026-10-01 `a9cc4e4`; design in `git show a9cc4e4^2:docs/plans/PLAN-2d-capsule-world.md`): the 2D backend draws every suit as its capsule whatever `suit_model`, with weapon boxes, arm-held box, held placeable, utility arm, gripper and grapple at zero `BodyMotion` (weapons float, no carrier or human arms); no body parts, hands, wrist laser box, death debris or body-motion hold in 2D (`suit_model`, `body_motion`, `death_debris` are 3D only). The compass is hidden in every slice frame (2D, and the 3D backend's side view), like the minimap (`render::hudElementSceneGateOk`, public). Not photographable (the scene viewer is 3D only). Unconfirmed by a human: PLAYTEST §GP.

**The body moves** (PLAN-body-motion merged 2026-10-01 `37a7a34`; High pair; design in the plan's git history, `git show 37a7a34^1:docs/plans/PLAN-body-motion.md` with its decision block; run log D15-D20): the head follows the look further than the torso; the upper body bends at the waist toward the look both ways (15 degrees at straight down, 12 at straight up; the abdomen takes 45 % of the bend so the waist stays closed); skiing crouches the body (110 / 160 / 170 mm) with bent knees and planted feet; airborne the body leans into horizontal flight about the shoulders (up to 15 degrees at 20 m/s) and rolls toward sideways travel; smoothed per agent in the renderers (`animation/body_motion_drive.hpp`). The simulation, muzzle, held gun and camera do not move with it. Graphics setting `body_motion` (default on, applies live; off = the upright body of before, pixel-identical). With it on, the right hand holds the grip at every pitch -89..+89 for every hand-held gun but the ball launcher (steep-aim degradation D9 lifted); the left steadying hand lets go beyond documented per-suit ranges (`humanArmPoses` "Steadying ranges"; the heavy loses it on several guns above +47..+72). Pictures `/tmp/unbound_sv/body-motion/` (`after_r1` is the merged state). Unconfirmed by a human: PLAYTEST §GC.
**Feet step, bodies lean onto faces** (PLAN-stride-and-surface-lean merged 2026-10-01 `8931a30`; design in the plan's git history, `git show 8931a30^1:docs/plans/PLAN-stride-and-surface-lean.md`, deviating by run log D25: a side step keeps each foot on its own side of its rest place, `bodyMotionTarget` shortens the half step by `1/sqrt(1+3c^2)`, and `walkLookScale` tapers stride, lift and `walkDrop` to 0 between +50..+62 and -83..-87 degrees of look so promises A and D hold for walkers): a grounded suit on foot strides with the travel direction (stance feet do not slide), lowers its body by `walkDrop` while walking, and a suit riding a wall or structure face leans its feet toward it; presentation only, obeys `body_motion`. Since `3ba1e3e` (D31) a suit on a walkable structure top strides as on terrain (`walksOnFoot`) and the cadence never exceeds the untapered stride's (inside the look taper the stance foot moves with the body at (1-k) of ground speed). Known: feet do not follow slopes. Pictures `/tmp/unbound_sv/stride/r3/`, `r4/`. Unconfirmed by a human: PLAYTEST §GG.

**Limb bones roll with their hinge** (PLAN-limb-hinge-roll merged 2026-10-01 `4a8ac19`; design in `git show 4a8ac19^2:docs/plans/PLAN-limb-hinge-roll.md`, amended by run log D42): upper arms, forearms, thighs and shins take their axes from `detail::limbFrames` (`animation/skeleton_frame.hpp`): both bones of a bent limb share the hinge `unit(cross(d_a, d_b))`, continuous while bent (the plan's per-pose sign flip toward the rest hinge is gone, D42: real arm poses crossed it 51 times in a probe); below `k_limb_straight_sine` the side comes from the rest hinge (the roll may jump there). Joint positions are unchanged; mesh facets and boot thrusters can differ by pixels. Prerequisite for PLAN-deep-plates.

**(Superseded by "Thruster orbs" below: housings, `thrusterAim` and the 60° cone are gone.) Gimballed thruster pods** (PLAN-thruster-pods merged 2026-10-01 `6d37528`; High pair; design in `git show 6d37528^2:docs/plans/PLAN-thruster-pods.md`): thrusters are pods (a faceted ball with a bell, seated in a collar socket) instead of nozzles in the pack: light/medium shoulder pods on the pack's top corners, the heavy's top and flank pair over each corner, mains under the pack in a V (the heavy has a raised set on the rear face), boot pods on the medium's and heavy's shins and the heavy's ankles (`ThrusterRole`, `ThrusterLayout`, `derivedThrusters`, `thrusterBone`, `k_max_thrusters` 16; light 4, medium 8, heavy 16 pods). Each pod aims its exhaust within its role's range (`thrusterAim`: mains never fire forward, shoulder pods carve out forward-down, the heavy's top pods stay dark going up) and idles at its rest axis; `exhaustClearsBody` checks every firing axis clears the body and other pods (axis only, criterion 4). Flames are cones from the outlet at the outlet disc's width (round 2; the dash flash is the same cone, whitened). The pack and shins lost their nozzles; pods and sockets are flat-lit. Presentation only, no sim change. Pictures `/tmp/unbound_sv/thruster-pods/r3/`; scene `tools/scene_viewer/scenes/thruster_pods_a.sh`. Unconfirmed by a human: PLAYTEST §GT. Superseded by PLAN-plate-redesign-second-pass `6a4dd0f`: orbs in cups, and the role wedges replaced by the per-pod clearance table with a 60° cone (see the suit-model paragraph).

**Every robot-carried gun rides a rail** (PLAN-weapon-arm-rails merged 2026-10-04 `80092c6`; High pair; design in `git show 80092c6^2:docs/plans/PLAN-weapon-arm-rails.md`, amended by the developer's decisions in run log `docs/reports/2026-10-04-thruster-housings-series.md` O2, D3, D4): the carrier decides, not the weapon (`carrierRidesRail`): every gun on `k_arm` or `k_large` (railgun, side-arm guns in the arm slot, medium guns on the large carrier) has no trigger box but a rail, and the grapple launcher is drawn with a rail; an impaler's rail is its folded bottom limb. The utility arm and the large arm share one rule, `railArmPose` (`animation/rail_arm.hpp`): claws on the rail at a preferred slide, body-fixed elbow hint (β 30), soft reach band (claws ≤ 7.4 mm off the rail near full stretch). The gun path is unchanged, but its roll turns steadily over the draw (`detail::rollingWeaponBlend`; the old ~150° flip in ~30 ms is gone). `armPose` and `carrierArmPoses` state promises and measurements separately (yaw 0, 10 m aim); named failures (arm into gun mid-draw, small arm-slot guns and the medium/heavy grapple out of reach at level aim, heavy impaler S not held at rest) wait for the modelling redesign pass (ISSUES "Weapon-arm-rails leftovers"). Pictures `/tmp/unbound_sv/weapon-arm-rails/` (`r0`–`r3`); scenes `rails_a`…`rails_g`. Unconfirmed by a human: PLAYTEST §HF.

**Large weapons ride a rail** (PLAN-large-weapon-rail merged 2026-10-01 `2b12a6a`; High pair; design in `git show 2b12a6a^2:docs/plans/PLAN-large-weapon-rail.md`; run log D7, D9): `k_large` weapons have no trigger box but a flat rail under the gun along the whole grip (`weaponRail`, 80 x 20 mm section), drawn by both backends as a weapon part. Whenever the heavy's large slot holds a `k_large` weapon its large arm ends in static claws clamped round the rail (`railClaw`, `railClawPose`, never curl or open) instead of the hand gripper; at rest they sit at the rail's front end, drawn at its rear third, and the gun slides through them on the draw (`railClawAnchor`, `carrierArmPoses`). Both human hands are free with a large weapon (D1 of the plan). A smaller gun on the large carrier keeps trigger box and hand (pictures byte-identical to before). Reach: the rest anchor and the drawn anchor are reached at level aim for every `k_large` weapon; below 0..−30° (disc, shuriken, impalers below 0°) the claws sit a few cm off the rail's rear (accepted, ISSUES). Hanging clearance: the rail only has to not overlap a stow (developer 2026-10-01; ~1.56 mm from the chaingun M medium stow on the heavy), gun boxes keep 10 + 10 mm; claws and arm stay ≥ 68 mm from every stow (probe). Pictures `/tmp/unbound_sv/large-weapon-rail/` (`left_side/` shows the slide). Unconfirmed by a human: PLAYTEST §GS.

**A movable rig** (PLAN-movable-rig merged 2026-09-30 `07ef98a`; High pair; design in the plan's git history, `git show 07ef98a^1:docs/plans/PLAN-movable-rig.md`): every presentation pose (arms, arm rig, swing keys, hands, grippers, carrier arms, weapon rests, held flag, body parts, thrusters) takes a `BodyMotion` (`animation/body_motion.hpp`: root pitch and roll, torso pitch, head pitch; default zero) and follows the torso skeleton's chest, pelvis (hip swing keys), head or shin; the held gun, muzzle, throw point, grips, laser target, pole and bar, forearm-rest rule and melee blade stay world-referenced. No caller passes a non-zero motion yet (PLAN-body-motion is the first); with zero motion 224 scene-viewer pictures are byte-identical to before.

**Grippers on the robotic arms** (PLAN-robot-grippers merged 2026-09-30 `da822bf`; design in the plan's git history, `git show da822bf^1:docs/plans/PLAN-robot-grippers.md`): the ball at the end of each robotic arm is replaced by a gripper: a hub with two fingers and an opposed thumb (two segments each) on the utility arm and the large carrier arm, a two-jaw clamp on each small and medium carrier member (`modelling/suit/gripper.hpp`, `animation/gripper_pose.hpp`). Grips per state: open, cradle (idle, grenade and deployable windup) and closed on what the arm holds; `CarrierArmPose::holding` says when a carrier member is on its gun. Arm and held-item poses are unchanged. 3D draws every gripper, 2D only the utility arm's (2D never drew carrier arms). Pictures `/tmp/unbound_sv/grippers/` (`close/` has the 1.8 m close-ups). Unconfirmed by a human: PLAYTEST §GA.

**Guns clear the body at every pitch** (PLAN-steep-aim-standoff merged 2026-09-30 `a6a594f`; High pair; design in the plan's git history, `git show a6a594f^1:docs/plans/PLAN-steep-aim-standoff.md`; run log D9, D14): the hand and side-arm firing points gain a forward standoff that grows with the square of the aim's vertical component (`firingSteepStandoff`, `physics/weapon_pose.hpp` `firingPoint`), so no hand-held gun enters its own body from -89 to +89 degrees; level aim is unchanged (pixel-identical). Simulation change: at straight up or down the muzzle moves by a few hundred mm (disc jumps and straight-up shots); kernel hash re-pinned; replays recorded before it break. Accepted degradation (D9) until PLAN-body-motion criterion 12: the right hand holds the grip only over [-80, +89] (pistol, shotgun) and [-79, +52] (thumper) on the side-arm carrier and [-80, +76] on the small and medium carriers; the heavy's left hand lets go of the chaingun M at +60; the ball launcher is outside the reach contract. Pictures `/tmp/unbound_sv/steep-aim/`. Unconfirmed by a human: PLAYTEST §FZ.

**Human hands** (PLAN-human-hands merged 2026-09-30 `0d89b5b`; High pair; design in the plan's git history, `git show 0d89b5b^1:docs/plans/PLAN-human-hands.md`; run log D10, D12, D13): each arm ends in a hand of seven boxes (palm, two-segment thumb, index and three-finger mitt) sized per suit (`unbound/modelling/suit/hand.hpp`), posed per hold (`animation/hand_pose.hpp`): the gripping right hand closes under the gun with the thumb on top (`k_trigger`), the steadying left hand cradles the fore-end with the thumb along the gun's left face (`k_cradle`, added in the art round; fingertips behind the muzzle except the heavy on 200 mm guns, 20.5 mm past it), the laser box sits on the back of the left hand, the melee fist on the hilt, the reload hand carries the magazine. Where the wrist would fall inside the arm's inner reach (an unequip past the shoulder) the hand turns away from the shoulder by at most 15.5 degrees with the palm on the grip (D10). Both renderers draw the hands; the capsule model draws none. Pictures `/tmp/unbound_sv/human-hands/` (`after_r1`, `after2_r1` are the merged state). Unconfirmed by a human: PLAYTEST §FY.

**Human body proportions per suit** (PLAN-human-proportions merged 2026-09-30 `511f321`; High pair; design in the plan's git history, `git show 511f321^1:docs/plans/PLAN-human-proportions.md`; run log `docs/reports/2026-09-30-body-series.md` D7): the three suits have human proportions (hip at 52 % of height, shoulder-to-wrist 33 %, forearm shorter than the upper arm, torso narrowing to the waist, bodies narrower than the capsule), held as `static_assert` relations in `unbound/modelling/suit/suit_geometry.hpp` (`detail::proportionsHold`, `detail::proportionsGrowWithSuit`); the table and its sources are that header's `k_suit_geometries` \detail. Developer deviations from the plan: heavy chest depth 215 (abdomen 180, left-shoulder mount forward 305), medium arms 360/305. Carrier pair lengths re-solved (light 100, medium 110/180, heavy 130/210); `solveTwoBone` is exactly straight within 1e-6 mm of full reach (it took a square root of rounding noise before); kernel hash re-pinned. Thin margins the next body, flag or large-weapon plan should know: large draw to head 1.0 mm over its 20 mm rule (heavy, mortar, pitch -45), heavy outgoing-gun inner reach 2.2 mm, heavy flag pull-in 6.3 mm. Arm reach 595 / 665 / 725 mm; worst right-hand firing-pose margin over pitch -45..45 39.7 / 79.1 / 106.1 mm (ball launcher on the side-arm carrier). Pictures `/tmp/unbound_sv/human-proportions/`. Unconfirmed by a human: PLAYTEST §FW.

**A joint tree under the suit body** (PLAN-skeleton-joint-tree merged 2026-09-30 `a712e3d`; design in the plan's git history, `git show a712e3d^1:docs/plans/PLAN-skeleton-joint-tree.md`; run log `docs/reports/2026-09-30-body-series.md`): 17 bones with one rest joint each (`modelling/suit/skeleton.hpp`), one frame per bone at rest and posed (`animation/skeleton_pose.hpp`), and every drawn body part placed through its bone's frame (`bodyPartPosesOn`). The picture is unchanged: 48 scene-viewer shots byte-identical before and after (`/tmp/unbound_sv/skeleton-joint-tree/`). Beyond the plan's sketch: an arm pointing opposite its rest direction turns half a turn about an axis orthogonal to that direction (not about `right`), and a posed segment shorter than 1e-9 mm keeps the rest axes. Unconfirmed by a human: PLAYTEST §FV.

**Suits drawn as a primitive body** (landed 2026-09-28 `98bdca8`, PLAN-suit-body-model; design in
git history of that plan; PLAYTEST §EE)
- `modelling:suit` `suit/body.hpp`: per suit 26 parts (head sphere, visor, neck, chest/abdomen
  boxes, backpack ridge, two-segment arms in a static ready pose, two-segment legs, block feet)
  built from `BodyProportions`; thrusters, utility-arm root (top of the backpack) and idle
  positions are derived from it. Firing positions and eye height unchanged. No animation.
- Since PLAN-suit-pack-and-arms (merged 2026-09-29 `68b7444`; design in the plan's git history,
  run log D3, D4, D15): the backpack is half as thick and a trapezoid broadest at the shoulders
  (`BodyPart::taper_bottom_half_right`, `backpackHalfRightAt`, `BodyLandmarks::backpack_rear`; 3D
  `addOrientedWedge` pairs, 2D a thin box), the thrusters are built into it as a back nozzle row
  (light 2, medium/heavy 4) and shoulder columns (`derivedThrusters`, `k_max_thrusters` 10); the
  utility arm is 200/200/400 and the heavy's large arm 200/200 (its root on the pack's top front
  edge, no longer the utility root's mirror); throw release offset, throw/hold keyframes
  (`k_arm_throw_tilt_deg` 35, `k_arm_release_lean_deg` 10, `k_arm_hold_in_view_*`) and
  `idle_hang_back` 35/70/60 re-derived; carrier pairs thinner (radii /4, 3/10), pair clearance
  judged against the drawn tapered pack; arm segments run joint centre to joint centre in both
  backends. The arm-slot railgun's grip reaches only light >= -30°, medium/heavy >= 0° (stretch
  fallback below; PLAN-weapon-models re-derives the mount). Kernel identity hash
  `0x28503c90606133ce`.
- `pose:body` `bodyPartPoses` places it by heading (ignores pitch); 3D `render::addSuitBody`,
  2D: capsules only since PLAN-2d-capsule-world (below).
- **Mannequin skeleton** (PLAN-mannequin-skeleton merged 2026-10-05 `6b21e70`; High pair; design in `git show 6b21e70^2:docs/plans/PLAN-mannequin-skeleton.md`, amended by the developer's round-3 decisions in run log `docs/reports/2026-10-05-player-model-redesign.md` O3): athletic skeletons of 176/192/208 cm (`BodyProportions`, `buildSkeleton`), 30 rounded primitives per suit (`body_solid.hpp` `bodyPartOutsideMm`) in two layers: core (`buildCoreBody`, un-inflated; the no-clip promise A6 and mesh mode build on it) and drawn (`buildBody`, `drawnInflation`: helmet and feet +20/40/60 mm so the drawn height is the capsule's, other parts half, backpack none). Clearance rules (landmarks, stow plane, boot pods, wrist laser, steep standoff, exhaust, carrier torso boxes) read the full-inflation envelope (`envelopePart`). Body mode draws each part as a surface-nets mesh (`render/mannequin_mesh.hpp`, curvature cell, ~60k triangles per suit) in `mannequinPalette` (trunk team colour, joints as a thin player-colour band) and four eye orbs in the player colour (`eyeOrbColor`). Sim change: eye height 1665/1840/2015 and the shoulder pivot follow the skeleton; thrown items spawn 5-25 mm lower and further back (O1). Self-overlap search `animation/body_overlap.hpp` (`bodySelfOverlaps`). Measured-not-promised figures: ISSUES "Mannequin-skeleton leftovers". PLAYTEST §HG.
- **Joint limits** (PLAN-joint-limits merged 2026-10-05 `b955e4a`; High pair; design in `git show b955e4a^2:docs/plans/PLAN-joint-limits.md`, amended by the developer's decisions after stop condition 3, run log O4): `animation/joint_angles.hpp` reads a skeleton pose as trunk angles plus per-limb directions (`jointAngles`, `limbJointsFrom`); `animation/joint_limits.hpp` holds a per-suit coupled limit table (an arm and a leg tree over upper/lower segment directions, depth 2) in which an allowed cell is proven clip-free against the trunk over the whole trunk range and inside a human range of motion; `limbAllowed`, `withinJointLimits`, `clampToJointLimits` (nearest allowed leaf; ~4-14 ms per call, an authoring/offline tool for now). The tables are baked at build time (`joint_limit_gen`, genrules `joint_limits_{light,medium,heavy}_gen`, filegroup `:joint_limit_tables`; ~3.0M arm / 1.8M leg nodes, ~20-25 s per suit on 16 threads, 12-19 MB each); nothing reads them at runtime yet. Trunk ranges: torso pitch [-13, 16] deg, head pitch +-63 deg; roll rule from 5 deg of bend (arms) and 12 deg (legs). Rest pose changes (sim unchanged): upper arm abducted ~4 deg (`k_rest_arm_abduction_sin_per_mille`), so the ready hand sits ~22-26 mm further out; elbow ball core = widest capsule end + 6 mm (a checked rule); heavy hip ball 118 mm. Since PLAN-joint-limits-roll (`31ec031`, 2026-10-06; design in `git show 31ec031^2:docs/plans/PLAN-joint-limits-roll.md`) the roll reference is per kind (`rollReference(LimbKind)`: arm {90, 70}, leg {90, 0}; `limbBend(kind, d)` transports `right` from that reference, so a sagittal hinge has the same roll at every flexion) and the roll bound is measured from it (`asin(e/sin φ_min) + s_u/cos(β_max/2)`, cutoff `k_roll_bound_cutoff_deg` 179); public `limbWithinAnatomy` / `withinAnatomy`. Tables: arm ~3.0-3.08M, leg ~1.33-1.42M nodes. Arms-at-rest skiing and walking are all_ok on every suit (were 0.5 / ~0.92); impaler S/M held right arms remain the main rejection. Leftovers: ISSUES "Joint-limits leftovers".
- **Thruster orbs and the slim pack** (PLAN-thruster-orbs merged 2026-10-05 `f1f4cc6`; High pair; design in `git show f1f4cc6^2:docs/plans/PLAN-thruster-orbs.md`, amended by the developer after stop condition 1, run log O6): thrusters are free orbs (no housings) with per-role fields of fire (`modelling/suit/thruster_field.hpp`: 26 jet directions, `thrusterForbiddenMask`, `k_thruster_forbidden_cone` 20°) placed by a `ThrusterLayout` per suit (`derivedThrusters`, `thrusterBone`; roles main lower/upper/outer, shoulder, hip, ankle outer/inner); `thrusterFiring` (`animation/thruster_firing.hpp`) fires every orb that allows the exhaust (not forbidden, clearance-table bit, flame clears every other orb), else splits the exhaust into its axis members (fallback by least coverage); a lit exhaust may leave every orb dark (layout property, asserted in PLAN-thruster-layout). Orb mesh `buildThrusterOrb` with a spherical dish: idle dish dimmed (`k_thruster_dish_idle_scale`, `k_glow_peak_thruster_dish_idle`, below bloom), firing dish whitened. The pack is a slim rounded slab (`waist_back` at half inflation, pack mesh cell floor `k_mannequin_pack_cell_min_mm` 8). Sim change (hash `0x235852739f71d234`): the arm root and throw origin follow the pack's top rear edge; the round spawns at the hand; `k_owner_collision_grace` (100 ms, direct hits only) is public and the throw is promised clear of the own capsule at the last graced tick for pitch ≥ −60°. Demoted until steps 3/4 and measured: ISSUES "Thruster-orbs leftovers". Scene scripts `thruster_orbs_{a_fields,b_close,c_pack}.sh`. PLAYTEST §HG 1136-1139.
- **Thruster layout** (PLAN-thruster-layout merged 2026-10-05 `7d3eb97`; design in `git show 7d3eb97^2:docs/plans/PLAN-thruster-layout.md`; run log O7, D13): the orb rows are searched by `tools/thruster_layout` (`searchThrusterLayout`, `layoutScore`, `layoutViolationCount`; binary `search --suit <s> [--verbose]`, deterministic, <0.3 s) under `thrusterPlacementRelationsHold` (R2-R7; R1's table properties in `thrustersHold`). Every allowed jet direction of every orb is strictly clear of body and other orbs (B2, asserted on every suit), and every world exhaust fires at least 2 orbs in every pose of the pose set (B3; light root_pitch- exhaust (0,1,0) fires 0, logged). Developer hand edits over the search result (logged on `k_suit_geometry_inputs`): heavy hip twin (245, -490, 1375), light shoulder twin right 215 (22 mm outside the capsule). The clearance table's jet-direction bit now holds in every cell whose closure contains it (tie fix). Sim unchanged.
- **Utility-arm layout** (PLAN-utility-arm-layout merged 2026-10-06 `26420d7`; High pair; design in `git show 26420d7^2:docs/plans/PLAN-utility-arm-layout.md`; run log D16-D18, O9-O10): the utility arm's length `l` (light 310, medium 450, heavy 450 mm; hand segment `k_utility_arm_hand_segment_length` 400), its muzzle-up hang, fire hint, `idle_tilt_back`, the heavy twin roots (215 mm, pack top half width 250) and the right-shoulder mounts were the output of `tools/arm_layout` on the pre-PLAN-body-proportions body (`searchArmLayout` from frozen anchors `k_right_shoulder_anchors`, window `k_firing_window_mm` 400). Model and violation predicates in `animation/arm_layout.hpp` (`armFiringViolations`, `armHangViolations`, `idleTiltViolations`, `handMountViolations`), consistent with the runtime poses (A7). Railgun 80 cm. Hand-over key at the right hip (`derivedHandover`, `k_handover_lead`) with promised rest clearance; medium guns on the small switch rules; left-flank return keys keep the old anchor (`derivedHandBack`). Drawn arm guns sit at the middle of the rail's comfortable reach (`railReachInterval`, `railReachSlide`, `railArmSolve`, `railArmFireHint`); `railClawAnchor` now in `:arm_rig`. Hang (A4), idle tilt (A5), hand mounts (A9) and hand-over clearance (A10) hold. **Not met, measured (O10):** A3 clip-free firing at every pitch (185 / 195 / 326 violations: arm into head, neck, yoke, chest at steep pitches; the light's arm visibly through its helmet at +70/+80) and A6 drawn continuity (12.4 / 12.4 / 12.8° per pitch degree at about −88; visible elbow snap on the light). Sim change, hash `0x583601e0add228a3`. Restored from the thruster-orbs demotions: heavy first-person windup, heavy placeable, large-draw head gap, large-arm soft band, settled arm guns. Leftovers: ISSUES "Utility-arm-layout leftovers". PLAYTEST §HG 1141-1144.
- **Arm weapon ready** (PLAN-arm-weapon-ready merged 2026-10-06 `697ffa3`; High pair; design in `git show 697ffa3^2:docs/plans/PLAN-arm-weapon-ready.md`, amended by the orchestrator D19/D20; run log D19-D21, O11): every robot-carried gun and the grapple ready and stow by one rule (`animation/arm_ready_pose.hpp`, `armReadyPose`/`armReadySolve`): the effector follows an eased Bézier from the hang through a body-attached via (`ArmReadyPath::via_level`/`via_pitch`) to the drawn pose, the elbow hint runs hang hint → `via_hint` → fire hint over two legs (D19), and the gun pitches forward over the top about the chest's right axis with the remainder applied as a roll about the barrel (D20: θ in (−90°, 270°]). Robot-arm draws and put-aways take 400 ms (`k_robot_arm_draw_duration`; sim change, hash `0x999096ef7d230c40`). `rollingWeaponBlend`, `grappleLauncherVias` and `largeDrawBow` are gone. The vias and hints were `search --ready`'s output on the pre-PLAN-body-proportions body (`searchArmReady`). Model `armLayoutReady`/`armReadyViolations` in `arm_layout.hpp`. **Not met, measured:** A3 clip-free ready at every aim (122 / 176 / 215 violations, grouped in the Doxygen; the medium's railgun through the helmet crown mid-draw at −89, D21). Leftovers: ISSUES "Arm-weapon-ready leftovers". PLAYTEST §HH 1145-1147.
- **Anatomy mesh** (PLAN-anatomy-mesh merged 2026-10-06 `e1c005d`; design in `git show e1c005d^2:docs/plans/PLAN-anatomy-mesh.md`, amended by D22 and D24, run log): mesh mode (`suit_model = mesh`) draws two layers per part, `SuitMeshTable::base_mesh` and `armor_mesh` (`buildSuitMeshes` → `SuitPartMeshes`; armour builders unchanged), plus hand meshes from `humanHandPoses` (`suitMeshDraws`, scope whole / first-person arms); `graphics` and scene viewer `--mesh-armor on|off`. The base of anatomy kinds is a muscled undersuit (`modelling/suit/muscle.hpp` table, `anatomy.hpp` `muscleSolids`/`undersuitOutsideMm`, `render/anatomy_mesh.hpp`), meshed at the host part's cell (D22; 43.9k / 45.5k / 44.4k triangles, budget 60k), contained in the drawn part. The head is a helmet shell with chin guard in team colour (`k_primary`) and plates (brow chevron, cheek plates, crest) in the secondary tone standing on it (D24), inside the helmet envelope. Optics (6 light, 8 medium/heavy; `suitHelmetOptics`, `buildEyeOrbs(p, count, seat)`) sit on each mode's own helmet, so the mid model also has 6/8 eye orbs. Sim unchanged. Plan premise P3 (rest upper arm vertical) is wrong — it tilts ~12° forward and ~4° out. Leftovers: ISSUES "Anatomy-mesh leftovers". PLAYTEST §HH 1148-1150.
- **Body proportions** (PLAN-body-proportions merged 2026-10-06 `3c97737`; re-plan segment 1; design in `git show 3c97737^2:docs/plans/PLAN-body-proportions.md`; run log D28-D29, O14-O16): a graded V-taper per class (`BodySilhouette`/`bodySilhouette`, `SilhouetteTarget`/`silhouetteTarget`; P1 torso narrows downward, P2 pelvis a V between the thighs, P4 each row meets its target, light < heavy < medium V-taper, all static_asserted) and a telescoping torso: the abdomen spans `abdomen_joint_up .. chest_joint_up + abdomen.rounding`, the pelvis `crotch_up .. abdomen_joint_up + pelvis.rounding` (`buildCoreBody`; side grooves gone, a measured 4-6 mm front/back band remains above the abdomen seam). Pelvis muscles sit on the pelvis half width at the anchor's height (developer). Chest and pelvis are `partsAdjacent` on every suit, with no depth bound (developer, O15). The searched thruster, arm-layout and ready rows were searched on the previous body and are re-searched in segments 3-4 (their reproducibility tests were dropped). Sim unchanged.
- **Look pitch** (PLAN-look-pitch merged 2026-10-06 `afcd8e3`; re-plan segment 2; design in `git show afcd8e3^2:docs/plans/PLAN-look-pitch.md`, amended by the developer O17/O18 and the orchestrator D31/D32): the head and body follow the view pitch (`physics/look_rig.hpp`: `lookPose`, `lookPointOffset`, `lookEyeOffset`, `lookHeadFrontMm`, `lookSteepStandoff`; `animation/body_motion_drive.hpp` `applyLookPose`). Neck down limit 49°, up 63°; torso bend up to 25° (looking down the bend takes over at −58.8°); lean back looking up. The head follows the look on [−74°, 65.4°]; beyond that the eyes swivel the rest (up to 15° down). The rest eye sits at the front of the helmet (`eyeRestPoint`, `k_eye_forward_percent` 75, O18); the sim eye (`eyePointForLook`/`eyePoint`), aim ray, marker laser, melee pivot, throw origin and first-person camera (`firstPersonEyeOffsetMm`, no lag) follow the posed head; non-throw gun mounts stay laid out from the capsule-axis point at eye height. Joint-limit ranges equal the driven ranges (torso {−13, 25}, head {−49, 63}). Measured, not promised (for segment 4 / PLAN-held-arm-reach): hand reach to the grip (up to 129 mm at +85), the holding and left arms and the impalers/ball launcher in the steep-down view, the medium windup hand. Sim change; kernel hash re-pinned (allowed throughout the redesign). Leftovers: ISSUES "Look-pitch leftovers".
- **Compact pods** (PLAN-compact-pods merged 2026-10-06 `0890a65`; re-plan segment 3; design in `git show 0890a65^2:docs/plans/PLAN-compact-pods.md`, amended by the developer O19-O21 and the orchestrator D34/D35; supersedes PLAN-pack-mounts): the orb rows are re-searched compact under mounts (`tools/thruster_layout` `search --suit <s> [--verbose]`, prints every excess term; rows are a fixed point of the search). Shoulder orbs rest on the drawn shoulder joint (`thrusterShoulderRestUpMm`, gap bound = drawn joint radius + r) and hang on a strut running down-inward at 26/26/29° (light/medium/heavy) into the pack, chest or neck yoke, with a Y-yoke; the shoulder's inward exhaust family is forbidden (O20). World-forward (0,1,0) is dark in the lean-back poses by design (`coverageExempt`, O21). Hips hang on struts from the pack edge; mains sit in pans or on bosses (two heavy mains boss-only); ankles in pans on the shins. The chest base integrates the pack; a chevron harness ends buried in the pack; arm sockets sunk 2 mm. No main twin rises above its pre-plan height (`k_main_thruster_up_cap`, D35). New: `animation/thruster_mount.hpp`, `animation/thruster_layout_check.hpp` (9 check poses, fired-flame hits, `thrusterExcessTerms`), `render/mount_mesh.hpp`, `render/loft_mesh.hpp`, modelling `suit/thruster_mount.hpp` (mount rows); `derivedStowFloor` (the small stow and small carrier root sit on it). Sim unchanged. Residuals measured and demoted to PLAN-high-base-short-arm (D34): ISSUES "Compact-pods leftovers".
- **Utility-arm mesh** (PLAN-utility-arm-mesh merged 2026-10-06 `74e7ef0`; design in `git show 74e7ef0^2:docs/plans/PLAN-utility-arm-mesh.md`): in mesh mode the utility arm and the heavy's large arm are drawn from prebuilt meshes (`render/arm_mesh.hpp`: segment sleeves with glowing lips `k_arm_lip_mm`, joint balls, chamfered gripper/claw blocks; `armMeshSet`, `armSegmentDrawnLengthsMm`), matched per posed element within `k_arm_mesh_match_mm` 0.5 by `armMeshDraws` (`entity_effects.hpp`; primitive fallbacks exist but are never hit over the asserted pose set). Armour palette and suit-seam glow; no hold cue in mesh mode. Body/capsule modes and the small/medium carrier pairs unchanged (pairs stay primitives until step 5). Render only, sim unchanged.
- `graphics` `suit_model = body|capsule` (default body, applies live; scene viewer
  `--suit-model`). Capsule mode draws the old capsule; attachments stay at body positions.
  Hit volume, shields, glows and status bars stay capsule-shaped. Own body hidden in first person.
  Since PLAN-deep-plates (`a8c4ae0`, 2026-10-01; design in `git show a8c4ae0^2:docs/plans/PLAN-deep-plates.md`; open point O8) `mesh` is the default (config, `configs/default.graphics.cfg`, scene viewer) and carries the Deep armour: hexagonal plate bands on the limbs (`armorLayout`, `modelling/suit/armor.hpp`), a cascade of chevrons on chest and abdomen, shoulder caps, neck rings, a faceted helmet with optic cluster and grille, a spine-ridge pack with lobes, boots, and thrusters as recessed nozzles (outlet discs, no body sphere; replaced by pods in PLAN-thruster-pods `6d37528`). Round 2 of the art critique: the shins' broad plates and the chevron lips read; the pack ridge, shin rear coverage, chevrons at the flank and the shoulder nozzles are open (ISSUES). PLAYTEST §GO.
  Since PLAN-plate-redesign-first-pass (`80ed862`, 2026-10-01; design in `git show 80ed862^2:docs/plans/PLAN-plate-redesign-first-pass.md`; run log `docs/reports/2026-10-01-ski-and-armor-series.md` D2): the light wears scale mail on breast and upper arms with bare thighs and waist; the medium/heavy a chevron cascade from neck to groin and a pauldron; every suit smaller joints, a forearm hull with an elbow tip (`buildTubeShell`), up-pointing shin chevrons over the knee that lap the next by a third of their length (shorter than half a shin to keep the span from L/6 above the knee to the ankle; developer 2026-10-01, plan D1's "exactly half a shin" dropped), a notched rear shin tube cut around the pods (`podKeepOuts`), boots on every suit, and a new helmet (dome, brow, cheeks, crest, slanted optic lines). Plates take the team colour dulled (`suitArmorColor`, `dulledArmorColor` in `entity_visual_tuning.hpp`; team 0: the player's own colour dulled); the player colour glows under large-chevron laps (faint) and in the optics (bright); `armor_color` is threaded through `addSuitBody`, `addFirstPersonArms`, `addThrusters`, `DebrisSuit`. Shin and forearm armour may overshoot the capsule by `armorOvershoot`. Art critic: no hard artifacts; open visual items in ISSUES "Plate-redesign leftovers". Unconfirmed by a human: PLAYTEST §GV.
  Since PLAN-plate-redesign-second-pass (`6a4dd0f`, 2026-10-03; High pair, two fix rounds plus a contract-only round; design in `git show 6a4dd0f^2:docs/plans/PLAN-plate-redesign-second-pass.md`, contracts amended in-branch as run log `docs/reports/2026-10-02-plate-sound-ski-series.md` D2/D3 record): armour sits on a full-girth undersuit (`undersuitRings`, no ring held under armour); the medium and heavy wear lapping chevron scale mail neck to ankle (`buildScaleMail` laid as an even run along the surface, rounded half up, row 0 flush; `buildSurfaceChevron` with `point_share`, 1/8 for scales and 1/4 for runs); chevron stacks put the lower piece outside with the lip on the upper edge (`buildChevron` with `lift` and `k_chevron_facets` = 4 pieces per wing); every suit has straps, the light a breast band, and a cushion pack (17×9 smooth grid, flat front rim) with a dorsal chevron ridge; hips at thigh girth, 24-segment lofts, 12-ring spheres, a smooth helmet dome; pods are orbs with a glowing cut-out (since PLAN-thruster-housings `e38e08b`, 2026-10-04, High pair: half sunk in surface-nets housings in armour tone, an embedded collar or one fused pan for mains and boot pods, a yoke for shoulder pods; orbs in the undersuit tone; shin plates notched to the orb strip by strip; pods ride the aim's torso via `thrusterPodPoses`, which fixed pods drifting against the pack in third person; design in `git show e38e08b^2:docs/plans/PLAN-thruster-housings.md`, `podKeepOuts` departs from it per run log 2026-10-04 D1; unconfirmed: PLAYTEST §HE) (`buildThrusterPod`, `thrusterPodOutlet`, outlet constants single-sourced in `modelling/suit/thruster.hpp`); `armorReach` bounds the envelope (5t chest/abdomen with chevrons). Pods aim by a per-pod clear-direction table (`animation/thruster_clearance.hpp`, `buildThrusterClearance`: 13-cell odd grid per cube face, mirrored ties; width-aware `exhaustClearsBody` (own-housing limits since `e38e08b`); `thrusterAim`: exact along a clear wanted exhaust, else the nearest clear cell within `k_thruster_fire_cone` = 60° (developer, D2), else dark), built in `renderer3d_impl.cpp` into `SuitMeshTable::clearance`; `addThrusters` aims from the world-frame `wanted_exhaust_world` mapped into each pod's bone. Presentation only. Pictures `generated/sv/plate-redesign-second-pass/r2/` (merged state), `r1/`, `r1x/`; round 0 in `/tmp/unbound_sv/plate-redesign-second-pass/`. Scenes `plate_second_pass_a.sh`, `thruster_pods_a.sh`. Art leftovers in ISSUES "Plate-second-pass leftovers". Unconfirmed by a human: PLAYTEST §GX.
  `suit_model = mesh` (PLAN-suit-mesh-pipeline, `8220c8c`, 2026-10-01):
  the 3D backend draws each of the 26 body parts as a generated undersuit mesh
  (`render/suit_mesh.hpp` `buildSuitMeshes`) rigid on its bone, also the first-person arms and the
  death debris; the entity shader takes a four-tone palette (`entity_vertex.hpp`, 96-byte
  `EntityFragUniforms`); 2D draws `mesh` as `body`. PLAYTEST §GF.
  Since PLAN-suit-shading (`b77a209`, 2026-10-01; design in `git show b77a209^1:docs/plans/PLAN-suit-shading.md`; run log D35, O5-O7) mesh suits are lit: sky/ground ambient, diffuse from the fixed light, a soft per-tone highlight on primary and secondary (undersuit matte, emissive unlit), for the body, hands, guns, arms, grippers, thruster housings and debris; everything else keeps the flat lighting (pixel-identical up to one 8-bit level of float rounding, D35). A translucent contact patch under each mesh suit within about 6 m of the ground (`render/contact_shadow.hpp`), none under the own body in first person. PLAYTEST §GK.
- Arm clearance invariant now: every segment point clears every body part except the backpack
  (tolerance 0 mm).

**Modelling package, firing positions, switch gate** (landed 2026-09-28 `792bf57`,
PLAN-modelling-firing-positions; design in git history of that plan; PLAYTEST §ED; supersedes
the eye-frame muzzle constants and `suitOffsetScale` described below)
- `//unbound/modelling` (MAP) holds suit and weapon geometry as integer mm: weapon envelopes,
  parts, muzzle offsets; per suit the eye height, thrusters, utility-arm root/segments, four
  firing positions (hand, left/right shoulder, throw) and idle positions.
- Rounds, grapple casts and throws leave from `firingPoint(state, aim, mount)` (aim frame from
  the eye); the held box is placed so its own muzzle is on that point (since
  PLAN-weapon-muzzle-alignment: its muzzle anchor, see above). Sidearm/small/medium fire
  from the hand, large from the left shoulder, arm weapons from the right shoulder. Capsule and
  first-person clipping accepted until the body model (ISSUES "Modelling-firing-positions leftovers").
- `SuitDescription::height`/`radius` are `MilliMeterI32`; `slot_switch_duration` = 150 ms for
  every suit. A switch lasts `game/loadout.hpp` `slotSwitchDuration(suit, weapons, slot)`: the
  suit's duration, or a tenth of it rounded up to 10 ms (20 ms) when the destination slot is on the
  side-arm carrier (PLAN-grenade-dps-and-sidearm-swap, merged 2026-09-29 `9156158`). Any switch
  performed on a tick raises the new current slot's cooldown to the remaining switch time (late
  authored fires stay ungated); melee and arm throws are not gated. The swap animation (`pose`
  `slotSwitchProgress`) lasts exactly as long.
- Weapon rating: `targetDps(category, profile, payload)` scales by `payloadFactorPercent` (impulse
  payload 50 %, all others 100 %); thumper cooldown 800 ms, grenade launchers S/M/L 400 ms
  (PLAN-grenade-dps-and-sidearm-swap).
- Side-arm models (PLAN-sidearm-models merged 2026-09-30 `76c398d`; PLAYTEST §FR): the side-arm class target is
  6/5 larger, (48, 156, 54) mm half extents, with its own grip floor `k_weapon_side_arm_grip_min_half_section`
  (24, 0, 24); pistol and shotgun are 156 mm long; the thumper keeps `k_thumper_half_length` 130 mm (at 156 mm
  it hit the light suit's left hand at rest and broke the carrier-pair length rule). The ball launcher is one
  opaque truncated cone (`WeaponPartShape::k_frustum`, front radius 140 → rear 50 mm, 200 mm long; bore =
  muzzle, narrower than the ball); 3D `EntityRenderer::addOrientedFrustum` (radial normals, approximate slant
  lighting), 2D draws its bounding box. Muzzles and the kernel hash are unchanged.
- Weapon models (PLAN-weapon-models, merged 2026-09-29 `a803970`; design in the plan's git history, run
  log D20, D23, D24): every gun keeps its class length and is sized by its bore (round plus
  `k_weapon_bore_wall`) and a 40x40 mm grip minimum inside the class maximum `weaponClassTarget`
  (developer: weapons may be smaller than the box as long as they fit their projectiles and have a
  valid grip; ball launcher exempt), so disc/shuriken launchers are flat slots; chainguns are
  compact barrel rings (`chaingunRingRadius`) with the rear block meeting the barrels; a trigger box
  (`weaponTriggerBox`) sits under every grip and the right wrist sits at `fistGripPoint`, the fist's
  top on the gun's bottom face; drawn round sizes live in `modelling/weapon/round_size.hpp`; held
  throwables (`heldThrowableCenter`, `addHeldThrowable`) and placeables (`heldDeployableState`,
  `addDeployableModel`, full placed size) are drawn in hand. Re-derived: muzzle insets,
  `idle_hang_back` 35/55/40, pair lengths 120; 140/150; 170/180; the medium rest-box exception is
  gone; the heavy's large arm grips flat L weapons only at >= 0° (chaingun L >= -30°, grenade L
  >= -15°).
- Weapon stows and equips (PLAN-weapon-stow-and-equip, merged 2026-09-29 `9aa7d6b`; High pair; design in
  the plan's git history, run log D25-D31): small and medium guns lie flat across the pack (small
  low, rolled grip-back; medium 55 mm below the top), swing down past the hip into a hand-over key
  beside the flank (`derivedHandover`, in the right hand's reach) where the right hand takes a
  small gun and the left hand catches a medium gun and passes it across; the outgoing gun is held
  by the hand on the flank the incoming slot leaves free until t = 1/2, then by its pair, and in a
  direct small<->medium switch it returns beside its own flank; the heavy's large weapon hangs muzzle
  up behind the pack on a rail and bows up-left while drawn (`largeDrawBow`); the idle utility
  arm tilts back (`idle_tilt_back` 20/20/40°). Thruster nozzles moved off the pack's rear face
  (bottom row on the bottom face, shoulder columns on the outer sides), the small/medium pair
  roots to the pack's bottom/top side edges; empty pairs fold flat; pair lengths 110; 140, 200;
  180, 240 mm (ball launcher exempt from stow, tilt and pair-length rules).
- Reloads and flag reach (PLAN-reload-and-flag-reach, merged 2026-09-30 `d0a197c`; design in the
  plan's git history, run log D32-D36; presentation only): `reloadMotion` (pose) drives two
  placeholders for the current slot once its switch is complete. The pistol's magazine
  (`pistolMagazinePose`) slides out below the grip, rides in the left hand sticking out of the fist
  (`HandHold::k_reload`, the hand clamped to the arm's reach), vanishes, reappears and goes back in
  over the 1 s magazine reload. The shotgun breaks both barrels down about the rear hinge
  (`shotgunBreakRad`, `break_rad` in `weaponPartPoses`) over its 900 ms refire wait, with the left
  hand at the breech. The flag reach lead is 2 m (`k_flag_reach_lead_mm`; grab radius unchanged);
  the pull-in after a grab swings round the side nearer the flag (`flagPullInGrip`, the side blends
  continuously over a 200 mm band when the flag is nearly straight behind).
- Beam glow (PLAN-laser-beam-glow merged 2026-09-30 `abb8ae7`; PLAYTEST §FQ): wrist and marker-turret beams
  draw with the flash glow level (`glow_tuning.hpp`; none at `glow_percent = 0`) and start on their emitter:
  a wrist beam on the wrist box's front face with no push-out, a turret beam at `markerEmitterPoint`
  (the 3D renderer skips only a turret beam's first part near the camera, `markerBeamStartOffsetMm`).
  The wrist box is half its old size and sits on top of the fist, its beam point straight above the wrist:
  the arm aims from the shoulder, so the beam runs 9-11° off the forearm and a forearm box sent it
  through the fist (run log D21). Promise (D22): while the left arm is the pointed laser arm and the
  target is at least 0.5 m from the eye, the beam clears the hand sphere by at least r/10.
- Wrist laser (PLAN-wrist-laser, merged 2026-09-30 `097803d`; design in the plan's git history,
  run log D37-D38): `PlayerControls::laser_held` (V, gated by `input_live`) is copied by `step()`
  into `AgentLook::laser_on` (snapshot format 54). `laserShown` (laser on, or the current carrier
  is large) points the left arm along the aim (`HandHold::k_laser`, after the carrier rule: reload,
  melee and an outgoing-gun hold keep the left hand). `wristLaserBox` sits on top of the left fist (PLAN-laser-beam-glow, below) on every agent (`k_body` model, first-person arms, 2D left layer). Every viewer's overlays
  carry one `agent_beams` entry per other agent with `laserShown`; beams carry `wrist_agent` and the
  3D renderer starts them at the drawn (interpolated) wrist via `render::wristAnchoredBeam`. 2D
  draws no marker beams (as before). `markerLaserOrigin` is gone. Scene viewer: `laser:<ms>`.
- Kernel identity hash `0x0c17d122843a3f3a` (2026-09-30, PLAN-wrist-laser: `AgentLook::laser_on`; superseded by PLAN-kill-cam `0x20d0d299b9bcbdee`, see "Kill-cam").

**Weapon boxes and muzzle spawn** (`physics/weapon_pose.hpp`, `render`
`addOrientedBox`/`buildBoxMesh`/`weaponColor`/`addWeaponBoxes`; landed
2026-09-03, PLAN-weapon-models Phase B; **models v2 landed 2026-09-04 `d5ae478`**,
PLAN-weapon-models-2, viewer-reviewed — PLAYTEST §Z and §AE)
- Every non-arm projectile now spawns at `muzzlePoint(state, aim)` — the front
  face of the held box — instead of the capsule surface; shotgun pellets share
  one muzzle (spread on velocity only); the arm's throw is unchanged. Pure,
  deterministic; `replay_test` needed no regeneration (it compares two runs).
- `heldWeaponPose`: box in front of and below the eye, to the right (300 mm
  forward, 220 right, 260 down for Light; right/down scale with
  `suitRadiusMm(suit)/suitRadiusMm(light)` so the muzzle clears every suit's
  capsule for every aim); `holsteredWeaponPose`: slots stacked on the back,
  `forward == world_up`. Half extents s/m/l/sidearm/melee per the plan's table
  (loose seeds). `eyeHeightMm` has one source in `physics/suit.hpp`.
- Both backends draw the held box and the holstered ones (2D: rotated
  rectangle at the hand, small rectangles behind the capsule). 3D:
  `EntityRenderer::addOrientedBox` (non-uniform-scale primitive; accepts either
  handedness — a left-handed basis gets one column mirrored so back-face
  culling keeps the faces); `entity.vert` uniform is now `normal_matrix`.
  `weaponColor(WeaponType)` in `render/visuals.hpp` (invented seeds);
  `entity_effects` takes the colour as a function pointer to keep
  `entity_effects -> visuals` out of the graph.
- A remote agent's held box aims along its horizontal velocity (no view angles
  ride the wire) — cosmetic proxy, ISSUES.
- `scene_viewer` creates the ImGui context before `drawFrame` (the crash from
  PLAYTEST 127).
- **Out-of-bounds grid: the play-area boundary** (landed 2026-09-07 `e905a5b`;
  design in git history of `docs/plans/PLAN-out-of-bounds-grid.md`; PLAYTEST
  §AZ). `world/play_bounds.hpp` (`PlayBoundsMm`, `BoundsStyle`,
  `boundsContain`); `GameMap::play_bounds`/`bounds_style` from the manifest's
  optional `"play_bounds"` (absent = the map extent, `effectivePlayBounds`),
  written/read by `.fpsmap` (old files load unchanged), transformed by
  `transformMapOrientation`, validated by `bakeMap`. `step()` clamps suits to
  the effective bounds (projectiles unchanged); `selectSpawn` refuses picks
  outside them (`SpawnPickRefusal::k_outside_bounds`, join prompt "OUTSIDE THE
  PLAY AREA"). 3D: `render/bounds_grid_{tuning,mesh,renderer}` + `bounds_grid.frag`
  draw the four vertical faces as a 1 m grid in the style colour (default
  yellow), fading in from 20 m to 10 m of the ego/followed body, soft halo,
  density fade at grazing angles, faded out within 1.5 m of the camera; the
  map-select overview draws a flat unfaded ring instead (vertical faces have no
  projected area from straight above). 2D: the side view draws the crossing
  line with ticks, the bird's-eye view strokes the rectangle. No shipped
  manifest sets `play_bounds` yet. Critic 2026-09-07: no artifact, fade
  confirmed; the third-person camera at the edge still paints grid over the
  player's own suit and over its thruster plume — ISSUES.
- **Models v3: weapon parts, disc cylinder, view angles on the wire, throwing
  arm** (landed 2026-09-07 `7b956e5`, night mode; design in git history of
  `docs/plans/PLAN-visual-fidelity-weapons-arm.md`; PLAYTEST §AY).
  `PlayerState::view_yaw/view_pitch` are copied by `step()` from the input
  and serialized (wire format 17, range-checked); both renderers aim a remote's
  weapons, thrusters and arm from them (`aimDirFromViewAngles`); the velocity
  proxies are gone. `physics/thruster_layout.hpp` moved down from render
  (`:types`); the back stack stands above the back thruster sphere plus
  `k_back_mount_thruster_gap_mm`. `weapon_shape.hpp` `WeaponPart`/`weaponParts`:
  shotgun = two blocks, chaingun s/m/l = block + 3/5/2×4 barrel cylinders
  spinning about their cluster axis while the slot cycles (`chaingunSpinAngle`),
  disc launchers flatter long boxes; `render/primitives` `buildCylinder`,
  `EntityRenderer::addOrientedCylinder`. `ProjectileKind::k_disc` is a flat
  cylinder in 3D (`render/disc_pose.hpp`, radius 100/130/160 mm by launcher
  size) with a 160 mm physics radius for all sizes. Two-segment throwing arm
  (`physics/arm_pose.hpp`, pure; root between the shoulders offset 400 mm to
  the side, hand/elbow clamped into the suit's own box; swing 60 ms + return
  200 ms < the arm's 300 ms cooldown, static_assert) drawn in 3D and 2D in the
  body colour × `k_arm_darken_scale`, hand in the effect colour.
  `tools/scene_viewer --weapons`; eight checked-in scenes (`arm_a`, `stack_a`,
  `weapons_a..f`); the viewer's `--camera front/back` yaw constants were
  swapped (front now shows the front). Critic 2026-09-07: no artifact left;
  idle arm reads as a raised tail over the right shoulder and the disc's bead
  streak outsizes the disc — ISSUES.
- **Models v2** (`d5ae478`; design in git history of `docs/plans/PLAN-weapon-models-2.md`):
  `physics/weapon_shape.hpp` is the data leaf — `WeaponMount` per weapon
  class (hand for small/medium, shoulder for large, left arm for melee, right
  arm for the sidearm, back for the idle stack), `weaponBoxHalfExtents`
  (silhouettes: shotgun short and broad, pistol long and thin, …),
  `k_slot_switch_ticks` and every eye-frame offset. `weapon_pose.hpp` is
  rewritten around `eyePoint` + `suitOffsetScale(suit)`: `heldWeaponPose`,
  `idleWeaponPose`, `muzzlePoint`, `throwOrigin` (upper right of the view —
  the arm no longer surface-casts), `slotSwitchProgress`/`blendWeaponPose`
  (the box travels back→hand over `PlayerState::slot_switch_ticks` from
  `previous_slot`, both on the wire), `meleeSwingProgress`/`meleeBladePose`,
  and `weaponBoxPoses` as the one iteration both backends draw from. Every
  offset scales with the suit so `normalize(muzzle − eye)` is the same for
  every suit at the same aim (closes ISSUES "Shot origin is not
  viewport-relative across armours"). `weaponColor` is the weapon's own
  projectile colour (white for melee) — boxes, bars and bullets agree; the
  hud palette is gone. Melee: `render/melee_trail.hpp` `buildMeleeTrail`
  gives the fading slab trail behind the swinging blade (`k_melee_trail_*`,
  gone 650 ms after the commit), `addMeleeSwing`/`drawMeleeSwing` draw the
  trail in 3D/2D (the blade itself comes from `weaponBoxPoses`, once) and
  replace the sphere-fan wedge. Known: 2D still aims the boxes along
  `slice.direction`; a Heavy's held box sits ~1 m in front of the body in
  third person (ISSUES).

**Jet ground effect** (`physics/jet_ground_effect.hpp`, `world/jet_clearance`,
`world/structure_contains`; landed 2026-09-03, PLAN-jetpack-blast Phase A,
PLAYTEST §Y confirmed 2026-09-03; Phase B thrusters landed 2026-09-04 `72bccec`,
PLAYTEST §AD; design in git history of `docs/plans/PLAN-jetpack-blast.md`)
- In `step()`'s thrust-vectoring branch only: a marching cast from the capsule
  surface opposite the thrust direction (`clearanceAlong`, 20 mm probe then
  250 mm steps to 3 m, solid = inside a `solidIntervals` interval or any
  structure primitive, carved regions are air) gives the clearance `d`;
  `jetGroundEffectGain(d) = 1 + (1 − d/3000)²` for `d < 3000 mm`, else 1,
  multiplies the jet acceleration. Energy drain, hover, jet-hold, attached and
  skiing paths are byte-identical. `PlayerDebugInfo::jet_clearance_mm` reports
  the cast (−1 when not cast).
- `PlayerState::dash_flash_ticks` (uint8, set to 15 on a dash, −1 per tick)
  rides the wire (dev format, no bump) for Phase B's dash flash.
- Constants are loose seeds from the developer's draft (double at contact, 3 m
  range, quadratic).
- **Modelled thrusters** (Phase B, `72bccec`): `render/thruster_layout.hpp` gives
  per suit a table of `ThrusterSpec{side, offset_fraction, flames}` (3/5/5
  entries light/medium/heavy: one back thruster, shoulders, boots) and
  `thrusterFires(side, t, right)` — a thruster is off only on its travel side
  (`dot(axis, t) > 0`), so a pure vertical thrust fires the shoulders too.
  `entity_effects::addThrusters(renderer, map, state, view_yaw, body_color,
  effect_color)` draws each outlet as a sphere in the body colour darkened
  30 %, a translucent cone flame (`primitives::buildCone`,
  `EntityRenderer::addOrientedCone`/`addTranslucentOrientedCone` on the
  rotated-instance path) of `k_thruster_flame_length_mm` (3 m) opposite the
  thrust, fatter/brighter for `dash_flash_ticks`, and a backfire sphere at
  the ground-effect contact point (`k_thruster_backfire_max_radius_mm`
  scaled by clearance², alpha 0.18). The sphere-chain `addThrusterPlume` and
  its constants are gone. Remote agents' thrust direction and yaw are the
  velocity proxy (`aimDirFromVelocity`) — `debug.thrust_accel` and
  `view_yaw` are not replicated — so their flames point down.
  Reviewed 2026-09-04 through six checked-in `tools/scene_viewer/scenes/
  thruster_*.sh` scenes on the developer's display: idle, jet up/left/down,
  dash and the backfire sphere all as the plan's table says.

**Skybox** (`world::Skybox` on `GameMap`, `map_compile_lib` `SkyboxSource`/
`loadSkyboxImage`/`bakeSkybox`, `render::SkyboxRenderer`; landed 2026-09-04
`f2c4c84`, PLAN-classic-maps engine half; design in the plan)
- A manifest `skybox` object (`equirect`, `face_size` 64..2048 power of two,
  `yaw_deg`) bakes an equirectangular PNG/JPG into six RGBA faces stored in
  the `.fpsmap` (trailer `face_size` + faces; 0 = none — every `.fpsmap` grew
  by that field, **rebake after pulling**: `bazel build //maps:all && cp -f
  bazel-bin/maps/*.fpsmap maps/`). `SkyboxRenderer` uploads a cubemap once
  and draws a 36-vertex cube pushed to the far plane (`clip.z = w·0.9999`)
  as the background of every 3D frame; `buildFaceUploadBuffer`'s per-face
  permutation was derived from the Vulkan face table and **confirmed on the
  developer's GPU 2026-09-04** with `//src/unbound/testing:gen_skybox_probe`
  (labelled equirect: +X red, +Y green, −X blue, −Y yellow, zenith white) —
  right-handed, unmirrored, zenith up. stb is now built with PNG + JPEG.
  `z_zero_mm`/`z_step_mm` accept fractional JSON numbers (T2's 31.25 mm).
- `maps/tools/ter_to_source.py` converts a Tribes 2 `.mis`/`.ter` pair to a
  map source (heights/32 m, `TerrainBlock.position`, spawn strips, PNG16);
  plus a `--heightmap-png` route for the community heightmap pack (256×256
  RGB, height = R·256+G in 1/32 m; Pillow only there); `maps/tools/README.md`
  has the fetch routes and provenance.
- **Eleven classic maps** (`f891fed`, PLAN-classic-maps-t1-ta done; design in git
  history of that plan): the four real Tribes 2 missions `katabatic_t2`,
  `riverdance_t2`, `dangerous_crossing_t2`, `raindance_t2` from `.mis`/`.ter`
  (authored flags, team spawn groups, base blocks classified from the
  mission's interiors — bunkers, pads, towers — as structure boxes; flags
  sit on bunker roofs, so per-map `--flag-tolerance-m`), two Tribes 1
  homonyms `raindance_t1`, `dangerous_crossing_t1` (257² wrap-sampled T1
  heightmaps, `--flip-rows`, the T2 port's mission), five Tribes: Ascend
  maps `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`,
  `arx_novena_ta`, `drydock_ta` (`.r16` raw heightmaps at a guessed 4 m
  cell, `--upsample 2` → 2 m, `--height-range-m` per map — relief and
  orientation are playtest items, PLAYTEST §AO; since `aefdef9`). Converter routes: `--mis/--ter`,
  `--heightmap-png` (pack), `--heightmap-png16`, `--r16`; `gen_sky.py` is
  table-driven. Sources (~1.8 MB checked in: PNG16 + manifests + generated
  skies) and provenance in `maps/tools/README.md`; raw inputs stay in the
  gitignored `maps/classic_import/`.
- **Three classic maps** (`93f84c7`, PLAN-classic-maps done): `maps/katabatic_t2`,
  `maps/dangerous_crossing_t2`, `maps/raindance_t2` (`<name>_source/` =
  PNG16 + manifest + sky; since `af5cfd0` the heightmaps are Catmull-Rom
  upsampled ×2 at bake-source time — 509² samples, 4 m cells — for real
  curvature between the T2 samples (the pack's G channel is the height,
  scale a documented seed, `bf3385e`); skies: Dangerous Crossing a Poly Haven
  photo (CC0), Katabatic/Raindance generated gradients from
  `maps/tools/gen_sky.py`) bake with the four
  existing maps; `rolling_hills` has a sky too. No `.mis` was available, so
  the terrain origin (−1024, −1024, 0), team-1 edge and flag/spawn strips are
  a documented heuristic (`stub_mission_from_heightmap`), unverified against
  the real missions — PLAYTEST §AI. `world/classic_maps_test.cc` pins the
  geometry contract. Viewer-checked 2026-09-04: all three render with their
  skies.
- `scene_viewer --map` also accepts a path to any `.fpsmap`.

**Maps are baked into the binaries' runfiles** (2026-09-07, merge after
`47e4797`): `//maps:all_fpsmaps` is a `data` dep of `app:main`, `app:server_main`
and `tools/scene_viewer`, so `bazel build //...` bakes every `.fpsmap` and
`platform::runtimeSearchRoots()` finds them under `<exe>.runfiles/_main` (or
`$RUNFILES_DIR/_main`) — searched after the exe dir and BEFORE `.`, so a stale
hand-copied `maps/*.fpsmap` can no longer shadow a fresh bake. The old
`cp -f bazel-bin/maps/*.fpsmap maps/` step is gone; the load-failure hint says
so. `maps/*.fpsmap` in the working tree is now dead weight (still gitignored).

**Scene trajectories — multi-agent scripted scenes and headless traces**
(landed 2026-09-16 `949a4dd`, PLAN-scene-trajectories; design in git history of
`docs/plans/PLAN-scene-trajectories.md`; PLAYTEST §BY)
- `scene_script.hpp` grammar: `--agent <k=v>[,...]` (repeatable: suit, team,
  x/y/z, yaw, weapons, grenade, flag, loadout), `<i>:` prefix on `--do`
  elements, `aim_at:<i>` (face agent i's capsule centre), `--spawn-xy`,
  `--trace <path>|-`, `--until <ms>`, `--verify-determinism`;
  `inputForTick(script, agent_index, tick)`, `aimAtTargetForTick`.
  `--verify-determinism` together with `--trace -` is a parse error (the two
  outputs would interleave); `scenes/trace_a_two_agents.sh` runs two
  invocations.
- `scene_runner.hpp` (`:scene_runner`, `testonly`, no SDL/GPU):
  `buildSceneSetup` (map + world, agents placed on the surface, carried flags
  seeded), `sceneInputsForTick` (aim_at → `view_yaw = yawToQuantum(atan2(dy,
  dx))`, `view_pitch = pitchToQuantum(atan2(dz, hypot))`), `stepScene`,
  `appendTrace`, `firstDivergingTick`/`firstDivergingSignature`,
  `lastSceneTick`, `agentCapsuleCentre` (same formula as the sim's file-local
  `agentCenter` in grapple_step.cpp — keep in sync by hand).
- `scene_trace` cc_binary: the same scene grammar, no renderer; writes one
  line per agent per tick (`agent <tick> <id> <15 integer fields>`), plus
  `event damage|death|fire|explosion|despawn|melee|deployable_damage|
  deployable_destroyed|flag …` lines in that order, integers only; exit 0, 2
  bad argument, 4 divergence under `--verify-determinism`, 5 map load failure.
- `scene_viewer.cpp` no longer builds worlds or aims itself (calls the runner)
  and draws scripted agents as bots; the orchestrator verified three existing
  scenes byte-identical against main. `--deployables` stays cosmetic (never in
  `world.deployables`, so no `deployable` trace lines). Reviewer: mergeable
  after MAP.md + a `\brief` (done). No art-critic round (no visual change).

**Scene viewer — an eye for agents** (`tools/scene_viewer`, `app/frame_scene`;
landed 2026-09-03, PLAN-weapon-models Phase A; first pictures 2026-09-03 after
the hidden-window fix `0736d71` — PLAYTEST §X)
- **Runs headless by design** (`0736d71`): the window is `SDL_WINDOW_HIDDEN`,
  and `GpuContext::renderFrame` renders a hidden window straight into the
  screenshot texture (no swapchain acquire, no present). The game's visible-
  window path is unchanged. On the developer's box SDL's x11 backend under
  XWayland would otherwise block forever in `X11_ShowWindow`.
- **Resolution rule** (developer, 2026-10-05): 3D scenes without HUD are shot
  and judged at 720p only; it is the restricting case, and everything must
  read there. 1080p is for HUD and menu readability only.
- **How the orchestrator uses it**: the sandbox has no display socket, no
  `/dev/dri` and no software Vulkan ICD, so `bazel build //tools/scene_viewer`
  in the sandbox, then run `bazel-bin/tools/scene_viewer/scene_viewer` outside
  it with `--out /tmp/unbound_sv/<name>`. Since 2026-10-02 the developer's
  `.claude/settings.local.json` lists the viewer binary and
  `tools/scene_viewer/scenes/*` under `sandbox.excludedCommands` and the allow
  rules: run them as a plain command (no pipe, redirect or `;`, or the viewer
  runs sandboxed and fails with "SDL_Init failed: No available video device"),
  no `dangerouslyDisableSandbox` (the auto-mode classifier refuses that flag), and
  write into the gitignored `/ai/unbound/generated/sv/<slug>/` (main's checkout, so
  pictures survive worktree removal);
  screenshots are PNGs since `a16dd03` (PLAN-png-screenshots: `app/screenshot_writer`
  encodes through the vendored `third_party/stb/stb_image_write.h`, no SDL,
  deterministic bytes; the hook excludes the two stb headers from
  formatting); `magick montage -label '%d/%f' -tile 4x4 -geometry 640x360+4+4
  ... sheet.png` gives one viewable contact sheet per batch.
- **HUD and menus on request** (`b40da4f`, PLAN-scene-viewer-hud-menus): `--hud
  default|<file>` draws the HUD layout (`app/hud_state.hpp` `buildHudState` —
  the same builder `main.cpp` now uses), `--menu config|loadout|map-select|
  connecting` draws that screen (`app/shell_panels.hpp` shared with the game;
  one throwaway ImGui frame first). Five checked-in scenes
  `tools/scene_viewer/scenes/ui_*.sh`; viewer-checked 2026-09-05, config menu
  byte-deterministic. `scene_viewer → net` via `app:session` is pre-existing.
- Default map: `testing::flatFloor()`, a plain 16 m × 16 m floor (since
  `d5d9907`; before that `flatSlabWithShaft`, whose shaft sat at the origin).
- `bazel run //tools/scene_viewer -- --out <dir> [--map <name>|flat] [--suit
  light|medium|heavy] [--loadout 1..9|default] [--camera
  front|side|back|top|first|third] [--distance <mm>] [--size WxH] [--fov <deg>] [--at
  <ms>,…] [--do <action>@<ms>,…]` boots the 3D renderer on one agent at the
  origin of the map, steps the real sim at 100 Hz from tick 0, applies the
  scripted actions (`fire`, `fire_hold:<ms>`, `switch:<slot>`, `throw`,
  `throw_hold:<ms>`, `jet:<ms>`, `jump`, `ski:<ms>`, `move:<f|b|l|r>:<ms>`,
  `look:<yaw>,<pitch>`, `dash`, `thrust_z:<u|d>:<ms>`); `--fov <deg>` (0..180, default 90, no glide); `--spawn ground|air`
  (default ground: standing on the surface under the origin; air: the game's
  10 m spawn height), `--debug-panel`; `--debug-overlay` (default off) draws the F3 force widget (Player Debug ImGui window, off by
  default), and `--camera front|side|back|top` orbit the agent while its own
  aim stays put (`FrameScene::third_person_camera_yaw/pitch`, landed
  `e6bb0a0`) and writes `<dir>/<ms>.png` after each `--at` tick.
  Every tick is stepped before its screenshot, so `0.bmp` is one tick past
  spawn with any `@0` edge applied. Exit 0; 2 on a bad argument (message names
  it); 3 when no GPU/window is available. Deterministic: two runs of one
  script are byte-identical. `testonly` (its `flat` map is the test fixture).
- `tools/scene_viewer/scene_script.hpp`: `parseSceneArgs` → `SceneScript`
  (sorted, deduplicated `shots_ms`, actions), `inputForTick(script, tick)` →
  `PlayerInputState` (edges on the first covered tick, durable actions
  latest-wins).
- `app/frame_scene.hpp` `buildFrameScene(FrameSceneInput)` is the world-facing
  half of the `FrameScene` main.cpp used to assemble inline (sub-tick blend of
  ego/follow/bots by `agent_frac`, roster names/colours, projectiles,
  explosions); main.cpp calls it and adds the HUD/overlay parts after. What the
  viewer renders is what the game renders. `app/screenshot_writer.hpp` gained
  `saveScreenshotTo(pixels, path)` (creates parent dirs, returns false on
  failure, never throws).
- Cameras `front/side/back/top` are the third-person camera at a fixed yaw;
  `top` is the steepest pitch third person allows (~69°), not straight down.

**Playtest fixups 2026-09-30** (merged `33a6adf`; no plan, developer's direct request, ISSUES "Playtest 2026-09-30"; run log D13): the heavy's idle utility arm root sits at the large arm's lateral offset, mirrored (`derivedArmRoot`: `backpack_half.right*4/5` with a large carrier; heavy hold-in-view azimuths re-derived, its throw release point moved 165 mm right). A body held for release is released by any key except the view, playback, screen, screenshot and window keys (in play; during the kill-cam any non-control key skips into play on the held body); a press before it is ready is latched and releases at readiness. Spectators and replays following in first person see the crosshair (`HudState::crosshair_hud`; default `spectator_element_13`, which personal hud configs need copied in). The speed dial gained a draggable bar over −400..+400 % (`PlaybackCommandKind::k_set_speed`, `unbound/common/playback_speed.hpp`). A planted flag's unearth launch is the summed push minus the magnitude threshold, scaled (PLAN-flag-unearth-cost `846b59e`: `T` = `k_flag_unearth_min_delta_mm_s` 15 m/s, launch `sum*((|sum|-T)*k/|sum|)` with `k_flag_unearth_excess_scale` 0.25, only when `|sum| > T`; a single weak blast (thumper row, grenades) at most twitches it, a disc within ~2.8 m hops it, a mortar throws it ~26 m/s).

**Round play areas, frustum and sphere structures, the drop map** (PLAN-drop-map merged 2026-09-30 `64cc07e`; High pair; run log D14-D18): `play_bounds` can be a circle (`world/play_bounds.hpp`: `circleBounds`, `clampToBounds`, `clampToBoundsWholeMm`, `boundsLineCrossings`); `step()` clamps a body to the circle and settles it to a whole-mm point strictly inside, a clamped 2D session clamps along the slice chord (full along-line speed counts as head-on impact at a chord end), the flying flag and `selectSpawn` follow the circle; a later structure push-out in the same tick is not re-clamped (up to ~2 cm measured at drop's corner-tower wedges: 20.1 mm after the rescale). The out-of-bounds grid draws a curved wall and ring for a circle (80-byte uniforms). New structure kinds `k_frustum` (incl. cones) and `k_sphere` with analytic collision, meshes, 2D slices and editor support. The new `drop` map (rescaled 2026-09-30 `2252be2`: 400 × 400 m heightmap, 200 m radius circle, `maps/drop_source/gen_drop.py`): a 30 m central peak with ripple rings (wavelength 40 m), 4 corner spawn towers 20 m above rest (team 1 south, team 2 north), 24 ring towers (1.5/1.7 m radius, rings at 90/110 m, tops 5..30 m above rest), a 3 m sphere 10 m over the peak, 16 small spheres, muted blue ground. Scene viewer: `--spawn-xy` onto a structure stands the suit on the terrain inside it (use `--spawn air`).

**Numpad loadouts and flag unearth** (PLAN-numpad-loadouts-and-flag-unearth merged 2026-09-30 `fb511fc`; run log
D11-D12): `bind_loadout_1..9` (Keypad 1-9) pick a saved loadout for the next spawn while alive or on the
map screen, with an amber "Loadout <name> selected" notice (`app:loadout_notice`; shown only when the
pick takes effect: team known, not watching, suit allowed) two text lines below the time-scale label;
inert while spectating/watching, in a replay or live rewind and in the kill-cam (the spectator and
playback keys own the keypad). A floor blast near a planted flag unearths it again: the planted push
aims at the flag's centre of mass (`plantedFlagBlastVelocityDelta`, `k_flag_com_height_mm`), same
magnitude as the flying push; a chaingun never contributes. Kernel hash unchanged (its scenario never
unearths a flag).

**Damage from momentum** (PLAN-unify-force-damage merged 2026-10-01 `1e63f1b`, loadout-panel step `73a8ab2`; design in `git show 73a8ab2^1:docs/plans/PLAN-unify-force-damage.md`): every hitpoint comes from the momentum a body receives. Blunt contacts (blasts, crashes, surface impacts, bouncing rounds) cost κ = 0.125 hp per N·s (`bluntHitpoints`); penetrating direct hits (rounds, the blade) cost κ·P with P = 8 (`penetratingHitpoints`). With every suit at 5 hp per kg a blunt contact removes the same armor fraction for the same velocity change on every suit. Blasts: one falloff for push and damage, full to R/2 then linear to R (`explosionFalloff`), damage = push damage + the row's `explosive_damage` (only explosive payloads; impulse rows push twice and deal half, shock rows push half). Direct hits now push the target by `hit_impulse` (also a teammate with friendly fire off, unhurt); melee is a `hit_impulse` (blade 200, lance 100 N·s). Surface impacts cost armor linearly above 15 m/s normal speed change; crashes by the shared crash impulse. `damage_percent` is gone everywhere; snapshot format 59 (replays before it no longer load). Render debris follows the same falloff, payload-independent. Flag blast behaviour degrades with the shared falloff (accepted until the flag-physics refactor). Loadout panels (native and browser): every ranged card (railgun arm card included) shows "knockback <N> N·s" after "per hit" (`nominalShotImpulse`, `WeaponStats::knockback_ns`, a higher-is-better preview delta); blade and lance show "per hit <hp> (armor)" (`meleeHitArmorDamage`) and knockback; the grenade block shows "Blast <hp> hp, knockback <N> N·s, splash <r> m" (`grenadeBlastLine`, value and unit joined by U+00A0); per-hit and knockback round half away on both panels. Pictures `/tmp/unbound_sv/force-damage-panels/` (`r2`, `r3`, `r4`). Unconfirmed by a human: PLAYTEST §GU.

**Landings by angle, no dead zone** (PLAN-landing-and-dash-balance merged 2026-10-03 `93cf2f0`; High pair; design in `git show 93cf2f0^2:docs/plans/PLAN-landing-and-dash-balance.md`): an agent's surface contact (ground, ceiling, slope, structure wall, map edge, chord end, circle, pinch clip) goes through `resolveLandingVelocity` / `resolveLandingWallVelocity` (`physics_world.hpp`; walls keep z): the kept squared speed is `landingKeptEnergyFraction(sin)` (1 − σ⁴, so a 30° landing keeps > 93 %, a 60° one < 44 %) minus the bounce, and armor costs `landingHitpoints(armor, removed v²)` = armor·(removed / `k_landing_lethal_speed`²)², the same share on every suit, no 15 m/s buffer (`impact_damage.hpp`; `surfaceImpactSpeed` deleted). Crashes keep the impulse rule and its dead zone; projectiles keep `resolveImpactVelocity`. Kernel hash 0xeeac29b6810dac6a; no snapshot change. Unconfirmed by a human: PLAYTEST §HA.

**Weapon readiness** (PLAN-weapon-readiness merged 2026-10-03 `fe5adb6`; High pair; one fix round with two art blockers; design in `git show fe5adb6^2:docs/plans/PLAN-weapon-readiness.md`): a grey "not ready" veil over a HUD row clears left to right: the current chaingun's row until spun up (its yellow bar now tracks the cooldown and flickers while firing, accepted), the arm row during a grenade/protector/marker/grapple charge and during the arm-slot deploy (`weaponRowReadiness`, `armRowReadiness`, `k_not_ready_overlay_color`; the white charge bar is gone, white stays for real cooldowns). Sim: an arm-slot weapon draws in 0.5 s (`k_arm_slot_draw_duration`), the grapple spins up the shared 0.5 s (`armSpinupNs(k_grapple)` = `k_arm_spinup_ns`); kernel hash `0xb537dfb96be41ddd`. Presentation: the just-left slot stows on the suit duration (`slotStowProgress`) whatever the draw takes; on a side-arm draw the hand lets go at once and the outgoing gun runs its equip path backwards on the AFT pair member from the first tick (not the plan's front member on the unequip path; art blocker B1); the grapple launcher hangs at rest and swings hang → level behind the shoulder → level above the front → aim (three legs, not the plan's straight blend; art blocker B2), staying up while attached and sinking back over the last 0.4 s of a miss line. Pictures `generated/sv/weapon-readiness/r0`-`r2` (`scenes.sh`; scenes `readiness_a/b/c_*.sh`). Unconfirmed by a human: PLAYTEST §HD.

**Weapon warm-up** (PLAN-weapon-warmup merged 2026-10-01 `a77aeea`, fix-forward `b467a48`; High pair; design in `git show a77aeea^2:docs/plans/PLAN-weapon-warmup.md`): chainguns spin up before the first round (S/M/L 250/500/750 ms, `weapon::Spinup`, `weaponSpinup`; every other weapon 0) and spin down at the same rate when fire is released; a slot switch resets the spin. Sim rule in `step()` (`AgentSlots::spin_ns`, `spin_rising`; `FireGateInputs::spun_up` gates the deciding path and in-time authored `k_fire`, not a late one). The fire level is `PlayerControls::fire_held` (on the wire every tick; `PlayerIntents` lost it). The wrist laser counts as on only after V is held 100 ms (`physics/wrist_laser.hpp`, `AgentLook::laser_warmup_ns`); the large carrier's always-on laser starts 100 ms after its draw; release is instant; `laserShown` and `ballisticAimApplies` require the warm-up, so a tap shows no beam, no pointing arm and no ballistic mark; the local-key preview shortcut (`smallLaserPreviewOn`) is gone. Barrels follow the spin (`chaingunSpinAngle`), the HUD weapon row shows the spin fraction while spinning (`weaponRowFill`). Snapshot format 58; kernel identity hash `0xd913ff1ad81ee3d6`. Pictures `/tmp/unbound_sv/weapon-warmup/` (art critic: no blockers). Unconfirmed by a human: PLAYTEST §GR.

**Laser ballistic aim** (PLAN-laser-ballistic-aim merged 2026-09-30 `d9f38ea`; High pair; PLAYTEST §FS): when a heavy fires a
gravity weapon from its large carrier (chaingun L, impaler L and ex-tip, grenade launcher L, mortar; a medium weapon on the
large carrier too) in free heading and the wrist laser's eye ray ends on a solid or an agent, `stepWorld` launches the deciding
`k_fire` toward `ballisticAimTarget`: the low arc onto the mark (solid marks lifted by the round's radius, agents at the beam's
entry point), or the candidate that comes nearest when out of reach. Laser on the sky, clamped sessions, the disc/shuriken
launchers, other carriers and (admitted) light/medium loadouts are unchanged. The solver steps the round's own gravity and drag
(`ballisticFlight`) but ignores fuse and lifetime; the drawn weapon is not tilted. `k_marker_laser_range_mm` moved to
`physics/laser_ray.hpp`; `LaserRayHit::solid`. The solve runs once per fire, authored fires replay it.
Playtest fixup (merged 2026-09-30 `cb66e03`; PLAYTEST §FT): the drawn large weapon pitches to the solved launch
(`ballisticLaunch`; presentation cache `app::BallisticTiltCache`, at most one solve per agent per tick, reused while mark,
muzzle and velocity move less than `k_tilt_reuse_*`, so viewers may differ by ~70 mm / D rad), shifted with the sub-tick
blend; the crosshair moves vertically to the launch elevation (`render::crosshairOffsetYPx`, owner `app::crosshairOwner`).
V on the large carrier toggles dumb fire: `AgentLook::large_laser_off` (`nextLargeLaserOff`, snapshot format 56; survives
slot switches, resets on respawn) hides the beam and the pointed arm for everyone and skips the solve; the weapon panel row
reads "(dumb fire)" (`render::weaponRowName`). Kernel hash `0x29e9d7fc33027ae7`.

**Running-target prediction** (PLAN-ground-target-prediction merged 2026-09-30 `5e7433c`): `inferHeldControls(agent, constraint)` gives a grounded, non-skiing agent moving at >= 1 m/s the one or two move keys nearest its horizontal velocity (free heading: 8 sectors around the view yaw; clamped: right/left by the slice direction), so a lasered or marked runner shows a tube along its path; standing, slow and skiing targets still show none, airborne ones the old arc.

**Kill-cam** (R7 PLAN-kill-cam merged 2026-09-30 `c394be9`; High pair; run log D10, O1): killed by another
player on a host or joined client (rewind buffer and player setting `kill_cam` on), you watch the
last 2 s before your death from the killer's first person (label "KILLCAM · <name>"); left alone it
ends 0.5 s after the death, any key other than playback/camera/view/RMB/wheel/HUD skips to the
spawn screen. Meanwhile the death edge publishes a held re-spawn at the remembered spot:
`AgentVitals::hold_until_release` keeps the body held at one tick of hold until the player
releases it (`k_spawn_release` = 40, reliable, not recorded; `GameServer::releaseSpawnHold`),
shown as "spawning in s.s s" then a boxed "SPAWN NOW" (`bind_spawn_now`, Return). K, a new spot
or a new loadout on the spawn screen re-spawn held and restart the countdown. `respawn_delay_s`
default 3 (tutorial fixed 1 s); at 0 nothing is held. Snapshot format 55. Pure rules in
`app:killcam`; kill-cam rows in `nextSpoolState`.

**Spawn loop and death cameras** (PLAN-spawn-loop-and-death-camera merged 2026-10-03 `39a81b7`; High pair; one fix round; design in `git show 39a81b7^2:docs/plans/PLAN-spawn-loop-and-death-camera.md`; run log D2, D3): you pick team, loadout and spot once; after that K respawns on the spot and M is the only way to the spawn screen (KEYS). The death view follows the cause (`app/death_cause.hpp`, `localDeathCause`, `killCamViewer`, session rules in `app/local_death.hpp`): killed by another, the killer's first person for `killCamLead` = min(2 s, delay − 1 s); crater (fall or own explosive), your own last seconds, then a 4 s zoom-out from 6 m behind / 4 m above the impact point to the map top view (`ui/death_zoom.hpp`, 3D with `kill_cam` on only); K suicide, the zoom alone at once. A K/M prompt (`DeathPromptView`, `drawDeathPrompt`) replaces SPAWN NOW outside the spawn screen ("spawning in x.x s" / "ready", D2). The spawn screen refuses Escape/M without team, loadout or spot (nag "SELECT A SPAWN POSITION", own zones blink, `ui/spawn_screen_exit.hpp`), has a Settings button, and the live spawn drag draws an arrow (`spawnDragArrow`) in both backends. Pictures `generated/sv/spawn-loop/r0/` (Settings button only; the prompt, zoom, nag and arrow are unphotographable). Unconfirmed by a human: PLAYTEST §HC.

**Respawn flow** (PLAN-respawn-flow merged 2026-10-01 `9336f41`; tie-breaker used; design in `git show 9336f41^2:docs/plans/PLAN-respawn-flow.md`; run log 2026-10-01 D4, D5): the kill-cam cannot be left before `killCamSkipDelay` = `min(1 s, respawn_delay - 1 s)` floored at 0 of wall time on screen; before that every cancel (screen keys and chat included) is `KillCamInput::k_gated` and swallowed, playback/camera/view/look/wheel/HUD still act. After a death with a published held re-spawn every exit (skip, kill-cam end, start grace, no kill-cam at all) lands in play on the held body (`land_after_death`, `afterDeathView`); the spawn screen opens only via K, M or N, or when no held re-spawn was published (first join, no remembered spot, duel elimination, tutorial). The gate is time only; `land_after_death` opens the spawn screen only when no body was published this frame or last. K re-holds at the remembered spot also while the death's held re-spawn is still in flight. When the spectator camera or kill-cam switches to a player, its name shows big and white centred between the score element and the crosshair for 2 s then fades (`ui/follow_announcement.hpp`, `render::followAnnouncementCentreY`, `HudState::follow_announcement`; drawn last by `drawHudLayout`, no gate). main.cpp wiring untested; nothing photographed (the viewer cannot show a kill-cam or follow switch). Unconfirmed by a human: PLAYTEST §GQ.
- Kernel identity hash `0x20d0d299b9bcbdee` (2026-09-30, PLAN-kill-cam: `AgentVitals::hold_until_release`, serialization only; superseded by PLAN-marker-compact `0xb0540d2aef9c76f1`, see "Grapple aim help and the marker turret").

**Live spooling** (R6 PLAN-live-spooling merged 2026-09-30 `d34e9a1`; High pair): a joined client or
listen host that is watching (F8) keeps the match so far in memory (`RecordingSession` live
buffer, player setting `spectator_rewind_buffer`, default on; the dedicated server keeps none)
and can pause, rewind, slow down or reverse it with the replay keys and the R4 timeline/transport/
dial, then catch up (faster than 100 % reaching the head, End, or ⏭) back to live. The pure
`nextSpoolState` table decides live vs spooled; `SpoolPublisher` (shared with R2's replay thread)
publishes the spooled view while the live view keeps filling. The head is the live recorder's
continuous time (`liveHead()`). Label "LIVE" or "LIVE -m:ss  NNN %" (+ PAUSED). Joining a team or
spawning returns to live; a new map or a reconnect clears the buffer (a same-map `/restart` does
not). Memory after 20 min with 8 players not yet measured (PLAYTEST 874).

**Replay browser** (R5 PLAN-replay-browser merged 2026-09-30 `86703ba`; run log D9): the configure panel
(`./play --configure`) has a "replays" tab: every `replays/*.ubreplay` newest first with map,
role, fidelity, date, duration ("(cut)" when truncated) and size, broken files as red rows; a
Watch button launches `--replay` for it; clicking a row previews it on a minimap canvas (the watch
view's drawing) with a slider and ▶ at 1×. Routes `GET /replays`, `POST /replay_terrain`,
`POST /replay_overview`, `/start replay <file>`; scans cached per (name, size, mtime), the
previewed file kept open. `scanReplay` reads header and time range without copying payloads.

**Spectator HUD** (R4 PLAN-spectator-hud merged 2026-09-30 `04000a0`; run log D5-D8): spectators and
replay viewers see a second layout, `spectator_element_1..64` in the `hud` domain (defaults 1-12):
per-team player lists (`player_list team=N`: suit glyph, name, health/shield/energy bars, weapon
badge from `weaponBadge`, speed, skull or carried flag; "+N" when rows overflow, the followed row
kept visible), the score, and in replays a `timeline` (click/drag seeks), a `transport` bar
(-30/-5/play-pause/+5/+30) and a `speed_dial`. Clicking a row glides the camera to that player
(R3 `flyToAgent`). Geometry and hit test are pure (`render/spectator_hud_geometry.hpp`); rows come
from `ui::buildSpectatorRows`; `PlaybackView` now lives in `render/view_state.hpp`. The browser HUD
tab edits both layouts; a hud save reports grammar errors of both. Scene viewer: `--spectator-hud`,
`--spectator-rows N`, `--playback pos/end`, `--playback-speed`, `--playback-paused`.

**HUD as data** (`render/hud_layout`, `config` `hud` domain, browser + in-game
HUD tabs; landed 2026-09-03, PLAN-hud-layout; editor v2 landed 2026-09-04
`1bf5071`, PLAN-hud-editor; not yet playtested — PLAYTEST §W and §AC)
- The `hud` config domain holds `hud_element_1..64`, one element per line in a
  token grammar (`type= anchor= [pivot=] offset= [size=] [color=#RRGGBB[AA]]
  …`, per-type tokens); `render/hud_layout.hpp` (pure, ImGui-free) parses,
  serializes (round-trip identity, defaults omitted), validates with
  per-line errors and resolves anchor/pivot/offset to a screen rect.
  `defaultHudLines()` seeds `default.hud.cfg` with today's HUD as 14 named
  elements (ping/fps, a `status` panel with three `bar`s, speed bar, weapons,
  chat 520 px wide, ONE `crosshair` element (`file=default`, since
  `a527e72`; before that four crosshair `line`s in group `crosshair`), a
  disabled `debug_vectors`, minimap, keymap); `config/game_config.hpp`'s
  `hud_element_N` defaults are regenerated from it and pinned line-for-line.
- **Per-weapon crosshairs in a crosshair file** (landed 2026-09-12 `a527e72`,
  PLAN-hud-crosshair-file; design in git history of
  `docs/plans/PLAN-hud-crosshair-file.md`; PLAYTEST §BH). The crosshair lives in
  `configs/<name>.crosshair.cfg` (one HUD-grammar `line`/`circle`/`text` per
  line, `anchor=center`, `group=` is the weapon selector: `default`,
  `kind:<projectile>`, `family:<weapon family>`, `weapon:<weapon>`) referenced
  from one HUD line `type=crosshair … file=<name>`; the game draws the most
  specific group for the equipped weapon (`crosshairCandidates` /
  `resolveCrosshairGroup`, `render/hud_layout.hpp`; token helpers on the
  physics data leaves). `main.cpp` polls the file with the HUD file; the scene
  viewer reads `configs/<name>.crosshair.cfg` from its cwd. Browser HUD tab:
  crosshair panel with file select, per-line rows, preview weapon, zoom 2/4/8,
  a 384×384 zoomed canvas, "add crosshair for <selector>". Endpoints
  `/crosshairs`, `/crosshairs/<name>`, `/crosshair_selectors`. New dependency
  edges `render:hud_layout → physics:types` and `serve → render:hud_layout`
  (a parser leaf; orchestrator decision). Art critic 2026-09-12: the default
  crosshair is pixel-identical to before, every custom group draws centred
  and only for its weapon, the element offset moves the group rigidly; since
  `c11d4b2` the shipped file also carries `kind:disc` (box corners) and
  `kind:grenade` (vertical line with range ticks) as worked examples, viewer-
  checked by the orchestrator; legibility
  items in ISSUES "Crosshair legibility". The browser panel is unexecuted.
- Both backends draw exclusively from `HudState::layout` via `drawHudLayout`
  (`render/hud.hpp`): `panel` (bg + border backdrop), `bar
  stat=health|shield|energy|speed|arm` (`HudBarStat`),
  `weapons`, `chat` (rect only; main.cpp draws the window), `fps`, `ping`,
  `debug_vectors`, `text`, `line`, `circle`, `keymap`. Scene gates:
  `fps`/`ping` always; `panel`/`bar`/`weapons`/`debug_vectors` need
  `HudState::gameplay_hud` (playing with a body or a follow target);
  `text`/`line`/`circle`/`keymap` need `aim_hud` (own body only; in 3D also
  mouselook, not flying, not spawn preview). Each backend's `drawFrame` fills
  both flags. `hud_overlay_tuning.hpp`'s crosshair constants are gone.
- Live: main.cpp polls the active hud file's mtime once a second and folds
  edits in; the 64 lines are reparsed whenever they change (file or in-game
  menu); a broken line is logged and the last good layout stays. The in-game
  HUD tab shows the rows, an error line, a colour picker per parsing row and
  "Edit in browser", which spawns an independent `self --configure` (own
  `ConfigServer`, own port — no clash with the running game's config dir).
- Browser HUD tab: text rows (empty ones behind "add element"), a 16:9
  preview canvas redrawn from the rows, drag rewrites the row's `offset`,
  colour input with alpha; save is the ordinary domain save.
- `bar stat=arm` closes the arm-slot HUD follow-up (charge/cooldown bar).
- **Scoreboard SCORE column, event stream causes, event log** (landed
  2026-09-15 `5345754`, PLAN-scoreboard-event-log; design in git history of
  `docs/plans/PLAN-scoreboard-event-log.md`; PLAYTEST §BS).
  `world/score_rules.hpp` (`scoreWeightsFor`: ctf {10/kill, 1000/capture,
  100/return}, every other mode {100/kill, 1 per 100 damage}; `scoreFor`) is
  computed by the host/local session into `ScoreEntryData::score`; the client
  never recomputes. `ui/scoreboard_layout.hpp` has eight ids with `ctf_only`
  captures/returns, `visibleScoreboardColumns(mode)`, `scoreRowBefore`
  (score, kills, damage, name); `drawScoreboard(rows, mode, w, h)`.
  `physics/events.hpp`: `DamageSource` + `ProjectileKind` on every
  `DamageEvent`/`DeathEvent` (all four emitters). `world/match_event.hpp`
  kinds 8–11 (`k_kill` with weapon detail 250 melee / 251 world / kind byte,
  `k_player_joined`, `k_player_left`, `k_team_joined`) plus `detail`/`value`
  (a grab's speed); wire `k_match_event` extended, decode rejects kind > 11;
  the server queues team-join events for the next tick and emits kills in
  every mode including roam; the host adds joined/left. `ui/event_log.hpp`
  (`TextSegment`, `eventLogLineFor`, `killWeaponName`, `eventLogAlpha`;
  `projectileKindName` in `physics/projectile_kind.hpp`); announcements are
  segments too. HUD: `k_eventlog` element (default top-right, y 294 below the
  announce band, right-aligned, clipped, on a `k_hud_panel_bg_alpha` plate),
  `HudTextSegment`/`SegmentColor`, name segments in the player's roster
  colour. Scene viewer `--match` seeds four event-log lines. Reviewer:
  mergeable; art critic: mergeable after the 1280-wide overlap fix (done);
  leftovers in ISSUES "Event-log leftovers".
- **CTF HUD: score bar, compass, announcements, flag markers, team borders,
  captures/returns, keycap re-sort** (landed 2026-09-15 `77cd644`,
  PLAN-ctf-hud; design in git history of `docs/plans/PLAN-ctf-hud.md`;
  PLAYTEST §BP). Three new `hud` element types (`render/hud_layout.hpp`):
  `score` (team-coloured scores, `warmup`/`mm:ss`/`intermission`, carrier name
  + "has the <colour> flag" or "dropped / back in N s" per side; reads
  `HudState::match`, a `MatchHudView` with `FlagStatusView`s), `compass`
  (`render/compass_layout.hpp` `compassMarks`: 24 heading ticks every 15°,
  N = +y, flag ticks with a triangular head, edge arrows for out-of-view
  flags; centred on `HudState::compass_yaw_rad`, FOV-wide), `announce`
  (`ui/flag_announcement.hpp` `flagAnnouncementFor`/`announcementAlpha`:
  own/enemy/neutral wording, 2 s hold + 0.5 s fade, three lines max, default
  offset 0,200). `team_border=1` token on panel/minimap/score/compass; the
  default layout sets it on status_box, weapons_box, minimap, score, compass.
  `drawMatchHud` keeps only front label, spectator strip and banner (top at
  72 px). Wire: `MatchEventKind` 5..7 (`k_flag_taken/returned/captured`,
  emitted by `GameServer` in every mode with a stand; `matchEvents()` doc
  fixed), `ScoreEntryData`/`PlayerStats`/`ScoreRow` gain `captures`/`returns`
  (credited to the capturer / non-timed returner), scoreboard has 8 columns.
  Since PLAN-event-feed-polish (merged 2026-09-20 `19380b2`, PLAYTEST §CN;
  snapshot format 32): `k_flag_dropped` = 12 (detail 0 dropped incl. forced
  drops, 1 thrown), flag announcements run before the roam early return in
  `GameServer::advanceMatchPhase`, so they reach the feed in roam too;
  `ui/event_log.hpp` `TextSegment` carries a `SegmentTint` (kill lines tint the
  weapon word by projectile, every flag line says "flag" in the flag's team
  colour, no your/enemy wording; resolved in `ui/session_derivations`, an agent
  colour wins over a tint); the default `eventlog` rect is `offset=-16,88
  size=520,360` under the score bar, its plate drawn only behind the lines
  shown; `addTextWithHalo`'s outline is always opaque (feed and announce
  lines keep their letterform while the fill fades).
  `ui/flag_highlight.hpp` `flagHighlights` → `drawFlagMarker3d` (box corners
  + CAPTURE/RETURN over off-stand flags; own home stand gets CAPTURE while
  carrying; 3D only). Keycaps: `k_free` is a 5×2 grid in three groups
  (Up/Down | Left/Fwd/Back/Right | Jet/Att) with `group_gap_px`; `jet` falls
  back to `bind_up_jump_jet`; every text glyph in score/compass carries a 1 px
  dark halo. Scene viewer: `--match` (scores 1:0, live 4:20, carrier "guy",
  three feed lines), `--ego-team 1|2`, `--flag-dropped`. Reviewer: mergeable
  after one doc fix (done). Art critic (three rounds,
  `/tmp/unbound_sv/ctf-hud/`): contrast blocker fixed with the halo, labels
  clamped, arrows inset, markers/feed/dropped state all photographed; verdict
  mergeable; leftovers in ISSUES "CTF HUD leftovers".
- **Minimap again: glyphs, structures, flags, zoom/pan, spawn-picker layout**
  (landed 2026-09-13 `a0c677c`, PLAN-minimap-again; design in git history of
  `docs/plans/PLAN-minimap-again.md`; PLAYTEST §BK). Every overview drawer (HUD
  minimap, 2D bird's-eye, 3D map-select, browser watch canvas) shows suit
  glyphs (light dot since PLAN-minimap-symbols, merged 2026-09-20 `e11b49c`,
  PLAYTEST §CM; medium bar, heavy double bar; `render/minimap_layout`
  `overviewSuitGlyph` with screen-space minimum sizes so they read at 180 px:
  8.5 px discs for medium/heavy, a 2 px solid dot in a 6.67 px disc for light;
  the disc radius comes from `overviewAgentRadiusPx` = max(quarter-em floor,
  `suitRadiusMm` x `pixels_per_mm`), so a zoomed minimap shows true capsule
  size; the 3D map-select camera stays at the floor),
  structure footprints (`world/structure_footprint`, `overview/overview_structures`,
  rim-darkened by 0.6) and flag pennants (stand = team contour, flag = filled;
  `OverviewFlag` on the overview wire). The map-select camera draws no terrain
  grid or contour lines and gives every structure a rim even when its style has
  no outline (fill × 0.6). The 2D bird's-eye is north-up; both map screens zoom
  with the wheel about the screen centre and pan with right-drag
  (`render/map_view` `MapViewState`, `zoomMapView`, `panMapView`;
  `applyMapView`, `birdsEyeOverviewView`), Escape closes the screen, the view
  resets to the fit on every open. The funnel panel is two columns (wide Auto
  over both on team modes), the prompt sits centred above the screen centre
  for steps 1/2 and in the column with the Spawn Here/Set Spawn button for
  step 3 (`ui/join_prompt` `JoinPromptPlacement`, merged `drawJoinPrompt`;
  `drawSpawnConfirmButton` deleted); loadout rows highlight by index. Art critic
  2026-09-13 (two rounds): pennants and glyphs confirmed on the map screen,
  glyphs legible at 180 px after the minimum-size fix, structure rims on the
  tutorial map; leftovers in ISSUES "Minimap-again leftovers".
- **Map overview + minimap** (landed 2026-09-04, `5ff0f5b`; design in git history of
  `docs/plans/PLAN-add-minimap.md`; PLAYTEST §AK). One SDL-free data model
  feeds three consumers: `world/overview_terrain.hpp` `buildOverviewTerrain`
  (a ≤128² grey height-shade grid per map, built once) and
  `physics/overview.hpp` `buildOverviewFrame` (pure: agents with suit/team/
  heading/`is_viewer`, shots and blasts with their `ProjectileKind`, capped).
  (a) HUD element `type=minimap size= [range=<m>] [terrain=0|1] [shots=0|1]`
  drawn by `drawMinimapElement` (`render/minimap_layout.hpp`: `fitOverviewView`
  whole-map or range-centred, `overviewSymbolScale` clamped around
  `k_overview_reference_px` = 180); default line 15, top-right 180 px; viewer
  drawn last with a white ring + heading tick (in the 3D ego view, first or
  third person, the tick is replaced by the two live-FOV edges from
  `minimapFovRays` via `HudState::viewer_fov_deg`, 2026-09-22 `0f02577`), team rings from
  `world/team_palette.hpp` (`teamColor` now derives from it), blast rings in
  the projectile's colour fading over `k_explosion_visual_lifetime_ns`; gated
  on `HudState::world_hud` (never over the spawn screen). (b) the spawn
  screen's `drawBirdsEyeView` shades from the same `OverviewTerrain`. (c) the
  browser Play tab's "watch" canvas polls `POST /overview` /
  `/overview_terrain` (500 ms), served through two new UDP query messages
  (`k_overview_request`/`k_overview`, `k_overview_terrain_request`/
  `k_overview_terrain`; `UdpChannel::setQueryResponder` is keyed per type,
  strangers get read-only answers). No sim, snapshot or config-key change.
  Since `7a7d950`: both map screens (3D map-select via the map camera, 2D
  bird's-eye) draw the same symbols through `render/hud.hpp`'s shared
  `drawOverview*Symbol` drawers; browser shot dots are kind-coloured; the F3
  force widget draws at the `debug_vectors` element's rect (F3 is the
  trigger, `enabled=` gates only the passive layout copy); M returns a
  spectator from the map screen to free-fly.
- **HUD polish** (`00aca87`, PLAN-hud-polish; the plan file was never
  committed, its backlog source is `docs/backlog/improve-hud.md`): one row family — every status and weapon bar
  is `k_hud_row_bar_w_px` × `k_hud_row_bar_h_px` at `k_hud_row_pitch_px`
  (`render/hud_row_geometry.hpp`, own dep-free target), caption above, number
  inside bottom-right with a 1 px shadow; weapon rows keep the pitch for any
  loadout and the `weapons_box` backdrop grows to cover them; `defaultHudLines()`
  is 16 lines (minimap top-left, chat under it, ping/fps top-right,
  `debug_vectors` under them and hidden at launch, F3 toggles); the speed bar
  shows a bare number with the unit captioned below, `speed_unit`
  (`kmh|ms|mph`, player domain, live) picks it (`render/speed_unit.hpp`). The
  Player Debug window defaults below the minimap+chat column.
- **Editor v2** (`1bf5071`, design in git history of `docs/plans/PLAN-hud-editor.md`):
  every element may carry `name=` (label) and `group=` (moves together);
  the old `status_bars` block is gone (a file still using it gets a parse
  error naming the type) — the three status bars are independent `bar`s over
  a `panel`. Bar fractions and labels live in the pure
  `render/hud_bar_values.hpp` (`hudBarFraction`, `hudBarLabel`,
  `armFillFraction`, `k_hud_speed_bar_max_kph`; horizontal bars draw the
  label inside at top-left, vertical ones above). The browser preview draws
  real line/circle/text/fps/ping/bar/panel geometry with alpha; clicking a
  preview element selects its row and vice versa (group members faint
  yellow); dragging moves the whole group by one rounded delta; an
  "undo drag (n)" button holds 32 entries, pushed only on a real move,
  cleared on load.
- The shield bar (`bar stat=shield`) blinks a light-blue
  outline while the shield regenerates, on the sim clock, same gate and
  half-period as the suit's shield border (landed 2026-09-03).

**Input → commands** (`src/unbound/input`, landed 2026-09-02; design in git
history of `docs/plans/PLAN-keymapping.md`)
- `PlayerInputState` carries **commands**, not keys: `jet_held`, `thrust_z`
  (±1/0), `jump_pressed`, `ski_held`, `attach_held`, `dash_pressed`,
  `fire_pressed`, plus the unchanged `fire_held`, `desired_weapon`, aim and view
  fields. `step()` derives no edges and owns no dash window; the four
  `PlayerState` history fields are gone; serialization format 6.
- `input/keymap.hpp` `KeyMapper` (pure, deterministic, SDL-free) maps
  `ActionLevels` + `EgoContext` (`app/ego_context.hpp`) to those commands:
  elemental actions (`jump`, `ski`, `up`, `down`, `attach`, `jet`, `fire`) and
  composites (`ski_down`, `up_jump`, `up_jump_jet`) that resolve by context
  (grounded / airborne / attached); settings `jet_down_enabled`,
  `attach_with_ski`, `attach_with_direction`, `attach_mode` (hold/toggle),
  `dash_double_tap_ms`. Defaults keep the old feel (`bind_ski_down` =
  Down/Space, `bind_up_jump` = Up/Left Ctrl); KEYS.md has the table. `main.cpp`
  zeroes the weapon-select levels outside play and computes
  `EgoContext.facing_face_normal` per frame (`nearestFacingNormal`).

**Simulation core** (`src/unbound/physics`, `sync`)
- Pure `stepWorld(WorldState, WorldInput, map) -> WorldState` at 100 Hz;
  deterministic and replayable on one binary (`replay_test`). Multi-agent: ego
  + bots + every joiner, all through the same kernel.
- **Game-event stream** (`physics/events.hpp`): `stepWorld` optionally emits
  `WorldStepEvents` (damage {source, target, amount} + deaths {killer, victim})
  — a deterministic side-channel (never in snapshots, nullptr on the client/
  replay path). `applyDamage` returns health removed; the collision/explosion
  resolvers report attributed damage; `stepWorld` attributes kills at the
  prune. The reusable stream sounds and the remote-round-density fix will share.
- Suits (light/medium/heavy: rows of `//unbound/common:suit`, `step` reads
  `prev.suit_type`; the CRTP went with PLAN-suit-common-table, merged 2026-09-26 `b39900b`) and weapons (melee,
  chaingun, disc, grenade, mortar). Shield + armor + damage (shield-first),
  death = agent removed from the world.
- **Tutorial course from map zones, name dialog, teaching popups** (landed
  2026-09-22 `b1a105a`, PLAN-tutorial-course-zones; design in git history of
  `docs/plans/PLAN-tutorial-course-zones.md`; PLAYTEST §DH). Zones gain
  `MapZoneKind::k_course` and an optional `z_span_mm` (zones and spawn zones;
  editor, compiler, `.fpsmap`, export); `spawnSurfaceHeight` picks the surface
  inside a spanned spawn zone's band; slice wars refuses course zones. The
  tutorial reads every target, blocker group and respawn anchor from
  `maps/tutorial_source/tutorial.json` (`resolveCourseMap`), so moving a zone in
  the map editor moves the task; `gen_tutorial.py` is deleted. Course: move
  left, move right, then the old stations; pistol first, 3 plain blocks, one
  shielded block (first hit → SHIELDS popup, disc launcher), mixed blocks (first
  hit → GRENADES popup, throw and arm row), boss. A hit phase also completes
  when its group is already destroyed. The name is asked in a WELCOME dialog
  (name, suit and effect colour), which installs `<slug>.*.cfg` from the
  `default` set (`loadGameConfigNamedSet`) and makes it active; keys and
  completion go to that set only. Sim input is gated while a dialog or popup is
  open; popups ignore dismissal for their first second. 2D projectiles draw at
  least 1.5 px in radius (`sliceProjectileDrawRadiusMm`): the "boss never fires
  the shotgun" reports were sub-pixel pellets, the sim fired all along
  (`BossFiresAShotgunVolleyAtAnEgoInFront`). Leftovers: ISSUES
  "Tutorial-course-zones leftovers".
- **Tutorial part 2: the bigger base and the half-circle parcours** (landed
  2026-09-12 `b4bbcc3`, PLAN-tutorial-3d-parcours; design in git history of
  `docs/plans/PLAN-tutorial-3d-parcours.md`; PLAYTEST §BG). `gen_tutorial.py`
  (deleted 2026-09-22; the map is now edited in the map editor) grows the map to 271×241 cells, retunes the 2D ramp/kicker chain (32 m ramp,
  C¹ fillets at every knot except the lip, cliff foot and shore) and adds a
  three-room base, then a half-circle track of radius 220 m about (30, 0) with
  an 80 m flat corridor, rising shoulders (`bowlRise`), rollers that are a
  function of the arc coordinate only (flat in each station's span) and the
  parcours structures: dash wall (θ 55°), five grind walls (62–86°), four
  half-pipes (90–108°), then terrain-only speed gate (135°), beacon (162°) and
  home (180°). `physics/tutorial_course.hpp` gains eight parcours phases
  (`k_p_leave … k_p_exit`), `checkpointForPhase` (16 m cubes; the speed gate
  carries `k_speed_gate_min_mm_s` 25 000) and `checkpointContains`;
  `sectionSpawn` resolves parcours spawns from the map surface, so
  `TutorialDirector` takes the map pointer again. `ui/tutorial_view.hpp`
  publishes the active `TutorialMarker`; `render:api` `CourseMarker` /
  `FrameScene::course_markers` draws it in both backends (outlined rect in 2D,
  translucent box in 3D). The side-view key is inert during the parcours.
  Art critic 2026-09-12: the filleted trough reads as a curve, the arc rollers
  read as bands across the corridor (tile gone), structures seat by arithmetic
  and test; station pictures are owed to the playtest (viewer cannot reach
  them). Known before merge, ISSUES "Parcours geometry leftovers": the pipes are
  extruded across the route, the dash wall is collinear with the grind walls,
  the grind walls interpenetrate. The map is the first human map maker's
  playground once the editor is playtested.
- **Tutorial key setup, per-player config, full-slice task zones** (landed
  2026-09-10 `70dc5eb`, design in git history of
  `docs/plans/PLAN-tutorial-key-setup.md`; PLAYTEST §BE). After the three
  view steps a new `Phase::k_keys` (`k_phase_count` 21) opens the CONTROLS
  walkthrough (`app/key_picker`, stage machine over `GameConfig` + one SDL
  event; `app/binding_capture` is the event→binding reader it shares with the
  settings menu; `app/shell_panels` `drawKeyPickerPanel`; `simInputLive` gains
  `key_picker_open`). On finishing, `app/player_config::installPlayerConfig`
  writes all six domains to `<slug>.<domain>.cfg` (`configNameFromPlayerName`
  + `uniqueConfigName`), mints `player_uid` there and makes it active, so the
  tutorial no longer writes `default.*.cfg`. `FieldDescriptor::hidden` hides
  `player_uid` in both editors while `serializeDomain` still round-trips it;
  `generatePlayerUid` is exported. Position triggers are `phaseAdvanceXMm`
  (x-only slabs: step −150 m, bowl exit −70 m, house mid-plane −40 m, shore
  56 m, room 86 m, lessons 110 m); the eight landmark constants are gone.
  `maps/tutorial`: the two shore pylons are one `shore_bank` with the plate's
  footprint (10 structures), so the valley is a closed pit ending at x 54 m.
  KEYS.md "Tutorial" has the key list. Follow-ups in ISSUES: the uid is still
  also minted by `loadGameConfigFromDomains` for non-tutorial launches; the
  settings menu does not enforce key uniqueness.
- **Tutorial course (part 1)** (landed 2026-09-05 `89c9345`; second pass
  2026-09-06 `cd01cae`; playtest-findings pass 2026-09-06 `0ed675e` + `d35a0d1`,
  design in git history of `docs/plans/PLAN-improve-first-half-of-tutorial.md`
  and `PLAN-tutorial-playtest-findings.md`; PLAYTEST §AW/§AX). `maps/tutorial`:
  rolling hills everywhere (3 m amplitude, 80 m × 60 m wavelengths; reduced
  to the 0.5 m / 24 m ripple only across the ski chain x −18..50 so sim
  checks (a)–(d) are untouched; hills pass 2026-09-06 merge of
  `worktree-agent-a471fb2c975aa5b30`), the step, house and shore pylons
  seated 3.5 m into the terrain, the pylons overlapping the plate by 0.5 m, a steep hill with a natural
  kicker into a sheer cliff, valley floor −41 m (51 m under the lip), the far
  shore a plate (top 14 m) on two pylons rising from the valley floor with the
  plate overhanging both, the tunnel wall (52 m), corridor = the interior
  room, arena. Phases (`physics/tutorial_course.hpp`, 19 + done): `k_name`
  (the tutor asks the name in chat; answer → `player_name`), move, jump, step,
  ski, bowl exit, building, gap, fire (ball launcher, 3 unshielded blocks),
  `k_room` (walk in, x ≥ `k_room_entry_x_mm`), `k_shielded` (pistol granted;
  first landed hit on the first shielded block), `k_disc` (disc launcher S;
  destroy it), `k_grenades` (bouncy explosives + regen hint; throw unlocked;
  destroy the second), lessons, boss (`k_boss_name` "BOSS_2D", roster tag in
  session.cpp; `bossLoadout` grenade sticky/kinetic), the view steps. No
  chaingun. Checklist is zone-scoped (`zoneStartPhase`/`zoneEndPhase` =
  phases sharing a `sectionSpawnXmm`): a finished zone stays listed all green
  with "You may proceed to the next task (move right)." until the ego's x
  reaches the next zone's spawn x. Section spawns use `sectionSpawnZmm` via
  `makeSpawnStateOnSurface` (never the roof). The tutor (`k_tutor_agent_id`
  101, spectator "unbound-tutor") posts every phase message to chat
  (`takeTutorLines`). Gates per phase in `app/tutorial_input`
  (`bind_weapon_slot_1` from fire, `throw_grenade` from `k_grenades`).
  `ui/tutorial_view` (`tutorialNameFromChat`, placeholders `{chat}` `{slot1}`),
  `app/tutorial_boss` (`bossInput` writes `aim_target`; target behind →
  alternate sticky grenade / shotgun, still bobbing), `app/tutorial_channels`.
  HUD: `HudState::slice_view` hides the minimap and resolves `keymap set=auto`;
  `bar_stat_visible` hides bars and their grouped panel until their phase;
  17-element default layout (speed bar right-centre, `keys` keymap left of the
  weapons box; caps show the bound key, clipped/abbreviated); UP/DOWN caps read
  the composite `up_jump`/`ski_down` actions. F3 toggles 2D force arrows.
- **Spawn selects the loadout's default slot, never melee** (2026-09-06
  `0ed675e`; the tutorial director's own spawns arm the same guard through
  `takeFreshEgoSlot()` since the 2026-09-07 findings merge): every sim thread in `app/session.cpp` (local, listen host,
  joining client) arms a self-disarming `ego_slot_override` on each fresh
  spawn so the latched pre-spawn input's stale `desired_slot` is not read by
  `stepWorld` as a switch to melee; it disarms when the render thread's value
  agrees. Pinned in `session_test` for all three paths.
- **Jet tank drains to zero; 200 ms initiation rule** (`89c9345`): the jet drain
  keeps a milli-energy remainder (`PlayerState::jet_drain_millis`) so the
  pool really reaches 0; a fresh press needs energy for `k_jet_initiate_ms`
  = 200 ms of thrust at the suit's own drain rate, a burn in progress runs
  to 0 (`PlayerState::jetting` doubles as the latch). Wire format 14.
- **Loadout arm line: Utility / Weapon / Grapple** (PLAN-loadout-deployable-category merged 2026-09-30 `68e722d`): the arm combo picks a category; "Utility:" then shows the chassis combo (throwable chassis, Deployable last) and either the payload combo or Protector/Marker (Protector greyed as "Protector (heavy)" where the suit cannot carry it). Pure helpers in `app/loadout_screen.hpp`; no config change.
- **Loadout screen v2: two columns with a stats panel** (landed 2026-09-19
  `81b3dc1`, PLAN-loadout-screen-v2; design in git history of
  `docs/plans/PLAN-loadout-screen-v2.md`; PLAYTEST §CF). `loadout_stats`
  moved to `physics/loadout_stats.hpp` (`:types`; `LoadoutStats` with the
  full suit block, `capacity_rows` (`capacityPipRows`: one pip row per suit capacity slot with the weapon position that occupies it, since PLAN-loadout-capacity-pips-and-grenade-descriptions, merged 2026-09-23 `00a37b3`; replaced `ClassCount`), `WeaponStats` incl.
  magazine/reload/splash, `arm_line` always "Arm: …", `arm_can_handle_flag`,
  `k_arm_flag_warning`). `app/loadout_panel_model.hpp` builds the right
  column's lines (rate two decimals); `app/loadout_screen` draws rows and
  pickers left, suit / capacity / focused weapon / arm + red flag warning
  right; weapon combos sized to the longest name; grenade submenus hidden
  for non-grenade arms; since `00a37b3` the capacity block is ImGui pip
  circles ("1 medium ●●●", "2 large ●●●○") and a grenade arm shows
  `grenadeChassisDescription` / `grenadePayloadDescription` lines and combo
  tooltips. `serve` `GET /loadout_tables` feeds the browser's
  loadouts tab (nine cards, same blocks, JS mirrors of `capacityHolds` and
  `capacityPipRows`; `chassis`/`payloads` are `{token, description}` objects). The
  settings menu's loadouts section carries `loadoutHintText` + an "Open
  loadout screen" button. Viewer: `--menu-focus melee|weapon_1..4|arm`,
  scene `ui_f_loadout_screen_heavy_focus.sh`.
- **Loadout free slots: positions and a per-suit capacity count** (landed
  2026-09-19 `9fd9a93`, PLAN-loadout-free-slots; design in git history of
  `docs/plans/PLAN-loadout-free-slots.md`; PLAYTEST §CE; KEYS "Weapon slot
  1-4"). `InventorySlot::k_weapon_1..4` are plain positions (wire index
  unchanged; `suitWeaponSlotCount` light 2 / medium 3 / heavy 4);
  `SuitCapacity`/`suitCapacity` (light {1,1,0,0}, medium {1,1,1,0}, heavy
  {1,1,1,1} per class) and `capacityHolds` — a cumulative ladder: a smaller
  weapon may ride a larger class's share, never the reverse (a heavy may
  carry two mediums; a medium may carry three pistols; a large weapon never
  fits a medium); `weaponFitsLoadout(loadout, slot, weapon)` is the one
  filter (the screen's `weaponOptionsForSlot(Loadout, slot)` sees the other
  positions' picks); `validateLoadout`; `sanitizeLoadout` keeps the first
  weapon that fits and clears later ones. `categoryOfSlot`,
  `weaponCategoryFitsInventoryCategory` and `weaponFitsSlot` are gone. Mounts
  (`heldMountForSlot`/`idleMountForSlot`) key on the weapon's own category.
  The arm slot is unchanged (sidearm/small class, also for `arm_only` rows).
  Config: `loadout_N_weapon_1..4`; every position offers the full weapon
  list; the old keys `loadout_N_sidearm/small/medium/large` are read-only
  aliases (`canonicalLoadoutKey`, two-phase `parseGameConfigDomain`: the new
  key wins in either line order; never written, never in the schema). Wire
  format 31. Loadout screen labels read "slot n". Reviewer: mergeable after
  KEYS wording (done); no art-critic round (PLAN-loadout-screen-v2 replaces
  the screen).
- **Mine behaviour: timed arming, no friend-or-foe, alert, a hover mine that
  hovers** (landed 2026-09-19 `370b755`, PLAN-mine-behaviour; design in git
  history of `docs/plans/PLAN-mine-behaviour.md`; PLAYTEST §CD; supersedes the
  mine rules in the entry below). A mine is inert for `k_mine_arm_delay_ns`
  (3 s; `mine_arm_remaining_ns`), then `mine_armed` with `mine_armed_at =
  now`. Armed: no friend-or-foe (developer decision 2026-09-15) — contact by
  ANY live, non-spawn-held agent (its own `suitRadiusMm` + the mine radius)
  detonates; the nearest agent entering the capture radius raises
  `mine_alert`; once alerted, that nearest distance rising again (retreat)
  detonates; damage detonates as before. Hover chassis (`mine`):
  `ChassisProperties::hovers` — no gravity, `k_mine_air_drag_coeff`, settles
  into a mid-air deployable below `k_mine_settle_speed_mm_s` or after
  `k_mine_settle_max_ns` (measured 0.94 s / 3.07 m for a full throw); bounces
  off walls on the way. Wire format 30. Presentation:
  `render::mineDisplayColor` (dark brown `k_mine_color`; red for
  `k_mine_arm_flash_ns` 200 ms when it arms; 4 Hz red blink while alerted) in
  both backends; `SoundKind::k_mine_armed` (one beep) and `k_mine_alert`
  (double beep) through `app::MineSoundEdges` on the host, local and client
  paths (no cue for a mine first seen already armed long ago). Scene
  `trace_f_mine_alert.sh`; `scene_viewer` now draws the simulated
  `world.deployables`. Reviewer: mergeable; one orchestrator fix (contact per
  agent, not only the nearest). Art critic: mergeable, the alert blink is
  unmistakable at 9 m; readability follow-up in ISSUES "Mine-behaviour
  leftovers".
- **Deployables: ground mines and the protector turret** (landed 2026-09-07
  `f440adf`; design in git history of `docs/plans/PLAN-deployables.md`;
  PLAYTEST §BA). The arm slot's item (`ArmItem`, `physics/arm_item.hpp`:
  grenade | `k_protector_turret`; `Loadout::arm_item`, the protector needs a
  suit with ≥ 5 grenade slots — heavy) and a new grenade chassis
  `GrenadeChassis::k_ground_mine`. F (`bind_throw`) places instead of throws
  when the arm holds a deployable: `deployPlacement` (2 m along the crosshair,
  probed down onto the terrain, clearance-checked) → `placedDeployable`.
  `DeployableKind` on `DeployableState` (`physics/deployable.hpp`); ids from
  `WorldState::next_deployable_id` (replay-deterministic; `GameServer::addDeployable`
  mints from it). Mines: hover mines convert on settling (`mineFromProjectile`),
  ground mines are placed; `stepMine` arms on approach and detonates when the
  nearest agent's distance rises again, on contact, or on damage, chain-reacting
  in the same tick (distances are capsule-SURFACE distances since
  PLAN-mine-nearest-surface, merged 2026-09-19 `c381f1c`, PLAYTEST §CJ:
  `mineSurfaceDistanceMm` in `physics/deployable_step.hpp`; `mine_nearest_mm`
  now holds a surface distance; the single nearest agent masks farther ones by
  design; contact outcomes unchanged); nothing distinguishes friend from foe; a mine outside the
  play bounds vanishes without a blast. Protector: tower + dome + barrel
  (`deployableHalfExtents`), `stepProtector` tracks the nearest hostile
  large/slow projectile within its radius and fires chaingun rounds with lead
  aim at 1/s — never at players, but its rounds hurt whoever they hit (CSV "no
  automation" is honoured, "your own fault" rule by developer decision); a
  second protector replaces the first without a blast. Tick order and the
  pair rule in `world_step.cpp`; wire format 18 (`next_deployable_id`, per-kind
  fields, `SpawnRequestData.arm_item`, all range-checked). Config
  `loadout_N_arm_item`, loadout screen/stats, HUD arm row from
  `armCapacity`/`armReloadNs` (1 pip / 50 s for the protector; "Ground Mine"
  display name). 3D: mine as an orange disc, protector as a blue-grey tower+dome
  with a 90 mm barrel protruding a dome radius; `scene_viewer --deployables`,
  scene `deployables.sh`. Findings merge 2026-09-07 (wire format 19): mines are team-owned —
  `stepMine` counts only agents hostile to the mine (`hostileToDeployable`
  for `PlayerState`), so the placer and teammates never trigger it; the
  protector's yaw is rate- and acceleration-limited (`k_protector_turn_rate_max`
  π rad/s, `k_protector_turn_accel_max` 2π rad/s², fires only within
  `k_protector_fire_aim_tolerance_rad`; `DeployableState::aim_yaw_rate`) so one
  player's volleys from one side are all tracked while a siege from two sides
  loses shots; its rounds draw a tracer on their first frame; its shield shell
  is the medium suit's capsule mesh (same radius) buried to the dome top.
  Findings phase 1 (2026-09-07, format 21): the developer's tuning (4π rad/s,
  8π rad/s²), fire as soon as the lead is within `k_protector_fire_cone_rad`
  (π/4), and after the target is gone a `burst_remaining` of
  `k_protector_burst_shots_after_target_lost` (3) rounds at the frozen last aim,
  reacquiring immediately; tests assert relations, not numbers. Critic: barrel still reads as a nub at eye level, no team
  colour on deployables — ISSUES.
- **Deployables: destructible placed boxes** (landed 2026-09-05, `78f14a6`; design
  in git history of `docs/plans/PLAN-deployables.md`; playtest folded into
  PLAN-tutorial-map). `physics/deployable.hpp` `DeployableState{id, center,
  half extents, yaw, team, hitpoints, shield, shield_max, last_damage}` on
  `WorldState::deployables`; `deployableSolid` turns one into the same
  `StructurePrimitive` box the map uses, and every contact query
  (`surface_contact`, `volume_contact::classifyFaceSupport`, `step`,
  `stepProjectile`) takes a solids span = map structures + deployables, so
  agents stand and ski on them and rounds stop at them
  (`ProjectileState::impact_solid`, transient). Damage: direct hits via
  `projectileImpactDamage`, splash via `applyExplosionForce`'s nearest-point
  rule, `damageLands(source_team, target_team, friendly_fire)` — no self-
  exemption, the owner's own shot hurts it; shield regens through
  `stepDeployableShield`; `DeployableDamageEvent`/`DeployableDestroyedEvent`;
  destroyed ones are pruned at the end of `stepWorld`. Wire: snapshot format
  11, deployables only in `k_full`, `k_snapshot_format_version` (16) exported
  (byte 4). Server: `GameServer::addDeployable`/`removeDeployable` between
  ticks — the only producer today (no placement UI; the tutorial map places
  them). Render: 2D quad + hitpoint/shield bars, 3D box + translucent shield
  shell, `deployableColor` by hitpoint fraction. No broad phase (ISSUES).
- **Impaler: crossbow bolts, magazines and the reload key** (landed
  2026-09-16 `9f156d4`, PLAN-impaler; design in git history of
  `docs/plans/PLAN-impaler.md`; PLAYTEST §CB; KEYS `bind_reload`).
  `ProjectileKind::k_bolt`/`k_bolt_ex` (count 9; gravity arrows, white-red /
  red palette rows), six `WeaponType` rows `k_impaler_s/m/l` (direct impact)
  and `k_impaler_ex_s/m/l` (explosive tip, 400 hp peak, count 27) with
  `WeaponSpec::magazine`/`magazine_reload` (`hasMagazine`); rating: impaler
  flat hit solved per size 823/763.6/810.4 (the magazine burst-then-reload
  cycle in `nominalDps`; non-monotonic because the plan's magazine/cooldown/
  reload numbers are not linear in size), ex-tip 150/140/150 %. Sim:
  `PlayerState::magazine_rounds[6]`/`magazine_reload_remaining[6]`,
  `PlayerInputState::reload_pressed` (wire format 28), `stepMagazine`
  (`physics_world.hpp`: fire decrements; empty or off-hand auto-reloads,
  off-hand at half rate; manual reload only on a non-full magazine; a reload
  that starts this tick blocks the same tick's fire; a swap-in with rounds
  left cancels a running reload, PLAN-dash-energy-and-magazine-swap), stamped at spawn/reset/
  `setAgentWeapons`. Key: `InputAction::k_reload`, `bind_reload = R` (out of
  the tutorial walkthrough; masked by the tutorial gates). HUD:
  `weaponRowFill` (reload fraction) and `weaponRowMagazineText` ("n/m").
  Presentation: crossbow part tables (long box + 2/4/6 limbs, `WeaponPart::
  roll_rad`, `crossbowLimbCount`, `crossbowSpinAngle` steps 2π/limbs per shot,
  frozen during reload; envelopes 193/234/275 from the exact limb bound),
  `render/bolt_pose.hpp` (cylinder along velocity), fire tones. Found on the
  way: `chaingunRingRadiusMm` counted any spinning part — now gated on
  chaingun barrels. Scenes `weapons_h_impaler_l_burst.sh`,
  `trace_c_impaler_burst.sh`. Reviewer: mergeable after doc lines + envelope
  fix (done); art critic: mergeable with follow-ups — the limb spin carries
  no information (rosette symmetry equals the step), see ISSUES "Impaler
  leftovers".
- **Shuriken launcher S/M/L: the direct-hit disc** (landed 2026-09-16
  `dac98af`, PLAN-shuriken-launcher; design in git history of
  `docs/plans/PLAN-shuriken-launcher.md`; PLAYTEST §CA).
  `ProjectileKind::k_shuriken` (count 7; 140 mm, 4 kg, no gravity, disc drag,
  5 s lifetime, no bounce, no explosion; palette hue 7 = white-blue
  0.85/0.95/1.0), wire format 27. `WeaponType::k_shuriken_launcher_s/m/l`
  after `k_disc_launcher_l` (count 21; config persists tokens, so saved
  loadouts are unaffected), rated `k_direct_impact` (targets 997.5 / 1246.9 /
  1496.3 dps; flat hit 498/623/748 at 500 ms, within 0.3 %). Thinner
  launcher envelopes than the disc's, `discRenderRadiusMm` 90/115/140,
  `isDiscLikeProjectile` (disc, shuriken) drives both renderers' disc pose and
  the shared 250 ms trail window; own fire tone. Scenes
  `weapons_g_shuriken_l_flight.sh`, `trace_b_shuriken_hit.sh`. Reviewer:
  mergeable after test gaps (filled); art critic, two rounds: mergeable as is
  — reads as a flat white-blue disc head-on, separates from the blue disc at
  30–45 m, vanishes silently where the disc blasts; leftovers in ISSUES
  "Shuriken leftovers".
- **Ski-jump exploit closed** (PLAN-night10-ski-jump-exploit, merged
  2026-09-21 `e846042`; design in the plan's git history is NOT available, the
  plan was never committed, see this entry and ISSUES; PLAYTEST §DB).
  `physics/movement.hpp` `jumpImpulse(suit, velocity, normal, direction)`: the
  directional boost is a top-up, `clamp(runTopSpeed - v along direction, 0,
  jumpDirectionalBoost)`. Developer decision 2026-09-21: jump triggers are
  rate-limited, `PlayerState::jump_cooldown_remaining` set to
  `suit.jumpMinIntervalNs()` (`k_shared_jump_min_interval_ns`, 1400 ms) on a
  jump; a press while it runs is ignored, not queued. It has to exceed the
  ~930 ms hang time to slow the landing-redirect hop chain at all, so a press
  within about 470 ms of landing from a single hop is refused. Flat ground,
  30 s of jump spam: Light 12300 mm/s against 9990 plain (was 14867 with the
  cap alone, unbounded before). Snapshot format 38. Goes away with a charged
  jump.
- **Shield flash** (PLAN-night9-shield-flash, merged 2026-09-21 `00de0ab`;
  design in the plan's git history; PLAYTEST §DA; scenes
  `tools/scene_viewer/scenes/shield_flash_{a,b,c,d,e}_*.sh`). A suit's shield
  border (2D) and shell (3D) no longer show permanently or blink while
  regenerating: `applyDamage` stamps `PlayerState::last_shield_block` when the
  shield absorbs anything (never melee, shock, zero shield, spawn hold or a
  suppressed friendly hit), and `render/shield_flash.hpp` `shieldFlashAlpha`
  fades it exponentially to zero at 600 ms, aged against the state's own
  timestamp like the hurt ring. 3D peaks at the shell's old 0.3 alpha, 2D at
  0.9. Deployables keep the permanent, regen-blinking shell
  (`shieldDrawBorder` primitive); the HUD bar and its regen pulse are
  unchanged. Snapshot format 37. Suits now show their plain team colour.
- **Shock lance** (PLAN-night8-shock-lance, merged 2026-09-21 `5995a7a`;
  design in the plan's git history; PLAYTEST §CZ; scene
  `tools/scene_viewer/scenes/shock_lance_a.sh`). `WeaponType::k_shock_lance`
  (before `k_arm_throw`; snapshot format 36) is a second melee-slot weapon:
  `physics/melee_table.hpp` `MeleeSpec::shock` / `energy_cost` (250). A swing
  commits only with start-of-tick energy at or above the cost and pays it after
  the tick's regen, hit or miss; a hit takes 25 % of the TARGET's energy as
  armor damage, overcharges it, pushes at half the blade's knockback, never
  drops a flag. Blade unchanged. The melee slot is now a loadouts config field
  (`loadout_N_melee`, N screen combo, browser panel select, `/loadout_tables`
  `melee_weapons`). Blade box and trail draw `k_shock_hue` via
  `render/visuals.hpp` `meleeBladeColor`; the HUD melee row dims below the
  cost. `k_arm_throw` and `k_none` rows also carry `SlotCategory::k_melee`:
  scan the melee slot by type. Bots and the tutorial keep the blade.
- **Melee follows the view pitch** (PLAN-night7-melee-pitch, merged 2026-09-20
  `9fb7af2`; design in the plan's git history; PLAYTEST §CY; scenes
  `tools/scene_viewer/scenes/melee_pitch_{a,b}.sh`). A swing latches
  `PlayerState::melee_swing_pitch` next to the yaw at commit (rule now in
  `step()`'s Doxygen). `physics/weapon_pose.hpp` `meleeSwingDirection` /
  `meleeSwingNormal` span the tilted swing plane; `resolveMeleeHits` tests
  3D reach, the arc in that plane and a thickness of target half height plus
  attacker radius, and knocks back along the 3D direction; `meleeBladePose`
  and the trail tilt with it. Pitch 0 draws as before, but the level hit
  volume is not identical (3D reach, a thinner vertical band). Snapshot
  format 35. Bots swing with whatever pitch they hold.
- **Hover-mine model** (PLAN-night6-hover-mine-model, merged 2026-09-20
  `8e1c290`; design in the plan's git history; PLAYTEST §CX; scenes
  `tools/scene_viewer/scenes/hover_mine_{a,b,c,d}_*.sh`). A hover mine, thrown
  or settled, draws two spinning discs of the settled mine's radius: a
  horizontal one in `k_mine_color` carrying the arm flash and alert blink, a
  vertical one in the payload hue. Angles come from `render/hover_mine_pose.hpp`
  `hoverMinePose(t_ns, id)` (two periods, phase from the id). 2D keeps the disc
  slice plus a pulsing vertical spin line. `DeployableState::mine_hovers` is a
  render hint the sim never reads; snapshot format 34. Ground mines keep
  night2's flat disc and payload plate.
- **Mines are neutral** (PLAN-night5-mines-neutral, merged 2026-09-20
  `b040e1a`; PLAYTEST §CW). `placedDeployable` and `mineFromProjectile` stamp a
  `k_mine` with `team_id = 0`, so any agent's shot or blast destroys it with
  friendly fire off (turrets and boxes keep the placer's team). `owner` is
  unchanged: kill credit, the per-owner cap and the HUD pip crossout still
  work. The mine's own blast carries `source_team = 0` and therefore lands on
  the placer's teammates whatever `friendly_fire` says (documented at
  `applyExplosionForce` and `stepWorld`). No wire change, nothing visible.
- **Weapon-row pips, pistol magazine** (PLAN-night4-weapon-pips-pistol-magazine,
  merged 2026-09-20 `481ba4f`; design in the plan's git history; PLAYTEST §CV;
  scene `tools/scene_viewer/scenes/weapons_pips_a.sh`). Every weapon row with a
  discrete round count draws one pip per round in its bar area
  (`render/weapon_pips.hpp` `weaponRowPipFills`, cap `k_weapon_row_max_pips` =
  12; static fill by rounds, one left-to-right sweep while reloading, the
  shotgun's two pips follow its cooldown); the name no longer carries
  "rounds/capacity" (`weaponRowMagazineText` stays for a magazine over the
  cap). The pistol is a 12-round magazine sidearm: 100 ms cooldown, 1 s reload,
  per-shot damage unchanged, rating-exempt; it inherits the generic magazine
  rules (spawn full, `bind_reload`, off-hand auto-reload). No wire change.
- **Window mode** (PLAN-night3-fullscreen, merged 2026-09-20 `89facca`; design
  in the plan's git history; PLAYTEST §CU; KEYS "Cycle window mode"). Graphics
  key `window_mode` = `borderless` (default) / `fullscreen` / `windowed`
  (`config/window_mode.hpp`: tokens and `nextWindowMode`); `app/window_mode_apply.hpp`
  `applyWindowMode` switches the SDL window and falls back to windowed on any
  SDL failure. F11 and Alt+Enter cycle it anywhere; key, settings-menu edit and
  an out-of-band pixel-size change share one top-of-frame block in `main.cpp`
  that re-creates the renderer and saves the active graphics domain. A renderer
  that fails twice closes the game cleanly. Never run on a display by an agent.
- **Payload colour language** (PLAN-night2-color-redesign, merged 2026-09-20
  `924850c`; design in the plan's git history; PLAYTEST §CT; scenes
  `tools/scene_viewer/scenes/color_{a,b,c,d}_*.sh`). One hue per grenade
  payload in `unbound/common/weapon/projectile_palette.hpp` (moved from `world/` by PLAN-move-projectile-palette-narrow-overcharge, `687613d`; the hues are `Color` now) (`payloadHue`: explosive red,
  kinetic orange, shock cyan = `k_shock_hue`; draw sites go through
  `projectileDisplayHue` / `render/visuals.hpp` `colorForProjectile`): grenade
  body, trail and blast in both backends, a flat payload plate on a mine's top
  face (`mineCoreColor`), and the grenade arm-row pips. The rail is bright
  yellow-green, lighter than the mortar's green. `k_overcharge_color` derives
  from `k_shock_hue` (cyan, was yellow). Minimap shot and blast dots stay flat
  orange (no payload in `OverviewShot`/`OverviewBlast`). No sim, wire or config
  change.
- **Fired grenades are kinetic** (PLAN-night1-launcher-kinetic, merged
  2026-09-20 `ca30532`; design in the plan's git history; PLAYTEST §CS).
  Thumper and grenade launcher S/M/L spawn `GrenadePayload::k_kinetic` at half
  `damage_percent` and half cooldown (DPS kept). The forced flag drop is now
  exclusive to a THROWN grenade (`weapon == k_arm_throw`); a fired round's
  blast push comes from `physics/grenade.hpp` `kineticImpulsePercent`, capped
  by `k_fired_kinetic_push_cap_vs_disc` (0.666). With today's yield table the
  cap does not bind: fired and thrown both resolve to 200 %.
- **Upward dashes pay their gravity loss** (PLAN-dash-gravity-loss, merged 2026-09-26
  `1f388b8`): `dashImpulse(suit, up)` subtracts `k_gravity * up * burn` for the z component of
  the final unit dash direction (after the grounded projection), clamped at 0; level and
  downward dashes are bit-identical to before. One site in `step()` serves the decide and the
  late/apply path. The heavy's vertical lunge is gone.
- **Shock payload and forced flag drops** (landed 2026-09-19 `fe4f8da`,
  PLAN-shock-payload-flag-drop; design in git history of
  `docs/plans/PLAN-shock-payload-flag-drop.md`; PLAYTEST §CC).
  `GrenadePayload::k_shock` (count 3; loadout choice, mines and grenades):
  `physics/shock.hpp` `shockHitpoints(energy, fraction)` = 25 % of the
  target's current energy scaled by the falloff (a full-energy light takes
  250), overcharge (`PlayerState::overcharge_remaining_ns`, set even at 0
  damage inside the blast; never blocks jet drain). Since PLAN-overcharge-state
  (merged 2026-09-20 `d9a206f`, PLAYTEST §CO) overcharge is ONE state of
  `k_overcharge_ns` = 1 s (`physics/shock.hpp`; was 2 s and shock-only),
  `isOvercharged(state)` in `physics/state.hpp`, started by a shock or by the
  agent's own dash (a dash raises it to at least the suit's
  `dashOverchargeNs()`, never lowering it; a shock to at least 1 s). While it lasts: no energy
  regen, no arm action (charge cancelled, a committed throw's release
  suppressed with its consumable not refunded, arm-slot fire refused with the
  cooldown untouched, an attached grapple cut; these gates read the tick-start
  state), no flag grab/return/capture and a carried flag drops at the carrier's
  velocity (`dropFlagsOfOverchargedCarriers`; the flag rules read the post-step
  state, one tick earlier). Dash balance since
  PLAN-dash-energy-and-magazine-swap (merged 2026-09-22 `46fffd6`): `dashImpulse()`
  = `k_dash_jet_efficiency` (0.9, the one tuning knob) x the velocity jetting
  `dashEnergyCost()` would add (~5.3 / 9.4 / 32 m/s), and the dash overcharges
  for `dashOverchargeNs()`, the regen time of its cost (since PLAN-landing-and-dash-balance `93cf2f0` every dash costs 4/5 of the pool, 800 / 1600 / 3200: one strong dash per full bar, overcharge 1.6 / 2.13 / 3.2 s);
  the dash tick itself still regenerates. Input: `dash_while_carrying` (default false)
  swallows the dash while the arm holds the flag; the sim has no such rule.
  Seen since PLAN-overcharge-visuals (merged 2026-09-20 `d567eee`, PLAYTEST
  §CP): `render/overcharge_visual.hpp` `k_overcharge_color` and
  `overchargeBlinkOn(overcharged, now)` (the odd half-periods of
  `k_shield_blink_half_period_ns`, opposite to the shield-regen blink); 3D: a
  yellow silhouette ring via `EntityRenderer::addOutlineCapsule` (a fourth,
  front-face-culled pipeline, alpha `k_overcharge_outline_alpha`, body and team
  colour untouched); 2D: a second border in `drawPlayer`; HUD: the arm row
  greys out for the whole second and a yellow pulse blinks over the energy bar
  and the arm row (`drawOverchargePulse`); the " OC" text suffix is gone.
  Since PLAN-hud-ring-split (merged 2026-09-29 `efef403`, PLAYTEST §ET) there are two rings around
  one border at `ringLayout(h)` = 1.1 x the former ring's middle radius, width h/12: the overcharge
  ring inside it (alpha 0.54, `overchargeRingVertexAlpha` rising to the border) and the hurt ring
  outside it, always red (`hurtRingVertexAlpha` fading outward, floor 0.2, peak 0.6), whose bearing
  arc reaches `hurtRingOuterPx` = border + width x (1 + `k_hurt_arc_extra_width`); `hurtRingRadii`,
  `hurtRingRadialFactor` and `hurtRingUsesOverchargeColor` are gone. The history below describes the
  single ring they replaced.
  Hurt ring since PLAN-hurt-ring (merged 2026-09-20 `2f7ce04`, PLAYTEST §CQ;
  snapshot format 33): `PlayerState::last_damage_yaw` (16-bit world yaw,
  written only by `recordDamageDirection` after a hit that removed hitpoints:
  direct hit = where the round flew in from, explosion = blast centre, melee =
  the attacker) rides the wire; `render/hurt_ring.hpp` (pure: `hurtRingAlpha`
  = peak x (1 - t)^2 over 400 ms, `hurtRingRadii` h/6..h/4,
  `hurtRingRadialFactor`, `hurtArcScreenAngle`, `hurtArcWeight`,
  `hurtRingUsesOverchargeColor`) drives one vertex-coloured mesh drawn by
  `drawHurtRing` inside the crosshair element: red like the hit marker, yellow
  while overcharged, a 60 degree brighter arc toward the source; the 2D slice
  view draws the plain ring. Scenes `hurt_ring_a..d`.
  Since PLAN-hud-overcharge-ring-and-minimap-fov (merged 2026-09-22 `0f02577`):
  `overchargeRingAlpha` holds `k_overcharge_ring_alpha` (0.6) for the whole
  overcharge, whatever caused it, and each vertex is
  `hurtRingVertexAlpha` = clamp(max(damage x arc, overcharge) x radial).
  Further: `k_shock_impulse_percent` 50. `Explosion::payload`,
  `ExplosionEvent::impulse_percent`, wire format 29. Forced drops:
  `DamageEvent::flag_drop` (`FlagDropKind`) is set only by a landing direct
  hit of a `k_grenade` projectile with payload kinetic (`k_conc`: the flag
  flies off along the hit at `k_flag_conc_speed_mm_s`) or shock
  (`k_in_place`: zero velocity), never on a self-hit, a spawn-held or a
  friendly-fire-suppressed target; the event is emitted when `removed > 0 ||
  flag_drop != k_none` (a zero-energy carrier still drops), and zero-amount
  events are ignored by kill attribution and both hit-confirm paths.
  `applyForcedFlagDrops` runs right after `resolveProjectileCollisions`;
  `applyFlagHits` scales its blast push by `impulse_percent` and exempts the
  flag the same explosion just dropped in place. HUD: the energy text gains
  " OC" while overcharged. Viewer: `--grenade <chassis>:<payload>` for the
  ego; scenes `trace_d_kinetic_conc.sh` (flag +4000 mm in 50 ticks),
  `trace_e_shock_drop.sh` (+64 mm). Reviewer: one must-fix (zero-energy
  carrier kept the flag) fixed and pinned through `stepWorld`. No art-critic
  round (the only visible change is the " OC" text).
- **Developer hand-tuning 2026-09-19 (`c30b9b6`) and its fix-forward
  (`506910c`)**: mortar drag 4.5e-6/mm, blast radius 12 m, impulse 12e6
  kg·mm/s, peak 1200, launch speed 100 m/s; chaingun barrel draw radius 30 mm.
  Fix-forward kept every number: chaingun envelopes regrown (S 115, M 155,
  L 325×160), mortar cooldown 1.8 → 2.1 s so the 1200-damage row stays on its
  rating (571 vs 562.5 dps; SUPERSEDED by PLAN-chaingun-mass-mortar-unique,
  merged 2026-09-20 `20f028b`, PLAYTEST §CR: the mortar is a unique, unrated
  row again at 1.8 s, ~667 dps, `ratingApplies(k_mortar)` false; the chaingun
  round weighs 0.15 kg instead of 0.25 and every row firing it got +2 hp flat
  damage, so nominal shot damage and dps are unchanged while its push on a
  flying flag drops to ~1.2 m/s per round), `MortarShell`'s authored constants in
  `projectile.hpp` synced with the `projectile_properties.hpp` table (the
  entity class is the authored source, the table its documented copy — a
  hand-tune must touch both; see ISSUES "Two sources for projectile numbers").
- **Weapons rating baseline** (landed 2026-09-16 `bbd046e`,
  PLAN-weapons-rating-baseline; design in git history of
  `docs/plans/PLAN-weapons-rating-baseline.md`; PLAYTEST §BZ).
  `physics/weapon_rating.hpp` (`:types`): `k_baseline_dps` = 750 (the disc
  launcher S: 500 hp blast / 0.667 s), size factors sidearm 75 / small 100 /
  medium 125 / large 150 %, profile factors explosive 100 / direct-impact 133
  / sustained 66 / alpha-striker 50 % (`DamageProfile` on every `WeaponSpec`
  row), `targetDps(slot, profile)`, `nominalShotDamage`/`nominalDps` (the
  kinetic term from the now-public `k_damage_per_joule`), `ratingApplies`
  (railgun, ball launcher, melee, arm throw, none exempt), `k_rating_tolerance`
  15 %. Retuned to the rule: pistol flat hit 22→88, shotgun 27→79, thumper
  150 % at 0.8 s, chaingun S/M/L 28/26/24.7, grenade launcher cooldown 400 ms,
  mortar 1.8 s; every rated row within 1.2 % of target (`weapon_rating_test`
  pins the relation, never the literals); the loadout screen's `dps_estimate`
  is `nominalDps`. Side effects: the tutorial boss's pistol hits ~4× harder
  (16 → 56 hp), the protector turret's chaingun-S rounds 2 hp softer.
  Reviewer: mergeable as is.
- **Weapons balance: bullet yield, +50 % radii, thumper, modular grenades**
  (landed 2026-09-03, `2f36e21`; design in git history of
  `docs/plans/PLAN-weapons-balance.md`; PLAYTEST §AB). Bullets carry
  `WeaponSpec::flat_hit_damage` on top of the kinetic formula; every blast
  radius ×1.5; the thumper is a sidearm grenade launcher (`k_impact` chassis,
  2 s cooldown). Grenades are `physics/grenade.hpp` `{chassis, payload}`
  (`bouncy|impact|sticky|mine` × `explosive|kinetic`), chosen per loadout
  (`Loadout::grenade`, 18 `loadout_N_grenade_chassis/payload` config keys,
  loadout-screen combos), spawned by the arm from `PlayerState::grenade`;
  `stepProjectile` dispatches on `chassisProperties(chassis)`;
  `Explosion::impulse_percent` lets kinetic payloads double knockback at half
  damage. Pouch: `grenadeCountForSuit` 3/4/5, `PlayerState::grenades_ready`,
  sequential refill `k_grenade_reload_ns` (10 s each); HUD pips via the pure
  `grenadePipFills` + `drawGrenadeRow`. `stepArm(release_locked,
  grenades_ready)` is the melee-throws-grenade fix. Loadout capacity is one
  ladder sidearm ≤ small ≤ medium ≤ large. Wire: new `ProjectileState`/
  `PlayerState`/`Explosion`/`SpawnRequestData` fields with range checks.
- **Findings pass 2026-09-07/08 (protector, mines, arm, barrels, railgun beam)**
  (landed 2026-09-08, merge of `worktree-agent-af452b4a8838731d8`; design in
  git history of `docs/plans/PLAN-protector-arm-mines-findings.md`; PLAYTEST
  §BC). Wire format 23. Projectile trails are seeded from the muzzle for every
  kind (`seedTrail` in both backends uses the round's pre-step position); the
  railgun's shot is one beam from the muzzle along the fired velocity to the
  impact/despawn point (`render/visuals.hpp` `beamSegment`, `isBeamTrailProjectile`,
  `beamTrailAlpha`), drawn in every camera; since PLAN-rail-beam-visibility
  (merged 2026-09-19 `dcd00ad`, PLAYTEST §CG) it holds full for `k_beam_hold_ns`
  (1.3 s) and fades over `k_beam_fade_ns` (0.2 s) in both backends, the beam-kind
  list lives in `physics/projectile_properties.hpp` `isBeamProjectile`, and
  `RemoteProjectileReconstructor` keeps a finished beam round frozen for
  `k_remote_beam_linger` (200 ms) and no longer drops it on a same-batch
  despawn, so a late remote slug is seen at least once. Two real defects surfaced by it: `projectile.cpp`'s map-edge
  clamp clipped one axis and left the others at full-tick travel (bending any
  round that crossed an edge within a tick — only the 49 m/tick slug ever did;
  now the whole segment scales to the first crossing, a one-way determinism
  change for edge crossings), and `core/vec3.hpp`'s `normalized()` does integer
  division on integer-rep quantities (the two railgun callers normalise as
  doubles; the template hazard is ISSUES). Mines: no lifetime — a placed or
  settled mine lives until destroyed; the pouch refills only up to capacity
  minus the owner's live mines (`liveMineCountForOwner`, `step()`'s defaulted
  live-mine count), the HUD crosses those pips out (`HudState::live_owned_mines`);
  `GameServer::resetAgent` detonates the agent's own mines when the new loadout
  carries none (`armCarriesMines`), and since `f6414c0` starts a respawned pouch at
  capacity minus the agent's live mines or markers (`livePlacedCountForArm`; run log D10, O4). Since 2026-09-29 (PLAN-grenade-pouch-persists `e585cea`) the pouch and its running refill carry over death and respawn: `GameServer` records each live, non-flag agent's pouch after every tick, and `resetAgent` applies `game/arm.hpp` `carriedArmPouch(last, dead_for, suit, new_item)` (aged by the time dead, clamped to the new item's capacity) before the live-placed trim; the local respawn rebuild carries the ego's; `resetWorld` (map change, `/restart`, `/mode`), `removeAgent` and a first spawn start full; since `a7b60c4` every round or match boundary (not a continuous match's end) erases the records and sets every live non-flag agent full minus its live placed items (`refillPouchesForNewRound`), and a flag carrier is recorded as the empty pouch, so dying with the flag respawns from zero. Arm: 400 mm segments on every suit (no suit
  scaling), idle first segment down / second up, windup a tall Z beside the
  pack (seg1 exactly up, seg2 down), the throw sweeps below → behind → over the
  right shoulder; elbow joint sphere in both backends; the thrown/placed object
  now spawns on the tick the swing ends (`k_arm_throw_swing_ns` after the
  commit) so departure matches the hand; pinned: every arm point ≥ capsule
  radius + segment radius from the axis in every phase. Chaingun barrels sized
  from the round's radius (`k_chaingun_barrel_radius_mm`), envelopes regrown.
  Add-ons: `static_assert` protector radius == medium suit radius, dead
  tolerance constant removed, `\brief`s, `@throws` for `burst_remaining`.
  Critic (three rounds): item 0 verified on `rolling_hills` (the default 16 m
  viewer floor stops the slug at its wall); should-fix: the ego's own beam
  starts 0.3 m from the camera and reads as a cone in first person, a shot
  fired dead away from the chase camera is edge-on and invisible, the Heavy's
  joints scale with the suit while the segments do not (a bead chain) — ISSUES.
- **Grapple and protector numbers in `//unbound/common`** (PLAN-arm-item-extensions, merged
  2026-09-26 `fdace24`): every grapple and protector tuning number is a `weapon::Grapple` /
  `weapon::Protector` extension row (`unbound/common/weapon/grapple.hpp`, `protector.hpp`); the
  turret gun is `Protector::gun`; `NewtonF64` lives in `unbound/common/units.hpp`. Values
  unchanged. The constant names in the paragraphs below predate the move.
- **Grapple rope: bends around structures, legible misses** (landed 2026-09-15
  `e6f7c27`, PLAN-grapple-rope; design in git history of
  `docs/plans/PLAN-grapple-rope.md`; PLAYTEST §BR). `grappleCast` takes the map
  and returns `GrappleCastOutcome` (`k_attached` / `k_ground` via
  `clearanceAlong` / `k_miss`); a ground hit retracts the hook to the hand over
  `k_grapple_retract_ns` (400 ms), a miss flies the whole cord off along the
  aim at `k_grapple_flyoff_speed_mm_s` and fades over `k_grapple_line_ns`.
  While attached, `updateGrappleBends` (`grapple_step.hpp`) wraps the rope
  around `worldSolids` (up to `k_grapple_max_bends` = 2 bends, one wrap and one
  unwrap per tick, self-touch excluded with a 1 mm-padded probe) and
  `applyGrappleTethers` pulls from `grapple_bends[0]` with the rest length
  reduced by the tail; a third bend cuts like F. `PlayerState` carries
  `grapple_bends/_bend_count/_miss/_cast_origin`; wire format 26.
  `physics/grapple_pose.hpp` `grappleRopeGeometry` is the one polyline both
  renderers draw (the 3D fly-off leg goes through the translucent pass).
  Reviewer: mergeable as is; art critic: mergeable after the fade fix (done);
  leftovers in ISSUES "Grapple-rope leftovers". Two replay scenarios pin a
  wrap→unwrap and a three-pillar cut.
- **Grapple physics — a rubber band with a hard stop** (landed 2026-09-13
  `461f37d`, PLAN-grapple-physics; design in git history of
  `docs/plans/PLAN-grapple-physics.md`; PLAYTEST §BN). The hook attaches to a
  structure/deployable (`k_world`), an agent's capsule centre, or a free flag's
  pole midpoint (`physics/grapple_state.hpp` `GrappleTargetKind`;
  `grappleCast` returns a `GrappleHit` and sweeps flags; `PlayerState::
  grapple_target/_id/_rest_length_mm`). `physics/grapple_step.hpp` (`:sim`,
  pure): `tetherImpulse` — a linear spring from rest length to
  `grappleMaxLength` (`k_grapple_stretch_ratio`, `k_grapple_min_stretch_mm`,
  `k_grapple_full_stretch_force`), then an inextensible stop with a Baumgarte
  bias, impulses split by inverse mass (`k_flag_mass_kg` for flags, immovable
  world); `applyGrappleTethers` runs in `stepWorld` after
  `resolveAgentCollisions`, detaches on a lost/dead/spawn-held target. F
  while attached cuts the cord (no shot spent, cooldown). Wire format 25.
  Both renderers gate the cord on `grappleCordVisible`; the 3D cord has a
  screen-space width (`k_grapple_line_target_px` 2.5 px, near end pushed
  ≥ 0.6 m from the camera) since the art critic's round. `replay_test` pins a
  stretched agent tether and a world-anchor tether bit-for-bit. Critic
  2026-09-13 (two rounds): cord persists, endpoints correct, pull confirmed;
  leftovers in ISSUES "Grapple leftovers".
- **Session view: one published game-state struct** (landed 2026-09-16
  `052a2cd`, PLAN-session-view; design in git history of
  `docs/plans/PLAN-session-view.md`; PLAYTEST §BX). `app/session_view.hpp`
  (inside `app:session`): `SessionView` (world split by the local id, roster,
  stats, spawn markers, match with events, chat, session info, team count,
  ping, timing, hit, optional tutorial view; every pointer member non-null
  after the first publish) and `SessionViewBuilder` (`setWorld` = the old
  `publishWorld`, rarely-changing vectors keep their shared_ptr until set
  again; one builder per producing thread). The three thread mains publish one
  `SnapshotBuffer<SessionView>` in place of seventeen buffers; `publishWorld`
  is gone; mid-tick flushes remain only for the connecting client's
  SessionInfo and the bodiless view on a map change. The session's data types
  (`PlayerTag`, `PlayerScore`, `ChatLineTag`, `MatchEventTag`,
  `MatchViewState`, `SessionInfo`, `SpawnMarkerTag`, `HitConfirmation`) moved
  to `render/session_types.hpp` (`render:api`) so `ui` can derive from them
  without depending on `app`: `ui/session_derivations.hpp` (`scoreRowsFrom`,
  `chatOverlayLinesFrom` with an explicit `chat_input_open`, `eventLogFrom`,
  `announcementsFrom`); `app/hud_state.hpp` `hudStateInputFrom(view,
  ShellHudInputs)` (mines counted for the followed agent while spectating);
  `egoContextFrom(SessionView)`; `app/tutorial_shell.hpp` `TutorialShell`
  (name capture, key-picker and player-config latches, completion — four
  one-shot actions). `TutorialChannels::view_out` removed. main.cpp 3019 →
  ~2820 lines (the plan's "< 2000" was not reached; the rest is orchestration
  the plan marks out of scope). Reviewer: mergeable after two must-fixes
  (done); no art-critic round (no visual change intended).
- **Structure outline union: no seams between touching structures** (landed
  2026-09-16 `48785ec`, PLAN-structure-outline-union; design in git history
  of `docs/plans/PLAN-structure-outline-union.md`; PLAYTEST §BW).
  `render/structure_mesh.hpp`: `StructurePlanarFace`, `creaseContinues` and
  the four `k_outline_*` tolerances (coplanar normal 1e-4, plane 1 mm, touch
  10 mm, edge inset 5 mm); `buildStructureMesh` collects every box/wedge face
  and arc straight end cap, then suppresses (writes `k_no_edge_mm` into that
  edge's slot) every crease edge whose three sample points just beyond the
  edge lie inside a coplanar face of another structure. Concave creases (a box
  on a deck) keep their lines; a 5 mm gap counts as touching, 50 mm does not;
  arc shells/rings/lips never partner. Brute-force O(F²), deterministic, once
  per map load. Reviewer: mergeable after one test gap (filled). No
  art-critic round: the viewer cannot frame a real multi-structure base (agent
  at the origin, one `--box`) — see ISSUES "Structure-outline leftovers".
- **Weapon presentation: barrels, muzzles, the railgun and grapple in the
  arm's hand, heavy stow, flag framing** (landed 2026-09-16 `2b9dab2`,
  PLAN-weapon-presentation; design in git history of
  `docs/plans/PLAN-weapon-presentation.md`; PLAYTEST §BV). Chaingun barrels
  draw at `k_chaingun_barrel_draw_radius_mm` 12 (physics radius unchanged),
  rounds at `k_chaingun_round_draw_radius_mm` 8 with the trail following the
  drawn head (`projectileHeadRenderRadiusMm`); sim change: `muzzlePoint` for
  chainguns is the ring's top (`chaingunRingRadiusMm`). Railgun envelope
  60×60×550 half-extents; the arm-slot weapon is never in the back stack:
  `armKeyframes(k_weapon)` stows it behind the right shoulder tilted up and
  `armWeaponBoxPose` (arm_pose.hpp) hangs the box off the hand, following
  `slotSwitchProgress` into today's `k_right_shoulder` held pose (grip inset
  0, muzzle unchanged). Chaingun-round tracers (chaingun, shotgun pellets,
  protector turret) are tapered cones since PLAN-chaingun-tracer (merged
  2026-09-19 `89c1d98`, PLAYTEST §CI): `ui/projectile_tracer.hpp`
  `buildTracerCones`, `render/entity_visual_tuning.hpp` `usesConeTracer`,
  `EntityRenderer::addTranslucentOrientedCone` (6-argument frustum overload) and
  a per-ring `radius_range` uniform in `shaders/entity.vert` that is {1,1} for
  every other draw; other kinds keep the sphere streak (`drawTracer` in
  `renderer3d_impl.cpp`). Since PLAN-rail-idle-and-crosshair (merged 2026-09-19
  `bf75a48`, PLAYTEST §CH) the idle hand is lowered in world z so the idle
  box's top stays at `idleArmWeaponTopZ` (the held pose's top at a level
  heading, pitch-invariant; `detail::idleArmWeaponDrop`), `solvePosture` always
  runs for `k_weapon`, and the railgun has its own crosshair group
  `weapon:railgun` (ring + dot, `defaultCrosshairLines`, mirrored in
  `defaultCrosshairFileText` and `configs/default.crosshair.cfg`). Grapple: `armKeyframes(k_grapple)` is the firing
  posture always; `grappleMuzzlePoint` (the shoulder muzzle) is the sim cast
  origin in `world_step.cpp` and the rope's player end in both renderers; a
  launcher box (`k_grapple_launcher_half_extents_mm` 40×40×250) is drawn in
  the hand with its muzzle exactly there. `WeaponMount::k_left_shoulder_stowed`
  for large weapons (20° back from vertical, pull-back `half_y·cos20° +
  half_z·sin20°` + `k_stow_gap_mm` so no corner enters the capsule). Flag:
  `armKeyframes(k_flag)` carry hand above/behind the right shoulder, lean
  weights 0.8/0.2/0.5, `projectedPatchFraction` (flag_pose.hpp, pure metric)
  pins 0.05 ± 0.01 on medium/level/90°/16:9 (`heldFlagPose` now `\pre
  arm_item == k_flag`). The hand draws in the plain body colour when an item
  hangs off it. Reviewer: mergeable after one fix (done); art critic: two
  blockers fixed (launcher drawn, railgun tail); leftovers in ISSUES
  "Weapon-presentation leftovers".
- **Arm kinematics: a three-segment constrained chain** (landed 2026-09-15
  `51926be`, PLAN-arm-kinematics; design in git history of
  `docs/plans/PLAN-arm-kinematics.md`; PLAYTEST §BU). `physics/arm_chain.hpp`
  (`//src/unbound/physics:arm_chain`, deps `core` only): `ArmChainSpec`
  (segment lengths, bend limits, root cone, rate cap), `ArmPosture`,
  `postureViolation`, `solvePosture` (FABRIK, ≤ 16 passes, constraint
  projection), `advancePosture` (rate-limited step), `posturePath` (pure,
  stateless path in 10 ms sub-steps). `physics/arm_pose.hpp` rebuilt on it:
  `ArmPose{root, joint_1, joint_2, hand}`, `armKeyframes(ArmItem)` (idle
  triangle behind the back, windup above the right shoulder, release at
  `throwOrigin`), `utilityArmSpec(suit_scale)` / `armPhaseSpec(phase,
  suit_scale)` — developer decision 2026-09-15: segment length (300 mm),
  radius and keyframes scale with `suitOffsetScale`, joints ≈ segment
  thickness (1.1/1.2), slight capsule clipping tolerated
  (`k_arm_capsule_clip_tolerance_mm` 60); windup and return are paced over
  their whole phase (`k_arm_windup_pace_margin`), the throw swing at 40 rad/s.
  Both renderers draw three segments and four spheres; the hand is drawn in
  the darkened body colour. Sim change: the grapple cast origin in
  `world_step.cpp` is `throwOrigin` (was the drawn hand). Reviewer: two rounds,
  mergeable; art critic: two rounds, mergeable (hand reaches the port on every
  suit, fold reads as a triangle); leftovers in ISSUES "Arm-kinematics
  leftovers".
- **Arm alternatives: the arm as a weapon slot (railgun) and the grappling-hook
  dummy** (landed 2026-09-07 `9a70d34`; design in git history of
  `docs/plans/PLAN-arm-alternatives.md`; PLAYTEST §BB). `ArmItem` gains
  `k_weapon` and `k_grapple`; `InventorySlot::k_arm` is a sixth slot (capacity
  small, every suit, occupied iff `arm_item == k_weapon`, never numbered nor the
  spawn default); `WeaponType::k_railgun` (`WeaponSpec::arm_only`: fits only
  the arm slot; any sidearm/small weapon fits it too). F / `bind_weapon_slot_arm`
  select the arm slot with a weapon arm; the utility arm throws/places as
  before; the grapple fires on F's release edge (`stepArm` needs a positive
  charge before any launch — the zero-spin-up auto-launch found by the critic
  is pinned). Railgun: `ProjectileKind::k_rail_slug`, 5000 m/s, 100 ms, no
  gravity, `isSmall`, 1.5 s slot cooldown, pouch ammo 3/4/5 refilled one per
  30 s, ≈ 250 hp per hit (kinetic + `flat_hit_damage` 180), cyan cylinder mock
  above the right shoulder (`WeaponMount::k_right_shoulder`, mirror of the large
  slot) and in the back stack at index 5 when holstered; the trail window is
  1.5 s. Grapple dummy: `physics/grapple.hpp` `grappleCast` — a 50 mm sphere
  swept 40 m in fixed ~1 m segments (range-independent precision) against
  structures/deployables/agent capsules (terrain and regions ignored) —
  `PlayerState::grapple_anchor`/`grapple_remaining_ns` (1 s) on the wire, a
  pink cord hand→anchor in both backends, 3/4/5 shots, 30 s refill, 1.5 s
  cooldown; no physics yet. Config `loadout_N_arm_weapon`, loadout screen arm
  + arm-weapon combos, stats line, HUD arm row per item, `SpawnRequestData`
  six weapons, wire format 22 (v20 arm fields + v21 `burst_remaining` in one
  ordering). `EgoContext::arm_item` feeds the keymap. Scene viewer:
  `--arm-item`, `--box <mm>` (a 2 m cube ahead as a target), scenes `arm_b..f`.
  Critic 2026-09-07 (three rounds): everything shown and correct except the
  railgun's shot itself, which is nearly invisible (dim dotted smudge, gone in
  400 ms) — merged on the developer's word with the fix as phase 2's first
  item; should-fix: the weapon body shares the team/effect cyan, the arm row
  draws ammo pips and the reload sweep in two tints of one orange, the cord is
  a 1–2 px hairline at 12 m.
- **The arm slot** (landed 2026-09-03, unplaytested; design in git history of
  `docs/plans/PLAN-arm-weapon.md`): `WeaponType::k_arm_throw` / `ArmThrow`
  is a sixth weapon type that is never a hand weapon (`k_hand_weapon_count`
  = 5; the cycle, slot keys and `step()`'s switch never select it, also not
  from the wire). `ArmItem` (`physics/arm_item.hpp`, grenade only today) is
  what the arm holds. `stepArm` (physics_world.hpp, pure, integer ns) runs
  every tick beside the hand weapon: `throw_held` (latched input, `bind_throw`
  = F) spins up `arm_charge_ns` to `k_arm_spinup_ns` (500 ms); a launch fires
  on release once charged, or immediately when charge is reached on a tap;
  then `arm_cooldown_remaining` (1 s) blocks the next commit.
  `spawnThrownProjectile` shares the hand-weapon spawn helper (velocity
  inheritance, muzzle point), so the grenade is the launcher's projectile at
  the arm's slower launch speed, straight along aim. Since 2026-09-03 the
  shell starts **above the eye**: the throw origin is the capsule axis
  shifted up by `height/2 − k_arm_throw_eye_inset_mm` (150 mm, the
  first-person camera's inset) per suit, then stepped out along the aim like
  the hand path (which stays byte-identical). The HUD's bottom-right weapon
  list carries a fixed **arm row** after the occupied slots (`armItemName`),
  its bar filling with charge while spinning up and draining with the
  cooldown afterwards. No lob mix yet (ISSUES "Weapons / gunplay").
- **Melee attack on E** (landed 2026-09-03, unplaytested; design in git history
  of `docs/plans/PLAN-melee-slot.md`). `physics/melee_table.hpp` (`MeleeSpec`,
  `meleeSpec(type)`: swing 250 ms, cooldown ~700 ms, range, half-angle,
  armor damage, knockback) is a leaf beside the weapon table; the weapon
  table's melee row has `pellets == 0`, the "never spawns a projectile"
  marker. `PlayerInputState::melee_pressed` (edge from `k_melee_attack`,
  `bind_melee` = E) or slot 0 + fire commits a swing in `step()`:
  `melee_swing_remaining_ns`, `melee_cooldown_remaining`, `melee_swing_yaw`
  (the sidearm stays in hand); while the swing runs, hand fire and the arm's
  launch are locked and resume the tick it ends. `resolveMeleeHits`
  (physics_world.hpp, pure, in `stepWorld`): attackers then targets in vector
  order; horizontal range + radius, vertical half-heights, arc by
  `half_angle_cos` against the yaw (yaw 0 = +x, counter-clockwise seen from
  +z), `damageLands` team rules as projectiles; a hit calls
  `applyArmorDamage` (shield untouched), adds the knockback impulse and emits
  a `DamageEvent` only when armor was removed (dead targets are skipped), plus
  one `MeleeSwingEvent` per swing. Local `SoundKind::k_melee_swing`; a wedge
  drawn from state in both renderers (`addMeleeWedge`, 2D slice-projected).
  Wire format 9. Remote clients hear no swing sound and the HUD shows no melee
  cooldown (ISSUES "Weapons / gunplay").
- **Weapon definitions live in `//unbound/common/weapon`** (PLAN-weapon-common-cleanup,
  merged 2026-09-26 `0363c91`). Every weapon, projectile, payload, behavior and category
  definition, the arm predicates, `armThrowWeapon`, `k_default_arm_throw` and
  `weaponFromName` are in `unbound/common/weapon/weapons.hpp`; physics keeps launch speed,
  damage percent, magazines and the shotgun pattern in `weapon_table.hpp`. A blast's push
  and payload come from its source weapon's `weapon::Explosion` row (a mine: the hover mine
  of its payload, ground mines included); `k_bullet_heavy` is gone; snapshot format 39. The
  catalogue paragraphs below predate the move: `projectile_kind.hpp`/`ProjectileKind` now read
  `weapon::ProjectileType` in `unbound/common/weapon/projectile_type.hpp`.
- **A projectile's weapon is its only identity** (PLAN-projectile-weapon-identity,
  merged 2026-09-26 `4667a24`). `ProjectileState` has no kind/chassis/payload; body,
  behavior and payload come from `weapon` (`projectile.hpp` helpers); a thrown mine flies as
  its own `k_mine` body. Events, `Explosion`, trails and predicted blasts carry the weapon
  only. The arm is `PlayerState::arm_weapon` (set from the loadout at spawn; `GrenadeSpec`,
  `grenade` and `stowed_arm_item` are gone; the loadout layer is built on the throwable's
  `WeaponType`); a flag release restores `armItemForWeapon(arm_weapon)`. The wire rejects an
  `arm_weapon` outside the arm slot or with a mismatched `arm_item`, a projectile weapon
  with no body and a blast source with no `weapon::Explosion`. Snapshot format 42.
- **Flag hit volume and mass** (PLAN-flag-hit-volume-and-mass, merged 2026-09-26 `07181d0`).
  The flag body is 10 kg and every push on it (blasts, pair exchanges, unearthing) is scaled by
  `k_flag_impulse_scale` (0.1), so a blast nudges it instead of launching it and a thrown flag
  flies about sqrt(2) further. `flag_hit_volume.hpp` gives it a real hit volume (pole plus cloth
  patch): flying flags meet rounds through `sweptSphereFlagHit` in the pair pass, and planted
  flags are obstacles that end triggering rounds and reflect bouncing ones.
- **Projectile map edge** (PLAN-projectile-map-edge, merged 2026-09-27 `58069d1`). The map edge is no longer a surface for rounds: every round except the flag (`k_landing`) flies past it with no contact of any kind, is stamped `ProjectileState::left_map_at`, and expires silently `k_out_of_map_fade` (1 s) later; both renderers fade its head and trail by `outOfMapFade` (beams keep their own fade). A contact before the crossing still wins unless it leaves the round within 2 mm of the crossing point and still moving out (so resting and rolling rounds cross). A round crossing this tick still takes the direct-hit agent sweep (run log D10). Snapshot format 48. Rules in `physics/projectile.hpp` (`stepProjectile` map-edge `\detail`).
- **Projectile pair contacts** (PLAN-projectile-pair-contacts, merged 2026-09-26 `69913b5`).
  In the round-round pass a round that `triggersOnProjectileContact` (impact and sticky rounds,
  bouncy rounds past their window) ends at the contact; the other takes the inelastic push and
  flies on; two bouncing rounds exchange velocity at the lesser restitution and stop at their
  contact points; a pair overlapping at tick start keeps its positions and is pushed apart. No
  round is rewound to its tick start, so the mid-air freeze is gone.
- **Impact behaviors everywhere** (PLAN-weapon-behavior-everywhere, merged 2026-09-26
  `1552ca3`; design and contact-rule table in git history of the plan). One
  `contactRule(p, now)` decides bounce, stick, hover, proximity and hard fuse from the
  weapon's behavior and `Fuse` row: impact rounds end on first contact; bouncy rounds bounce
  inside their window (mortar 2 s), then explode on the next contact or in proximity; sticky
  rounds (sticky grenade, ex-tip impaler) stick to surfaces or attach to a player
  (`k_attached`, carried by `carryAttachedProjectiles`) and end by their countdown only;
  thumper and impact/sticky grenades have a 5 s hard fuse (lifetimes 6 s). Stuck, attached
  and loose rounds (free with a running countdown) skip the agent, pair, blast-push and flag
  passes; a round that sticks this tick still gets the direct hit on its segment. Joined
  clients get `k_attach` events (`NetGameEvent` 114 bytes). Snapshot format 43.
- **Loadout weapon cards** (PLAN-loadout-weapon-cards, merged 2026-09-26 `f23b625`). The N
  screen's right column shows one card per occupied slot (Melee, 1-4, Arm) with the slot's
  stat lines; hovering an option in an open list previews it in amber with signed deltas
  (green better, red worse, reload inverted); hovering a closed combo highlights and scrolls to
  its card. Model: `app/loadout_panel_model.hpp` (`WeaponCardView`, `SlotPreview`).
- **Inventory: slots, weapon variants, loadouts as data** (landed 2026-09-03,
  unplaytested; design in git history of `docs/plans/PLAN-inventory-system.md`).
  `physics/weapon_table.hpp` is the one `constexpr` catalogue (`WeaponType`
  with 16 values incl. `k_none`, `WeaponSpec` per row from
  `csvs/unbound - numbers - weapons.csv`: slot category, projectile kind,
  launch speed, cooldown, fire mode, `damage_percent`, pellet count;
  `k_shotgun_pattern` six deterministic pellet offsets with distinct `up_mix`
  so the fan survives the clamped slice). `physics/loadout.hpp`: five
  `InventorySlot`s (melee, sidearm, small, medium, large; `suitHasSlot` per
  suit — Light has no medium/large), `Loadout`, `validateLoadout`,
  `defaultLoadout(suit)`; sidearm/melee are flat categories, small/medium/
  large rank by capacity (`weaponCategoryFitsInventoryCategory`). The CRTP
  weapon classes, `k_weapon_cycle_order` and `k_hand_weapon_count` are gone;
  `weapon.hpp` is table reads. `PlayerState` carries `weapons[5]`,
  `current_slot`, `slot_cooldown_remaining[5]` (off-hand slots reload at half
  rate); `PlayerInputState::desired_slot` (range-checked at decode) replaces
  `desired_weapon`; the keymap's 1–5 / next / prev / last select slots and
  skip empty ones. `SpawnRequestData` carries a `Loadout`; `GameHost` validates
  it and falls back to `defaultLoadout` (the client cannot spawn an invalid
  one); `makeSpawnState(map, x, y, loadout)`. Shotgun fires `pellet_count`
  projectiles with `pellet_index` offsets; `ProjectileState::damage_percent`
  scales direct-hit damage and `Explosion::damage_percent` the peak damage
  (never the impulse). **Deliberate play change:** the chaingun moved off the
  sidearm onto the s/m/l slots, so Light no longer carries chaingun + disc;
  its default is pistol + disc(s). Wire format 8.
- **Loadout screen and nine loadouts as config** (landed 2026-09-03,
  unplaytested; design in git history of `docs/plans/PLAN-loadout-screen.md`).
  A `loadouts` config domain (`configs/default.loadouts.cfg`, 54 fields
  `loadout_<1-9>_{name,suit,sidearm,small,medium,large}`; suit tokens
  `light/medium/heavy`, weapon tokens from `weaponConfigToken` — `pistol`,
  `disc_launcher_s`, … `none`; `weaponFromConfigToken` is the inverse) seeded
  from `defaultLoadout` for 1–3. `app/loadout_config` bridges config ↔
  `Loadout` (`installLoadoutChoices` fills the enum choices at startup in both
  binaries; `loadoutFromConfig` sanitizes), `physics/loadout_stats` derives the
  readout, `app/loadout_screen` is the ImGui modal on **N** (rows 1–9,
  suit/weapon combos, Select / Save / Revert; owns the keyboard like the
  config menu, mouselook released). Map-screen keys **1–9** pick a loadout
  (were 1/2/3 suits). `sanitizeLoadout` (physics/loadout.hpp) repairs any
  loadout so `validateLoadout` holds; the server uses it as the fallback for
  an invalid spawn request. The browser panel has a loadouts tab (labels Title
  Case, values tokens). `setEnumFieldChoices` mutates the descriptor table
  once at startup (asserted).
**One ski field for floors, slopes and walls** (PLAN-ski-and-attach-remodel merged 2026-10-01 `1fb45e5`; High pair; design in `git show 1fb45e5^2:docs/plans/PLAN-ski-and-attach-remodel.md`; run log `docs/reports/2026-10-01-ski-and-armor-series.md` D4, D5): while ski is held and a surface is in range (`physics/ski_field.hpp`: `skiSurface`, nearest single surface — a nearer floor hides a wall), the skier hovers in a 10 cm layer (`skiLayerAccel`, spring capped at g/2; gravity's normal component fades over the layer ramp), steers by a rate-limited `ski_heading` (`stepSkiHeading`), and an edge removes lateral speed up to `skiEdgeCap` (forward = rails, forward+side = arc, side = braking slide; omni follows the fall line). Ski + direction below 8 m/s still runs on the legs. Wall lock: on a ≥ 60° face, ski held plus the side key toward the face (`AttachMode::k_side`, the new default; the away key releases) locks `ski_locked`; the lock heading follows the wall's horizontal line at the heading rate (entering while falling or flipping S/view slides down meanwhile — accepted), and a thrust-funded assist (`skiLockAssist`) holds the body; any tick the assist is wanted gets no regen (like jetting), so an empty pool stays empty and the skier slides; a jump leaves along the face normal. The old attach/grip/edge-hold/carve/fresh-grab machinery and `wall_supported` are gone; the HUD arrow shows iff a lock face is near (`skiLockFaceNear`, `FrameScene::ego_attach_face`); the refused flash is gone; crouch drop halved (55/80/85 mm); the dish tilts with `ski_normal` and is round when omni. Region-boundary sweep fix: a body touching a boundary at tick start moves laterally in pieces of at most half a radius with push-outs (step 11). Structure roofs now vector jets like terrain. Snapshot format 60. Surface impacts above 15 m/s normal speed still cost armor (unchanged). Pictures `/tmp/unbound_sv/ski-remodel/r1/`, `r2/` (attach arrow unphotographed). Unconfirmed by a human: PLAYTEST §GW. The paragraphs below on structure-face attach, staying on the face, the edge hold and the carve describe the model this replaced.
**Ski board visuals and the lock line** (PLAN-ski-board-visuals merged 2026-10-03 `c720a28`; four rounds, the third and fourth with the developer's design (run log D10, D11, D13, D14); design in `git show c720a28^2:docs/plans/PLAN-ski-board-visuals.md`): the ski dish is a thin lens with its top at the soles (`render/ski_dish.hpp`: `skiDiscOverGround` thins it near touchdown; `skiDiscGroundFit` lifts it over dips up to `maxSkiFootLift` = 25 % of leg and shrinks both radii only where the capped lift still leaves the rim buried; lift and shrink blend through `approachSkiDishShape`); the feet stand on the lifted board with deeper knees (`BodyMotion::foot_lift`, filled by the renderer; none with `body_motion` off or on a lock). Landing preparation: `AgentBody::ski_preparing` (a falling skier within `k_ski_prepare_range` = 1 m of a surface) drops into the crouch before touchdown. Wall lock: the body leans 10° into the face and the feet/board 45° (`k_ski_lock_board_lean`, `skiLockLeanUp`, `bodySoleFrame`, promise F); `ski_lock_assisting` lights steadying jets that fire only on pods for which exactly −board_up is clear (`ThrusterDemand::exact_only`; plate's aim rule untouched); first-person view rolls by `first_person_tilt_percent` (graphics, live, default 33) of the board roll (`Camera3D::roll`). Sim (D13/D14): a new lock on a structure or region wall needs `skiLockBoardClearance` ≥ 0 (the 45° board's low edge `skiLockMinHeight = r·sin45` above layer-0 terrain), and while locked the lock line rises with the ground (step 11b); terrain lock faces (half pipes) are exempt. Snapshot format 61; the kernel identity hash changed once (`0x95f54cabb3c683fe`, the two flags). `scene_trace` prints `skiing`, `ski_locked`, `ski_lock_assisting`, `ski_preparing`, `ski_axis`. Pictures `generated/sv/ski-board-visuals/r3/` (merged state); scenes `ski_board_a_landing.sh`, `ski_board_b_wall_lock.sh`. Unconfirmed by a human: PLAYTEST §GZ. **Mirrored lock lean** (PLAN-ski-lock-lean-and-laser-range merged 2026-10-03 `8101184`; design in `git show 8101184^2:docs/plans/PLAN-ski-lock-lean-and-laser-range.md`): the lock lean described above now points the other way: the body hangs `k_ski_lock_body_lean` = 7° out from the face (the largest whole degree that keeps promise G, the board within the ski layer), the board's sole faces the wall with its up tipped away (`skiLockLeanUp` along +n_h), the steadying exhaust is the board up with its vertical negated (down and away from the wall), the first-person roll goes away from the wall, and `skiLockBoardClearance` probes under the outer (low) edge. Kernel hash unchanged. Pictures `generated/sv/ski-lock-lean/r0/`, `r1/` (top views). Unconfirmed by a human: PLAYTEST §HB.

- **Movement constraint** (`physics/movement_constraint.hpp`): the session is
  either **clamped** to a vertical plane (the slice — default, the classic
  behavior) or **unclamped** (free heading: accel follows the input's
  quantized `view_yaw`, W/S forward/back + A/D strafe, momentum world-space;
  pitch never tilts thrust). Unclamped skiing is **directional along the
  held-key axis relative to the heading** (forward = yaw, diagonals = yaw±45°,
  side = yaw±90° — as if on a virtual slice along that axis); with no keys
  held it free-slides omnidirectionally. Discs uniquely ignore gravity
  (per-kind `affectedByGravity`).
- (SUPERSEDED 2026-10-01 by the ski field, `1fb45e5`) **Structure-face attach (wall/pipe wall-ride)** — unclamped only, explicit
  **press-to-attach / release-to-detach**. The grab is decided **at the contact
  itself**, inside the structure sweep in `step()` — at ski speed the body covers
  far more than the attach band per tick, so a start-of-tick band test misses
  almost every approach. Conditions are just: ski key held, the contacted face not
  overhanging (`normal.z ≥ -k_attach_overhang_slack`), and the **fresh-grab
  rule** `judgeFreshGrab(velocity, normal)` (surface_contact.hpp, landed
  2026-09-02): the body must be heading into the face (≥ `k_zero_velocity_threshold`
  along −normal — a brushing pass never latches, a strafe into the wall does)
  and its normal speed must be ≤ `k_attach_grab_max_normal_speed` (12 m/s).
  Not heading in falls through silently to the ordinary contact; too fast is
  refused — the ordinary obstacle bounce stands and the transient
  `PlayerState::attach_refused` one-shot fires (cosmetic, not serialized). The
  rule applies on both the contact path and the band path (`faceSupportsBody`,
  `classifyStructureSupport`, `classifyFaceSupport` take the velocity) and only
  to fresh attaches; an attached ride never re-judges. The contact itself
  resolves with the ordinary landing model (`resolveImpactVelocity`). Releasing ski detaches that same tick (`structure_supported`
  clears, the body falls); there is no speed-based peel-off. While attached, the
  attachment constrains only the normal direction: gravity acts along the face
  in full, friction is omnidirectional (`skiOmnidirectionalAccel`). With no
  movement key the **grip** brakes (`gripNormalLoad`, `applyGripBrake`,
  physics_world.hpp; velocity-space step at the end of the tick with a position
  correction): Coulomb friction `k_attach_grip_mu` off the clamp load plus a
  quadratic drag `k_attach_grip_drag_coeff`. The load is `k_attach_grip_preload`
  (1 g) on a plumb wall, preload + tension past vertical, and tapers to **zero**
  as the face presses the body (`k_attach_grip_taper`, ≈ 80° at rest, any
  pressed pipe swing) — sub-vertical faces are plain ski slides. The pool funds
  the load one tick ahead (`effective_load = min(1, energy / cost) · load`),
  drained through the edge-hold accumulator with `k_attach_grip_cost_factor`
  (1.0); on Light a regen-only pool funds half the hold, so an empty bar drifts
  down at ~1 m/s instead of parking or stuttering. Playtested 2026-09-02:
  park, drift, swing and refusal all as designed; open feel items in ISSUES
  "Physics / movement feel". Any held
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
- (SUPERSEDED 2026-10-01 by the ski field, `1fb45e5`) **Staying on the face** is three cooperating pieces, all attached-ride only.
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
- (SUPERSEDED 2026-10-01 by the ski field, `1fb45e5`) **The edge hold is a finite, energy-fed force, not a filter.** The attached
  ride's off-line cancellation exerts at most `k_edge_hold_max_accel` (demand
  past the cap passes through, so a hard downward-loaded attach sinks first
  and levels as the carve rotates velocity onto the line) and drains suit
  energy ∝ exerted accel (`k_edge_hold_cost_factor`; a fixed-point drain
  accumulator in `PlayerState` keeps fractional drain honest — never a free
  truncate-to-zero). At 0 energy the edge exerts nothing and the ride slides
  under gravity — a grind's natural end is the energy pool, no timers. The
  four `EdgeHoldEnergyTest` cases pin the self-terminating property
  (`cost_factor` ≳ 0.5 light / 0.75 heavy, else regen outpaces the drain — a
  real signal on retune, not a stale pin). Edge-balancing atop rails/pipe
  copings is a deliberate feature that falls out of the attach spring.
- (SUPERSEDED 2026-10-01 by the ski field, `1fb45e5`) **Speed-scaled, rate-capped carve** (`carveSpeedScale`,
  `k_ski_carve_max_omega`): `skiSteerAccel`'s authority grows with speed so
  turn rate `omega = a/v` does not collapse at ski speed, capped per tick so
  no free direction snaps. **Jet-gated active hold**: attached + ski + jet
  spends jet energy to null residual off-line velocity
  (`k_jet_hold_level_rate` / `k_jet_hold_cost_factor`) — explicit-intent
  height hold on a wall, on top of the passive edge.
- **NW speed park** on the shipped map (in `maps/rolling_hills_source`, 173
  structures): a launch ramp at the NW edge feeding west→east lanes — a
  rounded-edge half-pipe, six walls yaw-stepped 0°→90°, and a 6 m pipe run
  continuing in 270° segments whose gap rotates segment to segment
  (`sweep_start_rad` aims each opening) — the attach/edge/balance testbed.
- **Structure primitives** (`world/structure_primitive.hpp`, `.fpsmap`):
  yaw-only box / wedge / **thick-walled pipe**. A pipe's `radius_mm` is the ride
  surface; `thickness_mm` (default 300) extrudes the wall to the non-ride side
  (outward for concave, inward for convex), and `arc_edge` finishes each sweep
  end with a flat cut or a rounded lip (coping). Rendered solid (inner + outer
  shells, annular end faces, edge caps — `render3d/structure_mesh`) and collided
  solid (`capsuleArcOverlap` pushes out of the nearest of the two shells / end
  cap; the ride face stays at `radius_mm` so Phase 2 support is unchanged).
- **Map format** (`world/map_data`, `.fpsmap`): a single **unversioned DEV
  format** (magic `UNBNDMAP`) — the repo is the version of record, no in-file
  version or backward-compat readers (see GUIDELINES). Header + extent + N
  height/normal layers + a flat structure list + a flat region list (below) +
  a flat **spawn-zone** list and a flat **objective** list (below).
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
  a `spawn_zones` array and an `objectives` array (below).
  `ManifestSpec::placements`/`region_placements`/`zone_placements` must each be
  exactly as long as `structures`/`regions`/`spawn_zones` — `bakeMap` fails
  loudly on a mismatch rather than faulting or silently defaulting. `map_export` is the inverse (any `.fpsmap`
  → PNG + manifest source; a layer with any hole also exports its kind-mask
  PNG). The game/server load `.fpsmap` unchanged; the tools' stb_image /
  nlohmann-json deps are visibility-restricted and never enter the sim graph.
- **`./run_map_editor` — the map editor served from the repo root** (landed
  2026-09-15 `caccab3`, PLAN-map-editor-launcher; design in git history of
  `docs/plans/PLAN-map-editor-launcher.md`; PLAYTEST §BQ). `run_map_editor`
  (755, one `exec`) runs `maps/tools/map_editor_server.py`: stdlib
  `ThreadingHTTPServer` on `127.0.0.1:8765` (`--port`, `--no-browser`,
  `--maps-dir`, `--editor-dir`; exit 2 on a busy port) serving the static
  editor with `Cache-Control: no-store`, `GET /api/maps` (every valid
  `maps/<stem>_source/`, sorted — 17 today), `GET/PUT /maps/<stem>.unbmap`
  (packed on the fly / unpacked in place with `unpack --force` semantics after
  `manifest_entry_name == <stem>.json` and a clean `check_bundle`; nothing is
  written on any rejection), `POST /api/bake/<stem>` + `GET /api/bake`
  (`BakeJob`: one `bazel build //maps:<stem>_fpsmap_gen` at a time, 409 while
  running, status idle/running/done with exit code and a 20-line tail; a
  raising runner ends `done` with exit −1). Stem regex `^[a-z0-9_]+$` is the
  whole URL→path guard; `handle_request(...)` is the socket-free tested
  surface. Editor: `server.js` (`Editor.server`: `available()`, `listMaps`,
  `fetchBundle`, `putBundle`, `startBake`, `bakeStatus`), a map dropdown that
  opens with one click, Save writes back when served (still downloads under
  `file://`, which issues no fetch), a Bake button polling every second; every
  outcome goes through the status line. `maps/tools/README.md` documents it.
  Reviewer: one must-fix (BakeJob wedged on a runner exception, fixed
  `c3a098f`), mergeable. No art critic (nothing in-game). The coder smoke-ran
  the server with curl (list, round-trip PUT with a clean `git status`, the
  400/404/405/409 paths, a real Bazel bake); no browser has run the page.
- **Map bundles and the browser map editor** (PLAN-map-editor-web, merged
  2026-09-12 `ed1d143`; design in git history of `docs/plans/PLAN-map-editor-web.md`):
  `maps/tools/map_pack.py pack|unpack|check` moves one `maps/<name>_source/`
  directory to and from a `<name>.unbmap` zip (deflate, whole directory, byte-exact
  round trip on all 16 checked-in sources, stdlib only; `py_test`
  `//maps/tools:map_pack_test`). `maps/tools/editor/index.html` is a static,
  dependency-free page (classic scripts, `file://`, needs `DecompressionStream`:
  Chrome/Edge ≥ 113, Firefox ≥ 113, Safari ≥ 16.4) that opens and saves bundles
  and edits everything the manifest carries: raise/lower/smooth brushes on 16-bit
  layers, resample or crop/pad, structures, regions, spawn zones, objectives,
  play bounds, per-layer and bounds colours, plan view plus x/y section views
  from a placed observer, undo/redo, a validator mirroring the bake's rules.
  Usage in `maps/tools/README.md`. `src/unbound/world/testdata/editor_saved_manifest.json`
  pins the editor's JSON grammar against `parseManifest` (`MapCompileEditorGrammar`).
  The bundle is transport only: Bazel still bakes from `_source/`. **The editor
  has never run in a browser** — no JS runtime in the sandbox; PLAYTEST §BF.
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
- **Flag as projectile** (PLAN-flag-as-projectile, merged 2026-09-26 `e1e1de1`; supersedes
  the flight and hit rules below). A free flag flies as a `k_flag_throw` round through the
  projectile kernel (`launchFlagProjectile`, id `flagProjectileId(i, FlagState::launches)`,
  bit 62), one 20 kg body (throw about half as far, carry load about doubled); `k_landing`: it
  slides down walls and plants on the first floor it touches; `advanceFlags` mirrors, plants
  and erases the round, a flying flag without its round is held (joined client). A planted flag
  is unearthed by the tick's summed blasts (lift threshold); since PLAN-flag-blast-push (merged
  2026-09-29 `1f0ac04`) every blast push on a flag, free or planted, is measured from the nearest
  point of its hit volume (`flag_hit_volume.hpp` `nearestFlagPoint`, `flagBlastVelocityDelta`;
  horizontal away across the pole when the blast is inside, straight up on the axis), so a disc at a
  thrown flag's patch knocks it sideways, not down, and a floor blast beside a planted pole only
  nudges it sideways (no longer unearths it; developer judges by playtest, run log D13); direct hits
  on the pole do nothing. Forced drops run after the blasts (a carrier killed by a conc hit
  conc-drops). Flag rounds pass through players, deal no damage to deployables and are never
  a protector target; the grapple pulls flags through `launchFlagProjectile` (drag every other
  tick). Snapshot format 44. Departures from the plan: run log 2026-09-25 O5, D10, D11.
- **Flag physics — the flag as a body** (landed 2026-09-15 `14d23e8`,
  PLAN-flag-physics; design in git history of `docs/plans/PLAN-flag-physics.md`;
  PLAYTEST §BO). `heldFlagPose` is anchored at the throwing arm's hand
  (`armPose(...).hand`), leans in the yaw-only frame (pitch never enters: look
  down-left and the patch leaves the first-person frame) and is pulled
  `k_flag_charge_pullback_mm` straight back during windup. Flight: gravity +
  quadratic drag (`k_flag_air_drag_coeff`, 1e-5/mm). Since PLAN-flag-physics-2
  (merged 2026-09-19 `4a49cf5`, PLAYTEST §CK): landing sticks (velocity zero on
  every axis, a planted flag never slides; `stepDroppedFlag` and the ground
  friction constant are gone), a planted flag ignores direct hits, a flying one
  takes them at `k_flag_direct_hit_scale`, an explosion unearths a planted flag
  only when its own push reaches `k_flag_unearth_min_delta_mm_s` (each blast
  judged alone, vz floored at `k_flag_unearth_min_lift_mm_s`), and the throw
  speed is `flagThrowSpeed()` (the grenade throw's kinetic energy on 10 kg,
  ~14 m/s). Carrying costs speed since PLAN-flag-carrier-load (merged
  2026-09-20 `31628ca`, PLAYTEST §CL): while `arm_item == k_flag`, `step()` adds
  `flagCarryVelocityCorrection` (`physics/flag.hpp`: the flag's mass share of
  the tick's non-gravity velocity change plus the flag's own air drag) after
  the dash and before position integration; gravity is never shared (the
  states are listed in `step()`'s Doxygen); non-carriers are bit-identical.
  What follows describes the hit sums otherwise unchanged:
  `applyFlagHits` sums every
  hit this tick: a direct hit adds an inelastic share from the new
  `DamageEvent::impactor_mass`, an explosion pushes along blast → centre of
  mass (2 m up the pole), each contribution capped at 20 m/s; a pushed dropped
  flag re-enters flight. `k_flag_mass_kg` = 10 (one source with the grapple
  tether); unheld return default 60 s everywhere. Both renderers draw the pole
  along `pole_top - pole_bottom` (3D fix `d0b34eb`, 2D `drawSegmentRect`).
  Wire format unchanged (25). Reviewer: mergeable, nits only. Art critic (two
  rounds, `/tmp/unbound_sv/flag-physics/`): round 1 blocked on the vertical 3D
  pole cylinder; after the fix the carried flag reads as one object from the
  hand over the shoulder, first person unobstructed, verdict mergeable;
  unphotographed: flight/landing/slide (the viewer's thrower re-grabs the flag
  on landing) and the 2D pole — ISSUES "Flag-physics leftovers".
- **The flag — first pick-up-able object** (landed 2026-09-13 `ba2ba9a`,
  PLAN-flag; design in git history of `docs/plans/PLAN-flag.md`; PLAYTEST §BI).
  `physics/flag.hpp` (`:types` leaf): `FlagState` home/carried/flying/dropped,
  one per `k_flag_stand` objective (`initialFlags`), `flagTouches` (1.5 m ×
  ±3 m of the pole base), `armCanHandleFlag` (grenade or protector arm only).
  `physics/flag_step.{hpp,cpp}` (`:sim`, pure): `advanceFlags` (carried
  follows the holder, drops on death/disappearance, flying falls under gravity
  clamped to the play bounds and settles on the `clearanceAlong` ground, timed
  return `WorldState::flag_return_ns`), `resolveFlagTouches` (capture > grab >
  return, one action per agent per tick), `launchFlag` (F throws it like a
  grenade). `ArmItem::k_flag` overwrites the arm (`PlayerState::stowed_arm_item`
  restores it; grenades lost). Snapshot format 24: flags ride every snapshot.
  `flag_return_s` server key (default 30, 0 = preset) → `ModeRules` →
  `WorldState`. `GameServer` seeds `initialFlags(map)` and banks captures under
  `ScoringKind::k_captures`. `physics/flag_pose.hpp`: `flagPoseAt` /
  `heldFlagPose` (eye + 2.6 m fwd, 0.45 m right, 1.4 m up, unscaled — the
  1 m patch sits in the upper-right quadrant clear of the crosshair on every
  suit); both renderers draw pole + T-bar + vertical patch in the team colour
  and the stand (3 m disc + socket). `dangerous_crossing_t2`: both bases are
  three boxes with a 5 m × 5 m tunnel along the bridge direction, the pad boxes
  gone, the stands `ground_relative` objectives in the tunnels
  (`parseObjective` accepts `ground_relative`, rejects unknown keys). Scene
  viewer `--flags`, scenes `flag_a`/`flag_b`. Art critic 2026-09-13 (two
  rounds): patch axes and held pose fixed, verdict mergeable; the carried flag
  is visually unattached to the carrier and the tunnel, the stand on sloped
  terrain and the 2D backend are unphotographed (ISSUES "Flag leftovers").
  Developer round `f29bcb4` (2026-09-13): patch centred on the T-bar; the flag is
  carried over the right shoulder from the back, leaning up-forward so its
  corner stays in the first-person frame; a free (flying/dropped) flag is moved
  by direct hits (impactor velocity × 0.5) and by explosions within their blast
  radius (upward kick with falloff), never at home or in hand (`applyFlagHits`);
  the dangerous_crossing_t2 bases are the original 16 × 16 × 24 m block as four
  boxes with a 5 × 5 m side-to-side tunnel 2 m below the top. Round `c2aa740`:
  projectiles now hit a free flag directly (`resolveProjectileFlagHits`) and the
  red base's walls bake level with its slab (terrain-slope sampling fix).
- **Slice wars — the tug-of-war duel mode and `slice_valley`** (landed
  2026-09-13 `475eccc`, PLAN-slice-wars; design in git history of
  `docs/plans/PLAN-slice-wars.md`; PLAYTEST §BM). `ModeKind::k_slice_wars`
  (`game_mode = slice_wars`; preset: 2 teams, rounds, score_limit 0, warmup
  10 s, intermission 5 s). `server/slice_wars.hpp` (pure): the map contract
  `sliceWarsLayoutError` (odd zone count ≥ 3, one flag stand per team inside
  the end zones, every zone linked to a team-1 and a team-2 spawn zone), the
  front (`sliceWarsInitialFront`/`FrontAfterRound`/`FrontOf`), zone owners per
  front (`sliceWarsZoneOwners`, closed zones `k_zone_closed`), the defending
  team at an end slice, `sliceWarsCapturer`, `sliceWarsProtector` (a world-owned
  turret `k_slice_wars_turret_offset_mm` toward the attacker). `GameServer`
  hooks: a kill moves the front and both duelists respawn fresh in the new
  front's zones, flags home, deployables cleared; only a capture at the last
  slice ends the match; intermission rotates the ladder. `MatchStateData::
  zone_owners` rides `k_match_state` (u8 count + bytes, decode-checked) and
  feeds `spawn_select`, the picker overlay dimming (`FrameScene::
  spawn_zone_effective_teams`, `teamOfFill`) and the HUD `front: slice k/n`
  readout (`MatchHudView::front_label`). `main.cpp` and `server_main.cpp`
  refuse to host slice_wars on a map that fails the contract. Map
  `maps/slice_valley_source` (`gen_slice_valley.py`): a 120 × 300 m valley,
  five slices, five spawn circles per side, a level 26 m plateau with the flag
  stand at each end (art critic 2026-09-13, two rounds: the plateau lifted
  above the rim and levelled so the turret sits flush; leftovers in ISSUES
  "Slice-wars leftovers"). `maps/tools/README.md` documents the contract.
- **Map zones with linked spawn zones; editor v2** (landed 2026-09-13 `fd373f4`,
  PLAN-map-editor-v2; design in git history of
  `docs/plans/PLAN-map-editor-v2.md`; PLAYTEST §BL). `world/spawn_zone.hpp`:
  `MapZone` (kind `capture`, name, footprint, authored `owner`), `GameMap::zones`,
  `SpawnZone::zone_index` (`k_spawn_zone_unlinked` = the old behaviour),
  `effectiveSpawnZoneTeam(map, zone_owners, i)` — unlinked → the zone's own
  team (bit-identical to before), linked → the live owner from the span, else
  the authored owner; `k_zone_closed` refuses every team. Manifest `zones`
  array and `zone:` link on spawn zones (parse/validate/serialize/export,
  `.fpsmap` round trip, all maps rebaked). `server/spawn_select`'s three
  entry points and `render/spawn_zone_mesh` `buildSpawnZoneFills` take the
  owners span (every caller passes `{}` today — no runtime ownership yet,
  that is a game-mode plan's job). Browser editor v2 (`maps/tools/editor/`):
  toolbar strip, editable property panel, drafts, section-view edge drags
  (opposite edge fixed, z edges as before), keyboard nudges, capture zones
  [7] with linked spawn zones. Nothing a player sees changed on the checked-in
  maps (zero zones authored). Unexecuted in a browser.
- **Map-side mode data: spawn zones and objectives.**
  `world/spawn_zone.hpp` (a leaf beside `region.hpp`, plain data) holds
  `SpawnZone` (a `PlanShape` footprint + a `team_id`) and `MapObjective`
  (`ObjectiveKind::k_flag_stand`, a team, a point in mm). `team_id` 0 is
  **unbound** — any team may use that zone; otherwise it is a real id in
  `[1, k_max_teams]`, so `k_spectator_team` can never be authored. A zone's
  extent uses the map's ONE footprint vocabulary: `PlanShape` (`region.hpp`) is
  the shape tag + that shape's fields, `planShapeOf`/`setPlanShape` are the only
  adapters to `Region`'s inline copy of them, and `planShapeAabbMm` /
  `planShapeAnchorMm` / `pointInPlanShape` are the single implementation every
  footprint query goes through (a polygon indexes the same shared
  `region_points` pool). Authoring: manifest `spawn_zones` (`shape` + its
  fields, `team`, `mirror`) and `objectives` (`kind`, `team`, `position_mm`).
  **Mirroring is opt-IN for a zone** (opt-out for structures/regions): a
  reflected copy keeps its team binding, so a team's zone would otherwise
  appear on both halves of a mirrored map. `map_compile` validates loudly —
  team id in range, non-degenerate/simple footprint, reaching the map extent,
  and the zone's **anchor inside its own footprint** (the guarantee that a
  resolved spawn really lands in its zone). **Objectives carry no logic**: the
  list exists so ctf/control can be added without a format change, and every
  map's is empty.
- **Team spawn selection is server-side.** `server/spawn_select.{hpp,cpp}`'s
  `selectSpawn(map, team_id, x_mm, y_mm, occupied)` is the algorithm half of
  that data, pure and unit-tested: it clamps the client-picked point to the map
  extent (which is the whole answer, bit for bit, when the map declares no zone
  that team may use), keeps the point when it already lies inside a matching
  zone, and otherwise pulls it to the anchor of the nearest matching zone.
  `GameHost` calls it for every `k_spawn_request` (with the joiner's
  server-side team; a joiner with no id yet is team 0) and in `respawnLocal`,
  so the host's ego answers to the same rule. Never in the sim: selection
  happens between ticks and only the resolved column reaches `SpawnFactory`
  (which resolves surface height and rounds to fixed point).
- **Spawn positions are reservations, not body clearance** (`2fb12bc`, PLAN-spawn-funnel,
  design in git history of `docs/plans/PLAN-spawn-funnel.md`). `selectSpawn`
  clamps to extent/zone and then keeps the point at least
  `spawn_reservation_distance_m` (config, live) from every other reservation on
  the SAME side (`sameSide`, `reservationBlocks`); enemies are ignored — a
  held body is invulnerable, so enemy clearance no longer buys anything.
  `k_min_body_overlap_mm`/`minEnemyClearanceMm()` are gone; bots keep
  `k_bot_spawn_separation_mm` (2 m, `app/session.hpp`) among themselves.
  `GameHost` owns the reservation table (`spawnMarkers()` broadcasts marker +
  `agent_id` per holder, incl. `reserve_only` re-picks from M while alive).
- **Spawn-in-the-orb**: `PlayerState::spawn_hold_remaining_ns` (wire format 15)
  is set by `makeSpawnState`/`spawnHoldFromDelay` from `respawn_delay_s`; while
  it is > 0 `step()` runs with `heldInput` (only slot switching, aim and view
  pass), position/velocity/support are pinned, and `applyDamage`/
  `applyArmorDamage`/explosions are no-ops. The client shows the held body in
  the player's usual view with mouse look; `simInputLive` no longer knows a
  countdown. The map gesture: mouse-down places, drag >= `k_spawn_drag_threshold_px`
  (6 px) sets the heading, release confirms (`RespawnRequest` with slice and
  direction publishes at once); a plain click faces the map centre
  (`ui/spawn_marker.hpp`). `AppMode::k_birds_eye_select_direction`,
  `FrameScene::spawn_preview*`, `ui::respawnFireNs` are deleted.
- **Every shipped map authors zones**: `testbed` carries five, sized per side
  rather than uniformly — **three 10.5 m circles west** (team 1) and **two
  7.3 m circles east** (team 2), because the solid wall at x = +15 m leaves the
  east half a ~19 m strip that the rim narrows further; a third east zone capped
  out near 6.4 m radius, so it was traded for a roomier pair. Verified against
  rim, wall, shaft and pairwise separation by script rather than by hand. Real
  measured headroom with an enemy camped at zone centre: **1.2 m** on the
  tighter east zone (needs 6 m, resolves at 7.2 m), and it does not exhaust at
  all under a three-body crowd.
  Also `rolling_hills` two 320 m squares at
  y = ±640 m (north is +y); `cave` NW/SE triangles fitted to the walkable disk
  inside the closing rim, not to the map's bounding box (a cave map's literal
  corner is solid rock, and the bake only validates a zone's anchor). The
  rolling_hills squares and cave triangles are the first **polygon** footprints
  any shipped map uses.
- **The picker paints the zones it will send you to.** `render3d/
  spawn_zone_mesh.{hpp,cpp}` (pure, gtested) turns every authored zone into a
  drawable fill: the footprint goes through THE one tessellator
  (`regionBoundaryLoop`, via a carrier `Region` that borrows the `PlanShape` —
  only x/y is read back), then is draped over layer 0 as a centroid-out fan of
  radial rings, each vertex sampled on the real ground with its own normal, so
  the overlay bends with the terrain instead of cutting one flat chord. **Both**
  paths consume that ONE build (no second tessellator): the 3D map camera
  uploads it once at construction and draws it through
  `render3d/spawn_zone_renderer.{hpp,cpp}` (entity shaders — one flat colour per
  zone, lit by the shared key light, so the ground's relief still reads under
  the paint), the 2D bird's-eye projects the same triangles' x/y and strokes the
  same boundary loop. Colour comes from `render/visuals.hpp`'s ONE team palette
  (`spawnZoneColor` = `teamColor`, **opaque** by intent — a zone is a small
  landmark on a whole-map overview and a wash reads as haze there); an
  **unbound** zone (team 0) takes a neutral slate instead, deliberately not a
  fifth team colour. Zones the viewer may not use still draw, dimmed — and the
  "may I use it" rule is `world/spawn_zone.hpp`'s `zoneTeamServes`, the same one
  `selectSpawn` answers to, never a second copy. `FrameScene` carries only the
  on/off and the picking team (`show_spawn_zones` / `spawn_zone_team`, from the
  join funnel, falling back to the server's own team for a mid-life re-pick):
  the geometry is static map data, built once per map, never per frame.
  The fill is an ALWAYS-ON-TOP overlay, and has to be: on a multi-layer map the
  zone lies on the cave floor under slabs the overview camera sees through, so
  its own world height cannot win. The 3D pass owns a pipeline of its own — the
  entity shaders with depth test AND depth write off, drawn after terrain and
  structures, before the markers — and the 2D bird's-eye gets the same result
  from draw order (no depth buffer there). That defeats depth, so BOTH are gated
  to the map-select camera and never run in a gameplay view.
- **The picker refuses an out-of-zone pick instead of moving it.**
  `server/spawn_select.hpp`'s `spawnPickAllowed` (pure, gtested, beside
  `selectSpawn` so the two cannot drift) is the rule: legal anywhere when the
  map declares no zone this team may use, else only inside a matching zone. A
  click that fails it places NO pick and latches the funnel's own prompt surface
  (`app/join_prompt.hpp`'s `spawnPickPromptFor`) with "you must select a spawn
  within your team's spawnzone"; the no-click confirms (Enter, "Spawn Here"
  reusing the remembered spawn) go through the same gate, so a spawn that went
  out of zone on a team switch is refused too. The SERVER is unchanged:
  `selectSpawn` still relocates a stale or malformed request, the safety net
  that keeps a player from ever landing unspawned or in an enemy zone.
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
  on identical terms (`judgeFreshGrab`), which gives shaft walls the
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
- **Physical damage** (PLAN-physical-damage, merged 2026-09-23 `f6901d0`; the
  energy, hitpoint and crash-split formulas, the swept capsule pair, every
  surface class per suit, crash damage per suit pair, tunnelling incl. end
  poses past centre, friendly fire, spawn hold, the "rammed" line and a server
  ram-kill smoke tested; never felt in play, PLAYTEST §DM). Armor only, never
  shield. `physics/impact_damage.hpp` holds the model (the plan's Design was
  the source; `k_impact_safe_speed` 15 m/s, `k_impact_lethal_speed` 45 m/s,
  `k_crash_energy_split` = centre of mass, flip to `k_equal_halves` and
  rebuild). Surface: every `resolveImpactVelocity`/`resolveWallImpact` in
  `step()` adds the kinetic energy it removed; the sum becomes the transient
  `PlayerState::impact_hitpoints_this_tick` (never on the wire; 0 on every
  spawn-hold tick, because `stepWorld` applies it after the hold counts down),
  which `stepWorld` applies as a self-sourced `k_environment` DamageEvent
  (`impactor_mass` 0, so no flag kick); a death reads "k-ed out". Crash:
  `resolveAgentCollisions(agents, tick_start, now, damage_out, friendly_fire)`
  sweeps each pair from its tick-start pose (`sweptCapsuleCapsuleOverlap`); a
  closing contact at `hit_t > 0` decides normal and poses even when the end
  poses overlap past centre, so fast agents never swap sides. A pair already
  touching at tick start, or with no tick-start pose, keeps the old end-pose
  push-apart. Both sides then take `k_collision` damage credited to the other,
  subject to `damageLands`; the kill line is "[killer] rammed [victim]"
  (`k_kill_detail_collision` 252). Decisions not in the plan, accepted in
  review: the closing-only and `hit_t > 0` gates; on a swept contact both
  bodies stop at their contact poses for the rest of the tick.

**Replays** (`src/unbound/replay`; R1 PLAN-replay-recording merged 2026-09-30 `dee45bc`; design in the
plan's git history, run log `docs/reports/2026-09-30-replay-series.md` D1): the dedicated server,
the listen host and a joined client record `replays/<date>-<time>-<map>-<role>-<fidelity>.ubreplay`
files: a header, then time-stamped records of world keys every 5 s with byte-delta chains between
(low: world every 5 ticks; high: every tick plus inputs), the whitelisted spectator messages, and
a keyframe group restating the six convergent messages and the viewer after every key
(`GameHost::setRecordFeed`; a map change restates the group for the new map and rolls to a new
file). `/record [start [low|high] | stop]`, F9 start/stop, F10 saves the last 60 s ring
(`replay_ring = true`); auto-record by config; a REC/SAVED label under the time label. Local play
does not record. `bazel run //src/unbound/replay:replay_info -- FILE` prints a file's summary.
Playback (R2 PLAN-replay-playback merged 2026-09-30 `30e8841`; run log D2): `./play --replay FILE` loads
the file and its map and plays it in 3D through a fourth thread main (`runReplayThread`) that
publishes interpolated worlds (`ReplayReader`, `interpolateWorld`, `PlaybackClock`: ±400 % in
5 % steps skipping 0, pause, jumps; tape-like sound via `retimeTone`/loop rate). The spectator
camera starts on the recorded viewer in first person with its recorded look (free fly when the file
has none). View state (roster, stats, markers, session, chat, event log) is rebuilt every publish
from the file (last 30 s of one-shots). Chat, loadout screen, K, M, 1-9, F1-F10 are inert in replay.
Label "REPLAY m:ss / m:ss  NNN %" (+ PAUSED) at the time-label position.
Spectator cameras (R3 PLAN-spectator-cameras merged 2026-09-30 `38b7f01`; run log D3-D4): spectators and
replays run through the pure `ui::SpectatorCamera` (follow in first/third/freelook, free fly,
whole-map top view, team stepping, click pick, glide `FlyTo` at ≤ 60 m/s and 120°/s, a dead or
departed target awaited from the top view and glided back into on respawn); the 3D renderer draws
through `FrameScene::camera_override` and reads no SDL input for the camera any more; F5 as a
player uses the same `FreeFly`. Five live `spectator_*` graphics settings tune it. The cursor is
free for spectators; RMB looks.

**Netcode** (`src/unbound/net`, `server`, `client`, `app/session`)
- **Client-authored actions** (PLAN-client-actions, merged 2026-09-26 `845d09c`; design in git
  history of the plan and the orchestrator's addendum). Discrete actions (fire, throw, switch,
  dash, jump, melee, reload, grapple, placement, flag throw) are facts the client authors with
  their tick and a `LaunchBasis`; the server applies them at that tick, late within 20 ticks with
  back-dating and projectile catch-up, rejects the rest; verdicts go only to the author and only
  for late or rejected actions. Snapshots name the highest action seq received, so the client
  replays in-flight late actions. `PlayerState` is regrouped into role sub-structs with tick
  stamps instead of countdowns; loadouts travel in `k_agent_loadouts`, not snapshots; one
  reliable stream per joiner carries actions, verdicts, loadouts and `k_game_events` (map
  generation stamped; the map-change SessionInfo + Welcome also ride it). Wire format 47.
  The paragraphs below describe the older input path in part.
- Server-authoritative + client prediction/reconciliation. **Tick-tagged
  input**: the client stamps each input with the tick it produces, the server
  applies it at exactly that tick — a correct prediction reconciles as a
  bit-identical no-op (`net_session_test`).
- **Adaptive client lead** from a ping/pong-measured RTT. **Render-side
  correction smoothing** (mispredictions ease out, teleports snap).
- **Remote-entity interpolation** (delayed-clock snapshot playback) + **own-shot
  prediction** (own projectiles from the predicted world, instant + full rate).
- **Sub-tick render interpolation** (`core/interp.hpp`): agents (ego + bots)
  glide between 100 Hz ticks in both render paths; the 3D path also
  interpolates projectile heads.
- **Reliable server→client event stream + remote-projectile reconstruction**
  (`net/reliable_events`, `client/remote_projectile_reconstructor`): the host
  broadcasts fire/despawn events (retransmitted until acked); the client
  re-simulates remote projectiles from fire events against the map — remote
  rounds render at full rate (closes the round-density display artifact in
  real networked play; the simulated-ping local path does not carry the event
  channel yet, see ISSUES). Remote fire/explosion sounds derive from the same
  events instead of snapshot diffing.
- **Two-tier snapshots** (lean ≈ 20 Hz, agents only; full ≈ 5 Hz, plus
  projectiles/explosions) — own predicted shots are preserved across a lean
  apply; the first snapshot to a joiner is always full.
- **Delta-compressed snapshots** vs the client-acked baseline (`sync/byte_delta`),
  loss-safe (deltas name their base; no ack ⇒ fulls).
- **Reliable message sub-stream** (`net/reliable_stream`, `k_reliable` /
  `k_reliable_ack`) — payload-agnostic, bidirectional, and above `Channel`, so
  it rides every transport. A sender outbox retries unacked payloads on a
  caller-supplied tick count (no wall clock, deterministic in tests); the
  receiver acks cumulatively, buffers reorder and drops duplicates. Payloads
  are whole inner datagrams, so a message becomes reliable by routing it
  through `ReliableStream::unwrap`/`send` instead of the raw `Channel` — one
  dispatch path serves reliable and fire-and-forget traffic alike. Snapshots
  and inputs stay fire-and-forget by design. **Hit confirms** ride it now;
  chat and round transitions are next. A 30 % loss link delivers every payload
  exactly once, in order (`reliable_stream_test`); a lossless one sends each
  exactly once with no resend traffic.
- **Latched input hand-off** (`sync/latched_input_buffer`) — sub-tick clicks
  never lost between the 240 fps sampler and the 100 Hz sim.
- **Multi-joiner, peer-addressed transport.** The `Channel` seam is
  peer-addressed on both sides — `sendTo(PeerId, …)` / `broadcast` /
  `receive()` returning `Datagram{from, bytes}` (`net/peer.hpp` is the leaf
  data header) — so a server channel tracks **N peers** and every arrival names
  its sender; a client channel is the degenerate one-peer case
  (`k_server_peer`), and `Channel::send` is the convenience that means "to my
  peer". `UdpChannel` holds a peer table (admission still gated by the Hello
  latch filter, capped at `k_max_peers`), `WebSocketChannel` holds N accepted
  connections, `LoopbackLink` fans out to `addClient()` endpoints.
  `GameHost` keeps one **`Joiner` record per client** — agent id, identity,
  spawn marker, ack baseline + its own cached snapshot bytes, reliable event
  sender, reliable sub-stream, liveness counter — so per-client delta
  compression, chat routing, hit confirms, match events, ping/pong and
  timeouts all generalize instead of being special-cased for joiner 0. Every
  joiner registers on the duel ladder at its first spawn (`joinQueue`) and
  leaves it on timeout, so a 3+ player ladder rotates. Pinned by
  `GameHostTest.TwoClientsGetDistinctIdsAndNeitherStreamIsStarved`,
  `ThreeClientsAreServedDistinctlyAndInFull`,
  `DeltaBaselinesFollowEachClientsOwnAck`, `OneClientTimingOutLeavesTheOthersServed`,
  `AReconnectResetsOnlyThatClientsStream`, `RoutesChatPerClientAcrossThreePlayers`,
  `RegistersEveryJoinerOnTheDuelLadder`, plus the real-socket
  `UdpSessionTest.ThreeClientsOnRealSocketsGetDistinctIdsAndOwnStreams` and
  `WsSessionTest.ThreeClientsOverWebSocketsGetDistinctIdsAndOwnStreams`.
- **`max_players` enforced at admission** (`k_join_refused` +
  `JoinRefusalReason::k_server_full`): the count is the local ego (listen-server
  only) plus every *connected* joiner, spawned or still in the picker, so the
  browser's number and the refusal threshold are the same number. A refused
  client is told why and stops retrying instead of Helloing into silence
  (`GameHostTest.RefusesAJoinPastMaxPlayers`). 0 = no limit.
- **Liveness**: client reconnects forever (incl. host restart); host drops
  timed-out joiners individually (no ghost bodies) — one client's drop or
  reconnect resets only that client's baselines and streams.
- **Transports behind one `Channel` interface** (the codebase's one sanctioned
  runtime-polymorphism exception, still a single vtable): `UdpChannel`
  (Hello-gated peer admission, INADDR_ANY, out-of-band server-info query
  responder that answers without ever admitting a peer) and
  `WebSocketChannel` (full RFC 6455 server+client, non-blocking, own
  SHA-1/base64). `ws_session_test` drives a full session over WebSockets
  unchanged. `LoopbackLink` is the deterministic in-process test/sim link.
- **Identity**: name + color are join metadata (`k_player_info`/`k_roster`,
  never in snapshots); rendered as nameplates above health bars, bots derive
  `bot_<suit>` locally.
- **Stable per-player uid from config** (2026-08-03; the archive/adopt mechanism described here was replaced 2026-09-21 by the fold rules of "Pre-net identity and blast payload"). `GameConfig::player_uid`
  (`config` domain, 16 lowercase hex digits = a random 64-bit value) is minted
  and persisted on first `loadGameConfigFromDomains` if absent, so a first run
  never blocks a join. It rides `PlayerInfoData::uid` (net/messages.hpp) as
  join metadata, same "never in a snapshot" rule as name/color, encoded as a
  fixed 8 bytes (any bit pattern is wire-legal; only truncation is rejected on
  decode). `GameServer::setAgentUid` (called from `addAgent`'s new `uid`
  parameter, or directly for a late-arriving `k_player_info`) associates a live
  agent_id with a uid; `removeAgent` archives that agent's `PlayerStats` under
  its uid, and the next `addAgent`/`setAgentUid` announcing the same uid
  adopts the archive as its starting stats — a reconnect resumes its
  scoreboard row instead of starting at zero, while `GameServer::stats()`
  itself stays keyed by (current) agent_id, so `GameHost::scores()` and
  `app/session.cpp`'s local scoreboard needed no changes. uid == 0 ("no
  stable identity") is a no-op: that agent's stats simply stay keyed by its
  raw agent_id, exactly like before this landed. UNAUTHENTICATED by design:
  the server never verifies a uid's owner, so a forged uid can adopt another
  (currently disconnected) player's archived stats-row history, but cannot
  touch a currently-connected player's live row (each connection accumulates
  independently; adoption only happens once, at `setAgentUid`/`addAgent`
  time, from the archive). A central identity/authentication service is the
  mid-term fix (see ISSUES.md); this config field is the interim. Pinned by
  `GameServerTest.ReconnectWithSameUidResumesArchivedStatsWhileADifferentUidStartsFresh`,
  `MessagesTest.PlayerInfoAndRosterRoundTrip` (uid round-trip + truncation
  rejection), and `GameConfigTest.PlayerUidParsesAsOpaqueTextAndConvertsToItsWireValue`
  / `EnsureConfigDirSeedsDefaultsOnFreshCheckout` (generate-and-persist).
  `app/main.cpp` does not yet parse `config.player_uid` into the announced
  `PlayerIdentity` (see ISSUES.md) — everything up to that point is landed.
- **Server browser query**: `k_server_info_request`/`k_server_info` answered
  out-of-band (name/map/player-count/max) without disturbing the session.
- **Session info announcement** (`k_session_info`, `SessionInfoData`): the
  server owns whether the session is clamped (`server_clamp = none | y0 | no_slice`,
  default `none`/unclamped; `no_slice` is unclamped and also forbids the
  slice view, see below) and the shared respawn countdown
  (`respawn_delay_s`, `server` domain), and announces both together — at join
  and on the roster cadence, so late joiners and reconnects converge. The
  client feeds the clamp to `GameClient::setConstraintOverride` (snapshots
  omit the constraint) and gates its third/first view toggles on it: an
  unclamped session lets each client's view drive a free heading, a clamped
  one locks the heading and keeps the old shared y=0 slice. The respawn delay
  replaces the client's own `config.respawn_delay_s` at its respawn scheduling
  (`app/main.cpp`), so every client in a session counts down the same amount.
- **Tracer visibility** (PLAN-tracer-visibility, merged 2026-09-27 `e9f1157`): every round is drawn, including those that end between frames. `app::RoundLedger` (`app/round_ledger.hpp`) records each round's muzzle and end from every stepped world (local, host, and on a joiner the reconstructor's remote rounds plus its own predicted ones; `SessionViewBuilder::observeRounds` \detail), published as `SessionView::ended_rounds` and `FrameScene::ended_rounds` (`render/ended_round.hpp`) and merged into the trails by `mergeEndedRound`; `SessionView::round_epoch` drops every trail on a world reset. Non-beam trails and heads keep a 3 px on-screen floor in both backends (`projectileTrailFloorRadiusMm`, `k_projectile_trail_min_px`); chaingun and pistol bullets draw at 12 mm. The tutorial boss fires mortar, disc and grenade in front (`k_boss_volley_slots`) and keeps the shotgun for a target behind it.
- **Client session fixes** (PLAN-client-session-fixes, merged 2026-09-27 `f0f87f1`): a joiner's spawn request carries the loadout it picked (`RespawnRequest::loadout`, `app::spawnRequestFor` in `session.hpp`), so its arm item (grapple, protector, non-default throwable) survives; relative mouse mode is reconciled once per frame from `app::wantsRelativeMouse` (`app/mouse_mode.hpp`) and applied only on change, from one call site, and re-applied after every renderer rebuild; Escape closes the loadout screen (a combo list or the name field first).
- **Server view policy** (PLAN-server-view-policy, merged 2026-09-26 `4563c69`): `SessionInfoData::slice_view_allowed` (a flag byte after `map_name`) is false only for `server_clamp = no_slice` and always true for a clamped session. A client in such a session is forced into mouselook on the 3D backend (hot-swapping from 2D) and X is inert; leaving the session restores it. Pure rules in `app/view_policy.hpp` (`forcesMouselook`, `sliceToggleAllowed`, `sliceViewAllowedByClamp`). A 2D-only build hosting `no_slice` clamps to y0 and logs it.
- **Player stats + scoreboard.** `GameServer::stats()` accumulates per-agent
  kills/deaths/damage dealt/taken/top-speed authoritatively from the event
  stream (keyed by stable id, persist across respawn). The host broadcasts them
  as `k_stats` on the roster cadence; every client renders a **Tab-held
  scoreboard** overlay (stats joined with the roster for names, bots named
  locally). Still not folded into the server-browser summary.
- **Match state (game modes).** `world/game_mode.hpp` (`ModeKind`,
  `ScoringKind`, `LifeKind`, `ModeRules`, `rulesFor`, `k_max_teams`,
  `k_spectator_team`) and `physics/match_phase.hpp` (`MatchPhase`) are the
  dependency-free leaf data model. `GameServer` holds a `ModeRules` (set via
  `setModeRules`, default `rulesFor(k_roam)` so every existing call site is
  unaffected) and drives the `k_warmup -> k_live -> k_intermission -> k_warmup`
  phase clock purely from tick count (`advanceMatchPhase`, called from
  `tick()`) — no wall-clock. `k_roam` is pinned `k_live` with the clock never
  running at all, the load-bearing case: **today's free play is byte-for-byte
  unaffected**, proven by `GameServerTest.RoamIsUnchangedByTheMatchClock`.
  For every other mode: warmup ends once `warmup_s` has elapsed AND at least
  one agent is present (a match must not go live against an empty server);
  live ends on `score_limit` reached or `time_limit_s` elapsed (whichever
  configured limit is nonzero); intermission always returns to warmup after
  `intermission_s` and resets scores for the next match, incrementing
  `roundIndex()`. (A `LifeKind::k_round_based` mode diverges from `live` on:
  its intermission is a between-rounds pause — see "Duel ladder" below.) A per-team `ScoreTable` (`std::array<int64_t, k_max_teams>`,
  `teamScores()`) is fed from the same `WorldStepEvents` stream `stats()`
  consumes: `ScoringKind::k_kills` banks each non-suicide kill into the
  **killer's own team**, so a `team_count == 0` preset (roam, arena) still lands
  everything in bucket 0, the shared FFA tally. `WorldState` gains `phase`/`friendly_fire`,
  **not serialized**, exactly the `constraint` precedent below: `stepWorld`
  carries them forward unchanged tick to tick, `GameServer::setModeRules`
  seeds them, and `GameClient::setMatchOverride` (mirroring
  `setConstraintOverride` at every one of its call sites, including
  `app/session.cpp`'s client thread) re-applies the announced pair after every
  `applySnapshot` — the same pitfall, pinned by
  `NetSessionTest.ClientReappliesAnnouncedMatchStateAfterEverySnapshot`. Wire:
  `k_match_state` (mode/phase/`phase_ends_ns`/team scores/round index/
  `team_count`, unreliable, roster cadence) and `k_sim_rules` (phase + `friendly_fire`,
  unreliable, roster cadence **and** immediately on a phase flip — a late flip
  is a mispredicted tick); both sent once more at `k_hello` so a joiner
  predicts correctly before its first snapshot. Neither goes through
  `net/reliable_stream`. `GameConfig` gains seven `server`-domain fields
  (`game_mode` — the only enum among them, `team_count`, `score_limit`,
  `time_limit_s`, `warmup_s`, `intermission_s`, `friendly_fire` — the last as
  an `IntField` 0/1, since the descriptor table has no `BoolField` kind yet)
  defaulting to `roam`/all-zero, i.e. today's behaviour;
  `modeRulesFromConfig` turns them into the `ModeRules` every session path
  (local, listen host, `--serve`) hands its server at startup — the preset for
  `game_mode` with only deliberately non-zero options on top. The damage path is
  untouched by phase (warmup is free play with damage, per the user's
  2026-08-03 decision).

- **Duel ladder (round-based life), server-side.** `GameServer` holds one
  ordered ladder of **human** entrants (`joinQueue` / `leaveQueue` /
  `queue()`): the front `team_count` entrants hold the duelist slots (teams
  `1..n`), everyone behind them spectates. Registration is explicit and
  opt-in, which is exactly how **bots never enter the queue** — they are only
  ever placed in the world, never registered. `GameHost` registers its own ego
  (when the pre-composed world has one) and **each joiner** on its first spawn.
  Everything below engages **only** for `LifeKind::k_round_based`; for every
  other mode `joinQueue` is pure bookkeeping that touches no team and runs no
  promotion, so **roam and tdm are untouched** — pinned by
  `GameServerTest.QueueIsInertForModesThatAreNotRoundBased`.
  Flow, all on the tick clock: `warmup` promotes the ladder's front each tick
  (a promotion can never land mid-round) and ends once `warmup_s` has elapsed
  **and every duelist slot has a body**; a live round ends the moment at most
  one duelist is left in it (the first kill of a 1v1) or `time_limit_s`
  elapses — a timed-out round with two standing is a **draw** and scores
  nothing. The survivor's team banks **one round** (`ScoringKind::k_rounds`),
  `roundIndex()` increments and the phase goes to `intermission`, which is
  both the pause and the **respawn window**: elimination is cleared the moment
  the round ends, and the next round starts as soon as every duelist has
  spawned again. Inside a round an eliminated duelist is refused a respawn
  outright (`resetAgent` no-ops, like a spectator's — `isEliminated`). When a
  team reaches `score_limit` the match is over: that intermission instead
  **rotates the ladder** (the beaten duelist to the back, the winner stays on),
  clears the scores, resets `roundIndex()` and returns to `warmup`, where the
  next challenger is promoted. `k_round_based` is orthogonal to team count —
  a three-team round-based tdm is expressible and tested. Wire:
  `k_match_event` (28, server → clients, **through `net/reliable_stream`** —
  these are one-shots nothing restates) carrying `world/match_event.hpp`'s
  dependency-free `MatchEventKind` / `MatchEventData` (`k_round_start`,
  `k_round_end`, `k_match_end`, `k_up_next`, `k_elimination`, plus the round
  index and the ids involved); decode rejects an unknown kind, a truncated
  payload or a team past `k_max_teams`. `GameServer::matchEvents()` holds the
  set the last `tick()` produced (mirroring `events()`), forwarded by
  `GameHost::matchEvents()` for the local ego and sent to the joiner in
  `GameHost::tick()`.

- **Remote explosions come from the event stream, not from snapshots**
  (`client/remote_explosion_feed.{hpp,cpp}`). Every `k_explosion` event the
  client already ingests becomes exactly ONE `Explosion`, stamped with the
  event's own tick and never touched again until it prunes out; `ingest()` is
  the only writer, deduped by `projectile_id` so a retransmit is a no-op, and
  the radius is derived from the weapon table
  (`yieldPropertiesForProjectile(kind).explosion_radius_mm`) rather than being
  put on the wire. Server and client ticks share one clock, so ages are read
  directly against the client's own tick with **no rebase** — the same rule
  `RemoteProjectileReconstructor` already used for fire events. Explosions and
  remote projectiles are now fed by one mechanism instead of two.
  This **replaces `SnapshotInterpolator`, which is deleted** (its three files
  and both BUILD targets). The old path sampled explosions from FULL snapshots
  only — correct in itself, since a lean snapshot decodes those sections as
  empty — but full snapshots land at ~5 Hz while the playback delay
  (`k_remote_interp_delay_ns`) was 75 ms, sized for the 20 Hz lean cadence. The
  playback clock therefore reached the newest frame and **parked** for the
  remaining ~125 ms of every 200 ms cycle; while parked, `sample()`'s
  `rebase_ns` grew at exactly the rate local time advanced, which froze every
  rendered explosion's age and then jumped it when the next full snapshot
  landed. An explosion whose whole life fell between two full snapshots was in
  no sampled frame and never rendered at all.
  The feed is the **sole** source: `runClientThread` overwrites
  `render_world.explosions` wholesale, never merges, so the client's own
  speculative predicted explosions cannot double up — which is also why the
  feed is deliberately **not** owner-filtered (unlike the reconstructor's
  own-shot skip): the local player's own confirmed blast is meant to arrive
  through this same channel like everyone else's. Retention is 2 s, purely a
  memory bound and deliberately looser than the renderer's own 350 ms fade
  (`k_explosion_visual_lifetime_ns`); both renderers already skip an age
  outside `[0, lifetime)`, so a still-tracked stale explosion draws nothing.
  Pinned by five `RemoteExplosionFeed` cases (event → explosion with derived
  radius/kind/position/tick, duplicate id, non-explosion events, prune
  retention, reset) and by `SessionNetTest.
  EventDeliveredExplosionStaysRenderableWithNoSnapshots`, which is the cadence
  property the old path failed: the explosion stays renderable across 20 ticks
  in which **no snapshot of any kind** is ever applied. Unconfirmed by a human
  (PLAYTEST.md §L step 65).

- **A lean snapshot no longer advances own predicted rounds twice.**
  `GameClient::applySnapshot` (client/game_client.cpp) preserves the predicted
  projectiles/explosions across a LEAN (agents-only) snapshot, since the wire
  carried no bodies to replace them with. It used to restore them **before** the
  reconciliation replay, so the replay's N `stepWorld` calls — N being the
  client's lead, ~6-10 ticks — fast-forwarded them a second time. Lean snapshots
  arrive at 20 Hz, so an own round gained ~N extra ticks every 50 ms and raced
  ahead of its true trajectory until the next FULL snapshot (~5 Hz) replaced the
  set with server truth and snapped it back; preserved explosions aged the same
  N ticks too fast and pruned early. The restore now happens **after** the
  replay, where the saved set is already stamped at the tick the replay arrives
  at. The replay re-spawning those same rounds from the replayed fire inputs is
  harmless and is overwritten wholesale: the saved set is the previous
  prediction's result over the identical inputs, so it holds the same rounds at
  the same age — and the replay's own copies are now stepped from correct
  positions rather than from already-advanced ones. FULL snapshots are
  untouched, still adopting server truth outright.
  Pinned by `GameClientTest.LeanSnapshotDoesNotDoubleAdvanceOwnPredictedProjectiles`,
  which had to be built deliberately: the older
  `LeanSnapshotPreservesOwnPredictedProjectiles` applies its snapshot at the
  client's own tick, so its replay loop runs **zero** iterations and it
  structurally cannot observe a double-advance at all. The new test gives the
  client a real lead — a round with its own velocity, eight predicted ticks,
  then a lean snapshot stamped at tick 0 — so the replay runs eight steps, and
  asserts the surviving round sits exactly where the prediction left it (x and
  z, so gravity counts too) with a positive control that it moved at all.
  Reverting the restore to before the replay fails it by 4 m on x.

- **The client's event ACK was untagged, so the host's event ring never
  pruned.** `encodeEventAck` returned a **tag-free** 8-byte payload (bare
  `seq`), like the `encodeEvents` payload builder beside it — but its one
  production call site, `app/session.cpp`'s client thread, sends it as a whole
  datagram (`link.send(encodeEventAck(seq))`). `GameHost::handleDatagram`
  switches on the leading byte, which was therefore the **low byte of `seq`**.
  So no ack ever reached `ReliableEventSender::onAck`, the ring never pruned,
  and `game_host.cpp`'s `event_sender.unacked(256)` re-sent the same oldest 256
  events at every snapshot: past that cap **the client never saw another new
  event**, which is exactly "rounds stop arriving / re-inserted over and over".
  Worse before the cap: a `seq` whose low byte collided with a real
  client→server type was dispatched as one (`1` → `k_hello`, forcing a fresh
  Welcome and a rebuilt `GameClient`; `5` → `k_spawn_request`; `30` →
  `k_suicide_request`), which is where the intermittency came from. The
  encode/decode pair now **owns its `MessageType` byte** — `encodeEventAck`
  emits a complete tagged datagram and `decodeEventAck` takes the datagram as
  received, byte-comparing the tag (never `messageType()`, which throws on an
  unknown byte) and returning 0 for anything foreign or truncated. Every test
  had been prepending the tag by hand, which is precisely why the suite stayed
  green over a broken production path; they now ack the way production does.
  Pinned by `SessionNetTest.TheClientsOwnEventAckPrunesTheHostsRing` (1200
  ticks of sustained chaingun fire through a real `GameHost`, acking with the
  verbatim expression `session.cpp` uses: the ack seq must pass the host's
  256-event batch cap and batches must stay under it) plus
  `ReliableEventsTest.EventAckIsARoutableDatagram` /
  `DecodeEventAckRejectsForeignDatagrams`.
  **Whether this closes the reported symptoms is unconfirmed** — it landed
  after the 2026-08-10 evening playtest that said the three fixes below were
  not enough, and no human has played since (PLAYTEST.md §E).
- **The render frame's clock no longer comes from the local player's body.**
  `LocalPlayerView` (`app/session.hpp`) carries `world_tick`, the published
  `WorldState`'s own tick, set unconditionally by `publishWorld` and
  independent of `state`/`has_body`; `app/main.cpp` derives `snapshot_ns` —
  and therefore `FrameScene::snapshot_ns` — from it. It used to read
  `local.state.timestamp`, and a bodiless view's `state` is
  **default-constructed**, so a spectator's render clock sat frozen at tick 0
  forever. That single frozen value is why **a spectator saw no projectiles and
  no explosions**: both renderers append a projectile-trail entry only when the
  tick changes (`renderer3d_impl.cpp`'s `updateTrails`, `renderer2d_impl.cpp`'s
  twin), so streaks were never built past the first frame, and
  `drawExplosions`' `age_ns = snapshot_ns - spawn_timestamp` was always
  negative, which its own `age_ns < 0` guard skips — every explosion, always.
  The renderers were never wrong (`render_api:renderer_test` pins them); they
  were being handed a stopped clock. Switching the source is a **byte-for-byte
  no-op for an embodied player** because `physics/world_step.cpp`'s
  `stepped.timestamp = next.tick` slaves every agent's clock to the world's own
  each step — that invariant is what the change rests on, and nothing pins it
  yet (ISSUES). Pinned by `PublishWorldTest.
  BodilessWorldTickTracksTheWorldNotAFrozenBody` (two publishes at different
  world ticks, asserted against the world's tick rather than a literal) and the
  embodied no-op assertion added to `ASpectatorArrivesBodilessAndFlaggedAsOne`;
  reverting the one-line `publishWorld` change fails the suite. Unconfirmed by
  a human (PLAYTEST.md §L).
- **Three further remote-projectile defects fixed — the symptoms SURVIVED
  these three** (playtest 2026-08-10 evening, after all three landed; the ack
  defect above was found afterwards, by reading, and is the leading candidate
  for what they missed). The three below are real fixes and correctly pinned,
  they were simply not the whole story. All upstream of rendering:
  - **Lean snapshots were starving the interpolator.** The host's two-tier
    cadence sends a full snapshot (agents + projectiles + explosions) every 4th
    tick and lean (agents-only) otherwise; `deserializeWorldState` decodes a
    lean snapshot's projectile/explosion sections as **empty**, which means
    "not on the wire", not "the world is empty". `apply_authoritative` fed
    every snapshot into the `SnapshotInterpolator` regardless, so 3 ticks in 4
    handed it an empty frame and blinked in-flight explosions off. Now gated on
    `sections == k_full`.
  - **Every respawn reset the client's event receiver.** An ordinary respawn
    sends a fresh Welcome, and the client reset `ReliableEventReceiver` on
    *every* Welcome — while the host resets its sender only on Hello. Rewinding
    `delivered_seq` against a still-advancing, ack-pruned ring left the receiver
    unable to re-establish contiguity, so **the event stream died silently for
    the rest of the session** and reconstructed projectiles froze. Now scoped to
    a genuine reconnect (and the one-time unspawned→spawned transition).
  - **A never-spawned spectator was cut off entirely.** Picking spectate before
    ever spawning means no `agent_id`, and `GameHost::tick()` had two
    `if (!joiner.agent_id) continue;` gates on the reliable event feed — so such
    a joiner never received a single event batch. Positions still worked because
    the snapshot loop is not agent-id gated. Both gates removed.
  Pinned by three `SessionNetTest` cases against a real `GameHost`
  (`ABodilessSpectatorStillReceivesReliableGameEvents`,
  `LeanSnapshotsDoNotFlickerAnInFlightExplosion`,
  `RespawnMustNotResetTheReliableEventReceiver`), each validated by reverting
  its fix and confirming the test fails.
- **The join funnel is no longer bypassed** — the root cause was
  `DuelSpawnIntent`, not the funnel. `app/duel_spawn.hpp`'s
  `wantsPromotionSpawn` exists so a round-based ladder promotion can re-spawn a
  player at their last funnel-confirmed spot without re-showing the picker. It
  had no way to tell "never walked the funnel" from "walked it once, replay
  it": all three session threads held a `last_spawn_state`/`last_spawn_request`
  that **defaulted to the app's placeholder** rather than being unset, so the
  moment the server had the ego on any real team while bodiless during warmup,
  the intent fired and replayed that placeholder — skipping loadout and spawn
  point. `DuelSpawnState::has_confirmed_spawn` now gates it, and those fields
  became `std::optional`, set only by a genuine funnel confirm. The app was
  never wrong to leave the picker on `has_body && armor > 0`: something really
  was handing it a body. On `--host` the trigger was `GameHost`'s ctor-time
  `joinQueue` promoting the ego with no team pick at all (still open, ISSUES).
  Pinned by `session_test.cc`'s `JoinFunnelBypassRegressionTest`, which drives
  the **real** `runPhysicsThread`/`runHostThread` in duel mode and asserts
  `has_body` stays false absent a confirmed spawn — the per-path check the
  earlier failed attempt lacked.
- **The sim receives input only while actually playing.** `app/sim_input_gate.
  hpp`'s `simInputLive(app_mode, spawn_countdown_active, config_menu_open,
  chat_input_open)` (pure, gtested) replaced a modal gate that consulted only
  the config menu and chat — so a click placing a spawn point on the map screen
  also set `fire_held` and shot. The countdown is the subtle case: `app_mode`
  still reads `k_playing` there so the 3D spawn preview can own the frame, so
  the predicate takes it separately.
- **Pre-net identity and blast payload** (PLAN-prenet-identity-and-blast, merged
  2026-09-21 `101b51a`; PLAYTEST §DG). Supersedes the archive half of "Stable
  per-player uid from config" below: `m_uid_archive` is gone. A rejoin with the
  same uid ends in ONE row: `GameServer::setAgentUid` folds a departed owner's
  row (`foldStats`: counters add, top speed max) into the new agent,
  `removeAgent` folds into a still-present same-uid agent (lowest id), and a
  folded-away id drops its uid association. `GameHost` releases a same-uid
  joiner silent for `k_stale_takeover_ticks` (100) at once, with a
  `k_player_left` on the next tick; a talking twin is never kicked
  (unauthenticated, stated in `setAgentUid`). The server owns a display name
  (`setAgentName`/`nameOf`, default `physics/bot_name.hpp` `botDisplayName`, the
  one bot-name table; `render::botName` is gone) and presence (`isPresent`) per
  stats row; both ride `k_stats` (`ScoreEntryData::name`/`present`) into
  `PlayerScore`/`ScoreRow`; `scoreRowBefore` sorts absent rows after present
  ones and `hud_common.cpp` draws them grey, totals include them.
  Since PLAN-scoreboard-reconnect-presence (merged 2026-09-23 `dd520a0`):
  only `GameHost::releaseJoiner` calls `removeAgent` (departs); a team switch,
  spectating, a ladder promotion/demotion and the slice-wars round reset take
  the body alone through the private `removeBody` and keep the row present
  (before, every one of them marked the id departed for good: joiners in
  duel/shootout/slice_wars, any team switch or spectate, and the listen
  host's own row from session start drew grey). The `scores()` invariant is
  documented in `game_host.hpp` and pinned by a 24-cell restart matrix in
  `net_session_test`.
  `ExplosionEvent` and the reliable `k_explosion` event carry the
  `GrenadePayload`, and `RemoteExplosionFeed` sets it, so a joined client's
  blast has the payload colour. `k_client_timeout_ticks` is public.
- **Pre-net visual fixes** (PLAN-prenet-visual-fixes, merged 2026-09-21
  `b3a4a56`; PLAYTEST §DF). The 3D spawn picker draws zones again: the entity
  shaders' uniform blocks live once in `render/entity_shader_uniforms.hpp`
  (mirrors `shaders/entity.vert` `VertParams`, size-asserted) for
  `entity_renderer` and `spawn_zone_renderer`. Arm-row pips of the railgun take
  the rail hue. A beam's cached muzzle is `beamMuzzleFromFlight`
  (`render/visuals.hpp`), from the round's own flight; `beamMuzzlePoint` is
  gone. `RemoteProjectileReconstructor::ingest` now gives a reconstructed round
  the sim's spawn-tick step, so it matches the server tick for tick and the
  same muzzle arithmetic holds for remote shooters (2D `seedTrail` benefits
  untouched). A reloading magazine row keeps its pips and shows
  `weaponRowReloadOverlay` as the arm row's white progress bar
  (`drawProgressOverlay` in `hud.cpp`); the shotgun is unchanged.
- **Portable start and Windows zip** (PLAN-win5-portable-zip, merged 2026-09-21
  `cb4e59d`; PLAYTEST §DE; supersedes the Windows half of PLAN-packaging Phase 3).
  A file `unbound.portable` beside the executable makes a bare start open the
  browser panel (`applyPortableDefaults`, `NetConfig::explicit_mode` in
  `app/cli_args.hpp`); `--play` is the explicit local start and what the
  panel's local action passes. `//dist:unbound_windows_zip` (Windows only,
  `rules_pkg`) packs exe, SDL3 DLL, maps, default configs, README and the
  marker under `unbound/`; `//dist:data_zip` and `//dist:layout_test` are the
  Linux-checkable half. `tools/windows/build.ps1 -Package` copies the zip to
  `dist-out/`. Never built on Windows.
- **Connect diagnostics** (PLAN-win1-net-connect-diagnostics, merged 2026-09-21
  `c31d4ba`; PLAYTEST §DC). `--connect` with a non-IPv4 string exits 2 before
  any window (`UdpChannel::isIpv4Literal`); the connecting box shows elapsed
  seconds and from 5 s a four-line checklist (`app/connect_progress.hpp`,
  carried in `SessionView::connect`); `--host` and `--serve` print their LAN
  addresses (`platform::localIpv4Addresses`) and one line per new source
  (`UdpChannel::setLogNewPeers`); `UdpChannel::receive` drains past
  interrupted and connection-reset errors (`SocketError::k_connection_reset`,
  `disableUdpConnectionReset`), the Windows `WSAECONNRESET` stall. Windows
  arms uncompiled. No hostname, no timeout that gives up: by decision.
- **UPnP port mapping** (PLAN-win3-upnp-port-mapping, merged 2026-09-21
  `b5c82be`; PLAYTEST §DD). With server key `upnp = 1` (default) `--host` and
  `--serve` start `app::HostPortMapping` after the socket is bound: a thread
  that asks the LAN gateway for udp/<port> (`net/port_mapping.hpp`, the only
  includer of the vendored `third_party/miniupnpc` 2.3.3), prints one
  `[net] UPnP: ...` line, renews at half the granted lease (floor 30 s) and
  releases on stop. Refusal, no gateway and double NAT each say what to do by
  hand. Live so far: refused (403) only. Manual check:
  `//src/unbound/net:port_mapping_manual_test` (tag `manual`).
- **Admission hardening at the transport.** `UdpChannel` answers a tokenless
  Hello with a SYN-cookie-style challenge instead of allocating a `Peer`, so a
  fire-and-forget or spoofed-source forged Hello can no longer consume a slot.
  The token is **derived per sender address** —
  `tokenForAddress(secret, addr, port)`, a double SplitMix64-finalizer fold —
  not one shared session value: a single global token would have let anyone who
  completed one honest round trip mint admission for unlimited spoofed
  addresses, restoring the exhaustion it exists to stop. The fold is doubled
  deliberately: a single `avalanche(secret ^ addr_port)` is a bijection in
  `addr_port`, so one observed (address, token) pair would invert straight back
  to the secret. Not a cryptographic construction, and the header says so —
  the standing residual is an attacker with many addresses it can genuinely
  receive at, which is indistinguishable from that many legitimate joiners.
  The trailer is attached and stripped inside the transport, so no app or
  message-layer code changed. `WebSocketChannel` drops an
  accepted-but-never-handshaking connection after `k_handshake_deadline`,
  freeing slots a stalled TCP peer used to hold forever (that transport has no
  production call site yet).
- **The third-person/chase camera has a spring arm.** `render3d/camera_arm.*`'s
  `resolveSpringArm` (pure, 9 gtests) marches the pivot→desired-camera segment
  and shortens the arm to the last point clear of solid volume, refining by
  bisection so the stop distance moves smoothly instead of stepping (the
  jitter failure mode). One mechanism covers both classically-separate fixes: a
  hill *between* ego and camera shortens the arm, and a desired position that
  is itself inside terrain is caught by the same walk, so no separate
  heightfield clamp is needed. `updateChaseCamera`/`updateThirdPersonCamera`
  take the map and resolve through it; first-person is untouched (the eye sits
  at the ego, no arm to protect). Tunables in `app/view_tuning.hpp`:
  `k_camera_arm_clearance_mm` 250, `k_camera_arm_min_distance_mm` 1000,
  `k_camera_arm_step_mm` 250.
  **It is volume-aware, deliberately.** It walks `world/volume_sample.hpp`'s
  `solidIntervals` rather than `heightfield_pick`'s `intersectRayWithHeightfield`,
  which is layer-0 only — on the shipped cave map a layer-0 probe would let the
  camera sit inside a ceiling, a worse failure than the hill clipping this
  fixes. That is not a sim dependency: `world/` is a pure geometry library
  (`physics/` is the sim), and `region_wall_mesh`/`spawn_zone_mesh` already
  depend on it from render3d. `camera_arm` deps are `camera3d` + `world` only,
  and it carries a local solid test rather than linking `physics/volume_contact`.
- **The spawn shell encloses the held body, sized from the suit** (was a preview capsule until `2fb12bc`). The
  materialization bubble was a fixed 2 m ball a metre above the spawn point —
  a marble beside the body rather than around it. Radius now derives from the
  suit's own capsule through `app/suit_render.hpp`'s existing
  `capsuleDimsForSuit` seam: `capsuleCenterUpMm` (feet→capsule centre, matching
  `EntityRenderer`'s own mesh-centre formula so shell and capsule share a
  centre) doubles as the capsule's tightest bounding-sphere radius about that
  centre, scaled by `k_spawn_ghost_shell_margin_scale` for clearance. Both
  hardcodes are deleted, so nothing restates a radius. A translucent **preview
  capsule** now draws inside the shell for the whole countdown — the agent has
  no body in the world yet — at a higher alpha than the shell so a
  materializing body can't be mistaken for a live target; `SpawnMarker` gained
  a `suit_type` so a peer's preview uses *their* suit, not the ego's.
  `EntityRenderer` owns a third pipeline (cull **none**) for the shell, the
  same "one rasterizer-state difference, shared shaders" pattern the terrain
  renderer uses for depth bias: with `CULLMODE_BACK` a sphere containing the
  eye renders nothing at all. Cull-none over cull-front because a camera can be
  inside *another* player's shell (spectator follow, or walking through one),
  and cull-front would show the far hemisphere from outside; the accepted cost
  is that both hemispheres composite when viewed from outside, order-independent
  since they share one colour. Note ISSUES' premise that the ego's own camera is
  inside its shell did not hold — the spawn-preview camera sits back from the
  point — so the inside case is future-proofing plus the peer cases, not the
  ego countdown as described. Radius derivation gtested in `suit_render_test.cc`.
- **The Tab scoreboard is one table per team.** `app/scoreboard_layout.hpp`
  (pure, gtested) turns the pre-joined `ScoreRow`s into `ScoreboardBlock`s
  grouped by team in first-appearance order, each block being exactly
  `[team name?, header, player x N, total]`. The **totals row is derived** —
  summed from that block's own player rows in a second pass, never a parallel
  tally — and the team-name row is omitted entirely when no row carries a
  nonzero team, so a teamless mode (roam) renders as one block rather than a
  degenerate frame per team. The draw side uses **one** `ImGui` table shared by
  every block, so column widths are computed once and stay aligned across
  teams, while each block's frame is drawn manually from the cursor Y captured
  around its rows (rects added inside the table would clip to the last active
  column). Colours come from `render/visuals.hpp`'s `teamColor` only. The
  per-mode column set and total score are NOT built — see
  [PLAN-scoreboard.md](PLAN-scoreboard.md) §2, blocked on the user.
- **The spawn screen's dialogs are fixed, and the map sits beside them.** The
  funnel's prompt used to float at a viewport fraction over the map overview —
  unaligned with the panel it referred to, and covering exactly where you must
  click to place a spawn. The Loadout panel now draws at a fixed width
  (`k_funnel_dialog_width_px`) pinned top-right, and `app/funnel_dialog_layout.
  hpp`'s `joinPromptAnchorY` (pure, gtested) puts the prompt directly beneath
  it — or at the same top margin when no panel drew, which is the F8-mid-life
  case. Both map cameras reserve that column
  (`k_funnel_dialog_reserved_width_px`) and shift the map left into the
  remainder, so the dialogs sit over background rather than over the map.
- **The live spawn pick draws above terrain and zones.** The in-progress pick —
  the dot and direction trail between the picker's two clicks — was a
  depth-tested world-space sphere in the 3D path, while the *committed* markers
  already went through the screen-space no-depth ImGui path. The zone overlay
  deliberately disables depth test **and write** so it paints through an upper
  terrain slab; the live marker had no such exemption, so on a multi-layer map
  (cave, testbed) that slab depth-tested the marker away while the zone paint
  survived — the reported "marker hidden below terrain/zones". It now uses the
  same screen-space overlay path as every other marker. The 2D backend was
  never affected: `SDL_Renderer` has no depth buffer, so draw order is
  visibility order and the marker was already issued last.
- **Layer-above-0 terrain draws with a rasterizer depth bias.** A quad whose
  four corners all coincide with the layer below is culled by the mesher; one
  with only 1-3 coincident corners is genuinely different geometry and cannot
  be, yet sits near enough to z-fight along a layer meeting line on a map with
  a converging rim. `TerrainRenderer` builds **two pipelines** from the same
  shaders — the ordinary one, and a twin with
  `SDL_GPURasterizerState::enable_depth_bias` and
  `k_layer_depth_bias_constant_factor` (negative: depth runs near→0, compare is
  `LESS`, so pulling the biased fragment's depth down makes it win the tie
  consistently instead of alternating per frame). Each `ChunkDraw` carries
  whether it needs the biased pipeline (`needsDepthBiasPipeline(layer)`), and
  `render()` binds once per group rather than per draw. **No vertex is moved**,
  which is the point: region walls, the `k_layer_gap` caps that rely on a layer
  surface to close them, collision, heightfield picking and spawn-height
  resolution all keep reading the same unmoved geometry. (An earlier attempt
  that lifted layer>0 vertices 10 mm was rejected in review for exactly that —
  it would have opened see-through cracks where a region wall meets an upper
  layer.) The magnitude is the one thing no headless pass can pin down, since
  the factor scales the depth format's own resolvable step rather than world
  millimetres; the header says so, for whoever retunes it.
- **Remote projectiles reach a client (the `k_events` tag-byte bug).** A joined
  client saw none of anyone else's shots: `runClientThread` passed the raw
  datagram — leading `MessageType` byte and all — to `decodeEvents`, which
  (symmetric with `encodeEvents`) expects the tag-free payload. The one-byte
  offset made the leading `u16` event count parse as garbage, the sanity check
  rejected it, and every batch decoded to **silently empty**: the
  `RemoteProjectileReconstructor` was never fed, so remote shots simply did not
  exist client-side (their explosions still showed — those ride the snapshot
  interpolator). This also explains the older "no projectiles while
  spectating" report: a spectator has no own-shot predictions, so 100% of what
  it should see came through exactly this path. One shared
  `decodeDeliveredEvents` now owns the strip, and validates the message type so
  a wrong-typed datagram is loud (a programming error) while a malformed
  payload stays quietly dropped (hostile input must not be able to crash a
  client). The helper lives in `net/reliable_events.*` beside the encode/decode
  pair it guards, and every former hand-stripping call site (two netcode test
  suites) now routes through it, so nobody strips the tag by hand anywhere.
  Pinned by
  `SessionNetTest.AJoinersFireReachesAnotherJoinersRemoteReconstructor` — two
  real joiners against a real `GameHost`, one firing, the other asserting its
  reconstructor sees the shot, driven through the same production decode path.
- **Spawn-on-promotion (what makes `duel` playable at all).** `promoteFromQueue`
  only reassigns an entrant's team; it builds no body, because `GameServer` is
  pure and owns no spawn factory. So a promoted duelist used to sit bodiless
  forever — and since `duelistsPresent()` gates `beginRound()` on every duelist
  slot having a body, warmup never ended and the round never went live.
  `GameHost::tick()` now scans the `k_up_next` events `m_server.tick()` just
  produced and replays that entrant's **last requested spawn** (a joiner's
  `Joiner::last_spawn_request`, or the ego's `m_local_last_spawn_request`, both
  recorded on every request even when `resetAgent` no-ops behind the spectator
  gate) through the same `selectSpawn` placement an ordinary request gets. Two
  guards, both load-bearing: an entrant that **already has a body** is never
  touched (`resetAgent` replaces wholesale, so this would teleport and re-suit a
  body nobody asked to move — the ego is queued at *construction*, so it really
  does get promoted while standing), and an entrant with **nothing on record**
  is left bodiless rather than spawned at an invented point with an invented
  suit, which would put a player in the world outside its own funnel pick.
  Pinned by `GameHostTest.BothDuelJoinersGetBodiesAndTheRoundGoesLive` — two
  real joiners over a real `LoopbackLink`, both walking team-pick → spawn, both
  ending with bodies and the round live, entirely headless.
- **Duel: the client half.** What the ladder announces now reaches the screen.
  Wire: `MatchStateData` gains the **ladder** (`queue`, front first, capped at
  255 ids) — carried on the existing `k_match_state` broadcast rather than a
  message of its own, because it is convergent state read only alongside the
  phase/round it belongs to; `GameHost::matchState` fills it from
  `GameServer::queue()`. Session: one `SnapshotBuffer<MatchViewState>`
  (session.hpp) carries the whole match view to the render thread from **all
  three** paths — local play and the listen host read their in-process server
  (`matchStateFromServer` / `GameHost::matchState`) and drain
  `matchEvents()` for the local ego, which never goes over the wire; a pure
  client keeps the newest `k_match_state` sticky and decodes **`k_match_event`**
  (28) off the reliable stream into a ring, both aged on the `nowNs()` epoch
  like chat. Nothing is recomputed client-side: the session only re-expresses
  `phase_ends_ns` as a remaining duration against its own world clock.
  **Spawn-on-promotion** (the blocking item): a promoted duelist gets a team
  slot but no body, so warmup/intermission would wait forever for it.
  `app/duel_spawn.hpp` is the pure, headless-testable half —
  `wantsPromotionSpawn(DuelSpawnState)` (round-based **and** bodiless **and**
  not mid-round **and** on a numbered team) plus `DuelSpawnIntent`, which fires
  **once per promotion**, re-armed only by a new (phase, round) epoch or by a
  1 s retry (a spawn request is an unreliable datagram and warmup will not end
  without us). Each path applies it its own way: `GameServer::resetAgent` local,
  `GameHost::respawnLocal` on the host, `k_spawn_request` on a client — all
  reusing the player's **last picked spawn**, and `main.cpp` leaves the
  bird's-eye picker the moment a body appears without a pick of its own (a
  deliberately-opened `map_edit_mode` map is left alone). HUD: `render/
  visuals.hpp` owns the shared styling and the **pure banner selection** —
  `matchBannerFor(MatchEventData, MatchBannerViewer)` resolves one announcement
  per viewer (the round one duelist won is the round the other lost; a
  promotion concerns nobody but the promoted player; a spectator gets the
  neutral form), unit-tested in `render/renderer_test.cc`. `FrameScene::match`
  (`MatchHudView`) carries the already-resolved HUD and `app::drawMatchHud`
  draws it in **both** backends: an always-on top-**centre** panel (team scores
  in `teamColor`, round index, phase + mm:ss clock — clear of the top-left
  fps/ping + chat stack, the bottom-left status bars and the top-right loadout
  panel), a spectator strip with queue place and who is up next, and the
  transient banner at `k_match_banner_screen_y`, held then faded
  (`k_match_banner_hold_s` / `k_match_banner_fade_s`).

- **Teams in the sim.** `PlayerState::team_id` (`std::uint8_t`; `0` = no team /
  FFA, `[1, k_max_teams]` a numbered team, `k_spectator_team` the spectator
  sentinel) rides the snapshot — **wire format v5**, range-checked on decode
  (anything past `k_max_teams` that isn't the sentinel throws). It has to ride
  it: the damage path consults it. `damageLands` (`physics/physics_world.hpp`)
  is the single friendly-fire rule both damage sites call —
  `resolveProjectileCollisions`' direct hit and `applyExplosionForce`'s splash,
  each taking `WorldState::friendly_fire` from `stepWorld` — so a client
  predicts a friendly shot exactly as the server resolves it. Same numbered
  team + friendly fire off ⇒ **no damage**, but the round still connects and the
  blast still imparts its **impulse** (a teammate's boost keeps working); team 0
  is never suppressed, and **self-damage is never friendly fire** (rocket/disc
  jumps are unaffected), pinned by `FriendlyFireTest.*` in
  `physics/explosion_test.cc` plus the direct-hit case in `projectile_test.cc`.
  The owner's team is looked up on the live agents by owner id — see ISSUES.md
  for the dead-firer edge. `GameServer` owns assignment: `assignTeam` validates
  against the active `ModeRules::team_count` — a numbered team only up to
  `team_count`, and team **0 only when `team_count == 0`**, so a mode with
  teams has **no "no team" slot** to sit in — rejecting anything else without
  changing a thing. `assignSpectator` is a **separate entry point**, the only
  way to reach `k_spectator_team`; both keep the team per stable id, so it
  survives death/respawn like the id itself. Wire: `k_team_request` (25,
  client → server, through `net/reliable_stream`) carries a *kind* (join /
  spectate) plus a team byte, and decode rejects a kind or team it cannot
  mean — so a client can never claim the spectator slot as a numbered team.
  The accepted assignment travels back on the snapshot. UI: the map/spawn
  screen's Loadout panel gains a team block above the suit pick (buttons plus
  keys **F1-F4 = teams 1-4 with teams, F1 = play without them, F8 = spectate**;
  F5 is not a team key — see the join funnel above) publishing a
  `TeamRequest` the local/host paths hand straight to `GameServer` and the
  client sends reliably. The panel mirrors the server rule: numbered teams up
  to `team_count`, "no team" only for a teamless mode — and `team_count` itself
  comes from `main.cpp`'s `team_count_buffer`, **not** a client-side guess: for
  local play and the listen host it's seeded straight from that app's own
  `ModeRules` (accurate, since they own the `GameServer`); a pure client
  instead overwrites it from `k_match_state`'s `team_count` field the moment
  the first one arrives, since it has no `ModeRules` of its own. F3 is also the
  3D debug overlay and F5 the in-game fly camera, so **both of those toggles are
  gated to `k_playing`** — the map screen and the game never see the same press,
  and the picker keeps the cursor.
  Rendering: `render/visuals.hpp` owns the one team palette
  (`teamColor`/`teamTinted`, blended over the roster's identity color at
  `k_team_tint_strength`) — both render paths tint capsules and nameplates from
  it, never from a second table. The Tab scoreboard groups by team with a
  per-team totals header (`ScoreEntryData`/`PlayerScore`/`ScoreRow` carry the
  server's team so dead players still group); an all-team-0 board draws exactly
  as before. Bots take no team and stay in roam by default -- overridden by
  `bot_team` below for local friendly-fire testing. **End-to-end proof** (a
  team-having mode had never actually been run before 2026-08-03):
  `GameHostTest.TeamModeSuppressesFriendlyFireScoresPerTeamAndBroadcastsIt`
  drives a `tdm` `GameHost` through both team-assignment paths at once (the
  local ego via `requestLocalTeam`, a real joiner via a wire `k_team_request`)
  onto opposing teams, confirms a same-team hit is suppressed and an
  opposing-team hit kills and banks into the killer's team only, and reads the
  result back off `matchState()` — the literal `k_match_state` payload.

- **Spectators (minimum safe form).** A spectator has **no body in the world at
  all**: `assignSpectator` removes the agent (keeping the id → team mapping, so
  the choice survives) and `resetAgent` refuses to build one back while that
  mapping stands — so no respawn, spawn request or tick can conjure a
  spectator body. Local play rebuilds its whole `GameServer` on respawn, so the
  session thread carries the team across that rebuild by hand and swallows a
  respawn request while spectating. The app learns it authoritatively via
  `LocalPlayerView::is_spectator` (`publishWorld`'s `spectating` argument, fed
  by `GameServer::teamOf` locally, `GameHost::localTeam()` on the host, and the
  `k_stats` row for the ego on a pure client): bodiless **by choice** is kept
  distinct from bodiless by death, so the death check leaves a spectator alone
  instead of pinning it in the respawn picker, and the camera falls back to the
  F5 free-fly (3D only — see ISSUES.md). Both render paths now honour
  `FrameScene::ego_has_body` (capsule, nameplate, trail, debug vectors,
  crosshair/attach indicator), which nothing read before, and the Tab
  scoreboard drops spectator rows — their stats survive server-side and come
  back when they pick a team. Leaving spectate is just picking a real team,
  after which the ordinary spawn flow works again.

- **Chat commands: `/mode`, `/restart`, `/bot spawn`, `/kick`, `/spec`, `/team`** (landed
  2026-09-28 `cf7e1cc`, PLAN-server-commands; design in git history of that plan; PLAYTEST §EG).
  Everyone may run every command, in local play, on a listen host and on a dedicated server.
  `runChatCommand` parses against a `CommandContext` snapshot and yields at most one
  `ServerCommand` (`server/server_command.hpp`); `GameHost::takePendingCommands` hands them to
  the session thread, which executes them between ticks (`kickAgent`, `forceTeam`,
  `forceSpectate`, `addBot`, `resetTeamsForNewMode`). The bot roster (`server/bot_roster.hpp`,
  ≤ 32, ≤ 16 per command) keeps each bot's id, suit and requested team and is respawned on every
  rebuild (`/map`, `/restart`, `/mode`). `/mode` keeps only `friendly_fire` and `flag_return_s`
  from the config and sends every human back to the team step (`mode_changes` counter). Wire:
  `JoinRefusalReason::k_kicked`, `TeamAssignedData::forced`, `MatchStateData::mode_changes`.
  Clients adopt a Welcome of a new map generation on the same map, so `/map <current>` and
  `/restart` work without a reconnect. `world/game_mode.hpp` `modeName`/`modeKindFromName` is
  the one name table (config uses it).
- **Chat commands: `/map`** (landed 2026-09-15 `41111be`, PLAN-chat-commands;
  design in git history of `docs/plans/PLAN-chat-commands.md`; PLAYTEST §BT).
  A chat line starting with `/` is a server command answered privately to its
  sender as `k_server_chat_agent_id` ("server", light grey in the overlay),
  never stored in the ring or broadcast. `world/chat_command.hpp`
  (`isChatCommand`, `parseChatCommand`, `matchMapNames`), `world/map_catalog.hpp`
  (`discoverMapNames` over `maps/*.fpsmap`, read once at thread start),
  `server/chat_commands.hpp` (`runChatCommand`: `/map` lists, `/map <needle>`
  changes on a unique case-insensitive match else lists matches, unknown →
  "unknown command /x"; `handleChatOrCommand` is the single sanitising entry
  for every chat path). `GameServer::resetWorld` (between ticks; keeps teams,
  chat, ladder, id counter, rules; clears history, inputs, stats, uid archive,
  scores, eliminations; re-seeds via `setModeRules`) and `GameHost::changeMap`
  (re-Welcomes every joiner bodiless with its kept id, next snapshot FULL,
  event ring reset; announces `maps/<stem>.fpsmap`). The session thread does
  the I/O: all three thread mains own `owned_map`/`active_map`, respawn bots
  as at start and publish `SessionInfo` on the new `session_info_buffer`
  param; `runClientThread` drops the predicting client on the announced name
  and rebuilds on the re-sent Welcome, re-Hello-ing every 500 ms until it
  arrives (a lost Welcome is recovered). main.cpp's map-swap block is generic
  for all roles and returns a playing client to the spawn picker. Reviewer:
  mergeable after one round (done); leftovers in ISSUES "Chat-command
  leftovers". No art-critic round (nothing visual beyond the grey name).
- **Chat (all / team).** `world/chat.hpp` is the dependency-free leaf
  (`ChatScope`, `ChatMessage`, `ChatLine`, `k_max_chat_text_bytes` = 128,
  `k_max_chat_backlog` = 16, `sanitizeChatText`). Wire: `k_chat` (26, client →
  server: scope + text) and `k_chat_line` (27, server → recipients:
  `from_agent` + scope + text), **both through `net/reliable_stream`** like
  `k_team_request` — a lost chat line is one nobody can ask to have repeated.
  Chat text is the first free-form player-authored string on the wire, so it is
  bounded at both ends: the encoder caps it, **decode throws** on an over-long
  length byte, a truncated payload or a scope the enum has not got, and the
  server re-sanitizes (control bytes dropped) before storing or forwarding —
  the client's own bytes are never echoed verbatim, and the overlay passes text
  to ImGui as text, never as a format string. A line whose sanitized text has
  **no non-whitespace character is refused outright** (2026-08-11): `postChat`
  returns `std::nullopt`, the ring never sees it and no `k_chat_line` is sent.
  The UI already blocks an empty send, so this is purely the authority's own
  bound against a client that sends one regardless — which is exactly how a
  misrouted datagram used to surface as an empty line from a joiner (ISSUES,
  root-caused 2026-08-11: an untagged event ack whose `seq` low byte was 26
  dispatched into the `k_chat` case and decoded to empty text). Routing is
  authoritative: `GameServer::postChat` appends to a 16-line ring and
  `chatVisibleTo` decides
  recipients — a `k_all` line reaches everyone (**a spectator included**), a
  `k_team` line only agents the server has on the author's team, **except a
  DELIBERATE ASYMMETRY for spectators** (2026-08-04, reversing the original
  "spectator team-chat reaches other spectators only" rule): a spectating
  viewer is a permitted recipient of EVERY team's `k_team` line, so it reads
  both/all sides, while a player still only ever reads its own team's — see
  the comment on `GameServer::chatVisibleTo`. A spectator's OWN team chat
  (its "team" is `k_spectator_team`) still reaches only other spectators; the
  asymmetry only widens what a spectator reads, not who reads a spectator.
  `GameHost::postLocalChat`
  is the host ego's counterpart of the joiner's `k_chat`, `deliverChat` fans a
  line out to the local overlay and/or the joiner, and a `k_hello` replays the
  recent ring (all-scope lines, plus team lines only if the joiner already has
  an id whose team is known) so a joiner is not talking into a void. App seam:
  `ChatRequest` / `ChatLineTag` (session.hpp) — the overlay publishes what was
  typed, the session thread republishes the whole recent ring, which a
  top-left ImGui overlay (stacked directly under the fps/ping readout,
  `app/view_tuning.hpp`'s `k_hud_corner_margin_px`, so it never overlaps the
  bottom-left status bars) fades out by age (`k_chat_line_hold_s` /
  `k_chat_line_fade_s`, held opaque while typing) at the same background
  translucency every other HUD panel uses (`render/visuals.hpp`'s
  `k_hud_panel_bg_alpha`, also shared by `drawStatusBars`/`drawWeaponHud`
  now instead of a locally re-hardcoded 0.35). A line's SENDER NAME renders
  in that sender's own roster identity colour (the one source of player
  colours); its TEXT is coloured by scope via the pure
  `chatLineColor(scope, sender_team, own_team)` (`render/visuals.hpp`,
  unit-tested in `render/renderer_test.cc`) — white for all-chat, **that
  sender's own team colour** for a `k_team` line (`teamColor`, the single
  team palette — no second colour table, and this now applies identically
  whether the reader is a teammate or a spectator reading a team it is not
  on), yellow for a spectator's line (a spectator's "team" is
  `k_spectator_team` itself; tagged `(spec)` in the overlay next to a team
  line's `(team)` tag). The overlay looks each line's SENDER's team up from
  the stats roster (`main.cpp`'s chat block, `team_of_sender`) rather than
  assuming it equals the viewer's own team, since a spectator now receives
  lines from every team. Input capture mirrors
  `config_menu` exactly: `bind_chat` (**Y**, all) and `bind_chat_team`
  (**U**, team) open one field that releases relative-mouse capture
  (`apply_mouse_mode`), swallows every key event before it reaches gameplay or
  the menu toggle, zeroes the polled movement/fire input, and drops
  `FrameScene::allow_camera_input`; Enter sends, Escape cancels, and the
  text event of the opening keypress is dropped so the field never starts out
  holding "y".

- **Spectator camera: free-fly + follow (the in-game spectator kind, 3D
  backend).** A spectator starts in the F5 free-fly camera; **F6** attaches or
  detaches a follow camera, **F7** steps to the next live agent (wrapping), and
  `bind_toggle_view` (Z) flips that follow between third and first person — the
  very `updateThirdPersonCamera`/`updateFirstPersonCamera` path the ego uses,
  only anchored on `FrameScene::follow_state` instead of the ego. F6/F7 carry
  the same `k_playing` gate as F5/F3, so the map screen's team keys never see
  them. Free-fly and follow are mutually exclusive owners of the mouse; the
  follow camera looks around with the ordinary mouselook yaw/pitch (pitch
  clamped by the camera actually on screen). `app/spectate.hpp` holds the pure
  half — `nextSpectateTarget` picks only alive, non-spectator agents in
  agent-id order and wraps, `followedAgent` yields the followed state or
  nothing — so the frame loop only applies it: a target that dies or leaves
  rolls to the next one, and follow drops back to free-fly when nobody is left.
  **HUD**: `HudState::has_player_state` says whether any agent backs the HUD at
  all and `HudState::snapshot` carries the followed agent's own state, so a
  follower sees that player's shield/armor/energy, speed and weapon bars (read
  from their state, never a copy) and a free-flyer sees none of them rather
  than the ego's stale ones. Scoreboard, nameplates and the ping/fps overlays
  keep working in both. In first person the followed agent's own capsule and
  nameplate are skipped, exactly as the ego's are. World state itself --
  every OTHER agent, every projectile/explosion/trail -- draws whenever
  `render_api/renderer.hpp`'s `sceneShowsWorldState(FrameScene)` (`app_mode
  == k_playing`) is true, **never** gated on `FrameScene::ego_has_body`;
  only the ego's OWN capsule/nameplate/trail/crosshair/debug-vectors are
  `ego_has_body`-gated, in each backend. Pinned by `render_api:renderer_test`
  so a future edit can't quietly re-couple the two.

- **Bot count as config** (`GameConfig::bots` + `bot_team`, `server` domain).
  `bots` is a plain count with **`0` meaning no bots at all** (default 3, the
  light/medium/heavy trio; suits cycle past 3, upper bound 32). `bot_team` is
  the team they spawn on **if that team exists in the running mode** —
  `resolveBotTeam` (`app/session.hpp`) maps it to itself when it is in
  `[1, ModeRules::team_count]` and to teamless 0 otherwise. Neither is a mode
  option: both are plumbed from `GameConfig` to `runDedicatedServer`/
  `runPhysicsThread`/`runHostThread`, which resolve the team once (they are
  where `ModeRules` is in hand) and hand `spawnBots` a resolved id, so
  `spawnBots` itself stays dumb about modes. This replaced the old `bot_teams`
  friend/enemy-trio debug toggle and its `k_friend_bot_team`/`k_enemy_bot_team`
  constants: friendly fire is now tested by running a mode with
  `team_count >= 2` and pointing `bot_team` at your own team. Bot nameplates
  (`bot_<suit>`) have one definition, `unbound::app::botName` in
  `app/suit_render.hpp`. Pinned by `MakeWorldTest.*`/`SpawnBotsTest.*`/
  `ResolveBotTeamTest.*` in `session_test.cc`.

**Sound** (`src/unbound/audio`)
- Since PLAN-sound-design-pass (`e6c51b4`, 2026-10-03; three fix rounds, the third approved by the developer; design in `git show e6c51b4^2:docs/plans/PLAN-sound-design-pass.md`; run log `docs/reports/2026-10-02-plate-sound-ski-series.md` D7, D9, D12): a real engine. Placement and Doppler (`audio/spatial.hpp`, listener velocity and agent id in `ListenerPose`), fly-bys, a synthesized cue set (`synth.hpp`, `sound_cues.hpp`: per-weapon fire, explosions by blast load, bounces, hit duo thump/pling, hurt/crash by severity `amount/(amount+pool_after)`, flag swooshes and fanfare, chaingun spin loops from the sim's `spin_ns`), a voice budget (`voice_budget.hpp`; grace and releasing loop voices count against `loopCap(kind)`, D7) and a mixer with tape epochs (`sound_mixer.hpp`: replay at any speed incl. reverse; a dev pause publishes rate 0, freezing one-shots, D9). The session feeds it through `app/sound_feed.hpp` on every live path; `stepWorld` reports `BounceEvent`s (record-only `k_bounce` in replay files, deduced locally on clients); the host sends `k_damage_taken` (tag 41) to the damaged joiner. `sound.hpp` is gone (`sound_types.hpp`, `sound_queue.hpp`); `audio -> physics` removed. Tuning never heard by a human: PLAYTEST §GY. The text below predates this plan where it disagrees.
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
  (equal-power stereo). The listener pose (position + facing yaw) is published
  each frame from `main.cpp` (`SnapshotBuffer<ListenerPose>`, app-side, never
  serialized) and read by the sound thread. Not spectating, it's the ego's own
  pose, unchanged. Spectating, `unbound::app::listenerPose` (`app/spectate.hpp`,
  beside `followedAgent`) picks the actually-watched vantage instead: the
  followed agent's own position at the spectator's view yaw while following,
  or the free-fly camera's own pose while free-flying -- read straight off
  `followedAgent`/`Renderer::flyCameraPosition()`/`flyCameraYaw()`, never a
  copy. Local ego-origin sounds stay full + centered. `SoundMixer` renders
  interleaved L/R.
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

**3D renderer** (`src/unbound/render3d`, selected by `render_mode = 3d` in
`unbound.cfg`; `2d` is the default and permanent)
- Custom renderer on **SDL_GPU** (Vulkan on Linux); one render pass per frame
  (color + D32 depth) with scene draws before the ImGui HUD (`GpuContext`).
  Feature parity with the 2D view, playtest-verified.
- **Glow** (PLAN-add-glow, merged 2026-09-29 `f4dd0a2`; design in the plan's git history with the
  developer's changes in run log D19, D22): the scene renders into an R16G16B16A16_FLOAT target,
  a threshold bloom chain (13-tap downsample, tent upsample, `render/bloom_renderer.hpp`, levels
  from `glow.hpp` `bloomMipChain`) spreads every pixel brighter than 1.0, a composite writes
  `clamp(scene + bloom)` to the swapchain or screenshot texture, and the ImGui HUD draws after it,
  un-bloomed. Glowing draws pass a per-draw emissive `glowForAlpha(level, nominal alpha)` (levels
  in `glow_tuning.hpp`: thrusters, the dash flame at flash, heads and tracers, explosions at
  bright; the shield-flash shell and overcharge rim at faint with a rim falloff
  `k_glow_rim_exponent` so the suit keeps its colour). Graphics key `glow_percent` (0..200, default
  100, live; scene viewer `--glow-percent`): 0 is fully off (no emissive, no bloom; pixel-identical
  to pre-plan main on a disc-explosion scene), 200 doubles the halo.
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
  client (no damage events of its own) gets a `k_hit_confirm` from the host over
  the reliable sub-stream, so loss no longer costs a flash. Ping readout in the
  Timing tab.

**App & front end** (`src/unbound/app`, `render`, `config`, `serve`, `input`)
- `main.cpp` is the app shell (SDL/ImGui window, input sampling, render loop);
  the three per-role sim thread mains + the dedicated server live in
  `app/session.{hpp,cpp}` (SDL-free).
- **Abstract render seam** (`src/unbound/render_api`): the SDL-free view contract
  (`view_state.hpp`: `AppMode`/`PhysicsTickTiming`/`HudState`…) plus an
  abstract `Renderer` interface with `create2dRenderer`/`create3dRenderer`
  factories; `main.cpp` hands a per-frame `FrameScene` through it, and
  `app:session` + the sim layer depend only on `render_api`, never a concrete
  renderer. `app:main` links **both** backends deliberately — the runtime
  2d↔3d swap (X/Z) needs both present; a build-time single-backend `select()`
  was considered and dropped for that reason.
- **Two bodiless kinds, never one boolean** (`app/bodiless_kind.hpp`, a
  dependency-free leaf enum). Once `LocalPlayerView::has_body` is false there
  are two different situations, and flattening them into one flag is what broke
  the funnel: `k_owed` (the funnel is not walked yet — belongs on the map
  screen) and `k_watching` (asked to watch via F8 — gets the spectator
  cameras). The old `is_spectator` was set from `team == k_spectator_team` in
  all three session threads, which is true for BOTH. Each thread now also
  tracks whether that spectator state was **asked for** (from the
  `TeamRequest`'s own `spectate` flag) and publishes `k_watching` only when
  both hold. `join_flow.hpp`'s `usesSpectatorCameras(has_body, kind)` is the
  one predicate the app consults. The same class of collision bit twice more,
  both fixed: `app_mode == k_playing` is *also* true while watching (the
  spectator cameras need it), so gating the funnel's team/suit keys on it left
  a watcher with **no working way back into play** despite its own prompt
  promising F1-F4, and gating `map_edit_mode` on it made M from the spectator
  view enter a non-destructive edit with no body to protect, silently
  swallowing the spawn. `funnelInputLive` and `mapKeyReopen` now key those two.
- **K and M are one rule, not accreted gates.** `respawnKeyReopen` /
  `mapKeyReopen` (pure) express the whole difference between the two keys — K
  always discards a body and never preserves, M never discards and preserves
  exactly when there is one — and `main.cpp` runs both through a single reopen
  path that is **unconditional on `app_mode`**, so they answer from playing,
  watching, mid spawn-countdown, during warmup, as a queued duelist, and from
  the map screen itself. That path also cancels a spawn countdown already
  ticking, which previously landed anyway and undid the K press. The first
  click of the two-click spawn pick is now gated by `canRequestSpawn` too, not
  just the confirm: an out-of-order pick could never be undone, because the
  picker was already armed for the direction click.
- **F5 auto-join** (landed 2026-09-02; design in git history of
  `docs/plans/PLAN-auto-join-team.md`). On the map/spawn screen or while
  watching, in a team mode, F5 (or the picker's "Auto (F5)" button) sends
  `TeamRequestKind::k_auto_team`; the **server** picks in
  `GameServer::chooseAutoTeam` — fewer present players (bodies + queued humans,
  plus id-less joiners' `pending_team` reservations), then lower team score,
  then alternating parity — and answers `MessageType::k_team_assigned`
  (`TeamAssignedData`), which `JoinFunnel::adoptServerTeam` turns into the
  normal loadout step. A joiner with an id goes through `assignAutoTeam` →
  `assignTeam`, so `pickTeam`'s validation still applies; the client cannot
  name a team on this path. `GameHost::requestLocalAutoTeam` serves the listen
  host. `roam` ignores F5; in play F5 is still the fly camera.
- **Join funnel: spectate first, then team -> loadout -> spawn**
  (`app/join_flow.hpp`, pure + unit-tested). EVERY session path joins bodiless:
  local play and the listen host `assignSpectator` their own ego before the
  first tick, a joining client has no body until its first spawn request. The
  app walks one ordered funnel — `JoinStage` `k_pick_team` -> `k_pick_loadout`
  -> `k_pick_spawn` -> `k_playing`, with `k_watching` parked beside it (F8) —
  and `canRequestSpawn` is the single gate every spawn confirm consults, so
  **nothing spawns before a team is chosen**. The picker SHAPES ITSELF to the
  server's announced `team_count` (`k_match_state` -> `team_count_buffer`, never
  local config): with teams it offers exactly those, with none it collapses to
  `F1 = play` (the no-team team). That is what makes team 0 unreachable as a
  played team in a team mode — the bug it fixes. `F8 = spectate` throughout;
  **F5 is no longer a team key** (see KEYS.md). Switching team **destroys the
  body server-side** — `GameServer::assignTeam` removes it whenever it changes
  an existing assignment, so a client cannot keep one by not cooperating — and
  the funnel rewinds to the loadout step. A joiner's team pick arriving before
  it has an agent id is held on its `GameHost::Joiner` and applied at
  `addAgent`, which is also the team `selectSpawn` places that first spawn with.
  Per-team loadout restriction is a declared SEAM only (`suitAllowedForTeam`) —
  loadout data is still a placeholder.
  **Funnel prompts**: the step the funnel is waiting on is stated outright, not
  left to be inferred from greyed-out controls. `app/join_prompt.hpp` is the
  pure, unit-tested mapping — `joinPromptFor(JoinStage, has_teams)` → a
  `JoinPrompt` (title, step N of 3, the key list, the click alternative, an
  optional aside, and a `JoinPromptTone`): "CHOOSE YOUR TEAM" / "CHOOSE YOUR
  LOADOUT" / "CHOOSE YOUR SPAWN POINT", `k_watching` → the calmer "SPECTATING"
  resting form, `k_playing` → **no prompt at all**. The key hints
  (`k_team_keys_hint` / `k_play_key_hint` / `k_spectate_key_hint` /
  `k_suit_keys_hint` / `k_spawn_confirm_key_hint`) live there once and the
  picker panel's own headings read the SAME constants, so the prompt and the
  buttons can never advertise different keys. `app::drawJoinPrompt`
  (`hud_overlays_common`) draws it: a large-title, translucent, `NoInputs`
  window centred at `render/visuals.hpp`'s `k_join_prompt_screen_y` (0.38) —
  below the match banner's 0.24 and clear of the top-left fps/ping + chat, the
  top-centre match HUD, the top-right loadout panel and the bottom spawn
  confirm; taking no input, so a map click still reaches the spawn picker under
  it. Submitted from `main.cpp` with the shell's other ImGui windows, so BOTH
  backends show it, and stood down while a spawn countdown runs (that has its
  own message).
- **Spawn flow**: spawn position+direction is remembered app-side across the
  session; the map-select screen is reachable while alive (`bind_map`,
  default M — edits the NEXT spawn/loadout non-destructively), on death, and via
  `bind_respawn` (default K), which is **die and re-pick**: a
  server-authoritative suicide (`SuicideRequest` → `GameServer::killAgent` on
  every path — local, listen host, and `k_suicide_request` over the reliable
  stream from a joining client) that drains the ego's armor so the NEXT tick's
  `stepWorld` kills it through the ORDINARY death path (one `DeathEvent`,
  killer == victim, counted by stats/ladder/announcements alike), then opens the
  same screen M opens. Enter or the "Spawn Here" button confirm. True top-down orthographic map camera; picks clamp to
  the map's half-extents at the source. Confirming starts a
  `respawn_delay_s` countdown with a spawn-preview camera anchored at the
  chosen point + a translucent ghost sphere; markers render as screen-space
  min-width rings in the player's own colors in both the 3D map and 2D
  birds-eye views, and are server-synced join-metadata
  (`k_spawn_marker`/`k_spawn_markers`) so every client sees every player's
  marker (all-visible for now) and their countdown ghost. Suit/loadout picker
  has clickable buttons beside the 1/2/3 keys. Spawning is structure-aware
  (`spawnSurfaceHeight`: highest surface wins — atop a ramp works, under a
  covered spot cannot happen).
- **Config as data, single source of truth** (`config/GameConfig`): every field
  is declared once in a descriptor table (`config/game_config_fields.hpp`: key,
  `ConfigSection`, kind, constraints, member pointer). `parseGameConfig`/
  `serializeGameConfig` and a generated JSON schema (`configSchemaJson()`, served
  at `GET /schema`) all derive from that one table — adding a field is a
  one-place edit. Bad values warn-and-default, never block launch.
- **Wheel bindings and slot keys by loadout position** (landed 2026-09-03,
  `0bcea13`; design in git history of `docs/plans/PLAN-housekeep-config-files.md`).
  `Mouse Wheel Up` / `Mouse Wheel Down` are bindable names for every
  `InputAction` (`input/input_sampler` `Action::wheel_mask`, `WheelNotches`,
  `applyWheelNotches`; a notch is a one-frame level, one press per frame per
  direction). A direction bound to any action is consumed before
  `Renderer::onMouseWheel`; an unbound one still dollies/zooms. Both the
  in-game menu and the browser panel capture a wheel event into those names.
  Slot keys are `bind_weapon_slot_1..4` → `physics/loadout.hpp`
  `nthWeaponSlot` (n-th occupied non-melee slot), plus `bind_weapon_slot_melee`
  and `bind_weapon_slot_arm` (no-op until the arm has equip state).
  `bind_weapon_next`/`prev` defaulted to the wheel here; PLAN-add-fov
  (`0f4f888`) unbound them a day later so the first-person wheel steps the
  FOV. No sim or wire change.
- **Read-only default config** (PLAN-config-default-guard merged 2026-10-01 `e8e89a4`): `default` (`k_protected_config_name`) is never written by the game or the panel. In-game Save skips an unchanged default domain and asks for a new name for a changed one (`domainSaveVerdict`, `SaveAsPrompt`); the loadout screen and the browser do the same; F11 on default switches but does not save; `POST /configs/<domain>/default` answers 403, a merged `POST /config` that changes a default domain answers 409 and writes nothing; `GET /configs/active` lets the page load the active selection; `--config <name>` creates its missing domain files (`ensureNamedConfigFiles`); the HUD watch follows `active.cfg`. PLAYTEST §GN.
- **Per-domain named configs** (`config/game_config.*`, `configs/` dir): the
  config is split across six domains — `graphics`, `input`, `player`, `server`,
  `hud`, `loadouts` (one per `ConfigSection`) — each a `<name>.<domain>.cfg`
  text file. The config directory resolves `--config-dir` > `UNBOUND_CONFIG_DIR` >
  `configs/`; a `default.<domain>.cfg` per domain is checked in, each listing
  every descriptor key of its domain in table order (unbound bindings as
  `bind_x =`), pinned by `config/default_config_files_test` over the
  `//configs:default_cfgs` filegroup. `active.cfg` selects which named config each
  domain loads (absent/partial = `default`). `--config <name>` **writes
  through** to `active.cfg` (`writeActiveSelectionForName`, selecting `name`
  for all six domains) before anything loads — there is no separate in-memory
  override path, so the running session, the in-game settings menu, and the
  `--configure` browser panel always agree on the same selection. An invalid
  name is rejected early and leaves any existing `active.cfg` untouched. A
  domain whose named file is missing falls back to `default.<domain>.cfg`
  before giving up on schema defaults; the `player` domain additionally mints
  and persists a **fresh** `player_uid` whenever it falls back this way, so
  each named config gets its own stable identity from its first launch
  instead of inheriting `default`'s — the point of running several setups
  (distinct player identities) on one PC. A legacy single `unbound.cfg`
  auto-migrates on first run (split six ways + backup kept). A stray
  cross-domain key inside a domain file is a hard error, not warn-and-default.
  `main.cpp` assembles the six into one merged `GameConfig` via
  `loadGameConfigFromDomains` — its in-memory shape is unchanged.
- **Browser panel** (`serve/ConfigServer`, `--configure`): loopback-only HTTP
  server, tabbed UI whose controls **render from `GET /schema`** (typed inputs:
  number w/ min-max, color picker, enum select, in-browser key capture) rather
  than a hardcoded field list; per-domain load/save/selector via `GET /configs`,
  `GET`/`POST /configs/<domain>/<name>`, `POST /configs/active` (`GET`/`POST
  /config` remain as a merged-view convenience). It is a **launcher** — each
  start action spawns an independent game/server child (`posix_spawn` of this
  binary with flags) and keeps serving, so one window can run a server and join
  it repeatedly.
  Since PLAN-config-panel-fixes (`b607824`, 2026-10-01): dragging a HUD preview element no longer scrolls the page (the rows box `#form-hud` scrolls on its own); the hud tab has three kinds, player HUD, spectator HUD and crosshairs, each showing only its own editor; the loadouts tab offers Utility / Weapon / Grapple and a Deployable chassis with per-suit labels like the in-game screen (`/loadout_tables` carries `deployable`, `deployable_label`, `default_deployable`). The JavaScript is unexecuted by any test: PLAYTEST §GI.
- **FOV-scaled mouse look** (PLAN-fov-sensitivity-and-spawn-key merged 2026-10-01 `1b5c282`): input `mouse_fov_scaling` (default on, live) multiplies the look rate of the play mouselook, the F5 fly camera and the spectator camera by `fovSensitivityScale(target, rest)` = tan(target/2)/tan(rest/2) (`app/mouse_sensitivity.hpp`), so a zoomed view turns proportionally less; it follows the FOV target of the previous frame, not the glided FOV (accepted by the plan). The SPAWN NOW key is removed (KEYS.md). PLAYTEST §GJ.
- **Field of view** (landed 2026-09-04, `0f4f888`; design in git history of
  `docs/plans/PLAN-add-fov.md`; PLAYTEST §AJ). `graphics` gains `fov_min_deg`
  45 / `fov_deg` 90 / `fov_max_deg` 110 (20–120, horizontal degrees),
  `fov_step_deg` 5, `fov_transition_ms` 100 — all live in the menu. Pure
  `render/fov.hpp`: `normalizeFovRange` (clamp then order), `applyFovCommands`
  (reset > set_min > set_max, then steps, holds override the return without
  touching the stored base), `advanceFovTransition` (snap on first call,
  linear glide, retarget from the current value), `verticalFovRad(h, aspect)`
  = 2·atan(tan(h/2)/aspect); `app/fov_input.hpp` turns the seven `k_fov_*`
  action levels into commands (edges for steps/sets, levels for holds). The
  3D backend drives `Camera3D::vertical_fov` from `FrameScene::fov_target_deg`
  /`fov_transition_ms` (defaults 90/0, so `scene_viewer` renders the target
  exactly). An unbound wheel notch in first person steps the FOV; elsewhere
  it keeps its old meaning; `bind_weapon_next`/`prev` therefore default to
  unbound now. No sim or wire change.
- **Advanced options tick** (PLAN-advanced-options merged 2026-10-01 `43c729a`): both editors have an "advanced options" tick, off by default; off hides the 25 fields named in `FieldDescriptor::advanced` (`config/game_config_fields.hpp`: glow %, third-person camera offsets, FOV step/transition, spectator fly speeds, `tutorial_completed`, ...) and in game also the raw hud/loadout lines. The schema marks them `"advanced":true`; the in-game tick lives in `ConfigMenuState::show_advanced` (`fieldShownInMenu`), the browser's in localStorage `unbound.advanced`; neither is written to a config file. PLAYTEST §GL.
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
  header. `respawn_delay_s` (`server` domain) is the same kind of exception:
  local play and a listen-host read it off `config` at confirm time; a joined
  client instead uses the host's `k_session_info` announcement (see above),
  never its own local value. The rest of launch-only `graphics`/`server` (window/
  backend/net) are marked "restart to apply" at domain granularity. Works
  under both render backends. (Feel is playtest-pending — see ISSUES.md.)
- **Development time scale** (PLAN-dev-time-scale, merged 2026-09-29 `f44a929`; design in the
  plan's git history): local sessions only. Keypad + / - step the tick's wall period by 5 % of
  normal (5..400 %), Keypad * resets, Keypad / pauses (`app/time_scale.hpp`, published to
  `runPhysicsThread` through a `SnapshotBuffer<app::TimeScale>`; a change never causes a catch-up
  burst). The settings menu has a closed "development (this session only, not saved)" section
  (slider, paused, reset), disabled outside local play. An amber `TIME <p>%` / `TIME PAUSED (<p>%)`
  label shows while not at 100 %. Poses now advance between ticks: `FrameScene::pose_ns` and
  `animation/sub_tick.hpp` `subTickPoseState` advance the arm, switch, melee, throw and charge timers by
  the (monotone per snapshot) sub-tick fraction, so slow motion is smooth; scene_viewer keeps
  `pose_frac = 0` and its pictures are unchanged. Not a config field, never saved.
- **Dedicated server** (`--serve`): headless, no window, no local ego — bots +
  every joiner over UDP (up to `max_players`). First step of the client/server split.

## Testing a team mode (tdm) by hand

`tdm` needs no new mode logic (`team_count = 2` + kills scoring, both already
covered above) but had never actually been played, so this is the manual
smoke test for team switching, friendly fire, and the team scoreboard.

1. Two machines (or two terminals on one, using `--connect 127.0.0.1`): one
   runs the **listen host**, the other **joins**.
2. On the host's `configs/default.server.cfg` (or whichever config set
   `active.cfg` selects for the `server` domain; the config-menu Server tab
   edits the same file, restart-to-apply), set:
   ```
   game_mode = tdm
   friendly_fire = 0
   ```
   (`team_count`/`score_limit`/`time_limit_s`/`warmup_s`/`intermission_s` can
   stay `0` — `0` means "keep the `tdm` preset's own value", which is already
   `team_count = 2`, `score_limit = 50` kills, `warmup_s = 10`,
   `intermission_s = 10`.) Launch it with `./play --host`.
3. Join from the second machine/terminal: `./play --connect <host-ip>`.
4. On **each** client's bird's-eye spawn screen, the Loadout panel now shows a
   "Team (F1-F4 / F8)" block (not "Team (F5 / F8)" — if you see the latter,
   `team_count` didn't arrive from the server yet, or you're still on `roam`).
   Press **F1** on one client and **F2** on the other (or click the "team 1"/
   "team 2" buttons) to land them on opposing teams, then spawn.
5. **Team switching**: press F1/F2 again mid-session (or F8 to spectate, then
   a numbered team again to return) — the capsule tint (`teamColor`) and the
   Tab scoreboard's team grouping should update within one snapshot.
6. **Friendly fire**: with `friendly_fire = 0`, shots between two players on
   the *same* team should visibly connect (tracer/impact) but deal no damage;
   put both clients on the same team to check. Shots across teams should
   damage normally. Flip `friendly_fire = 1` on the host and restart the
   match to check the opposite.
7. **Team scoreboard**: hold **Tab** on either client. Rows should group by
   team with a per-team kill total header; kills on the opposing team should
   accumulate into that shooter's team's total, never the victim's team's.
8. **Team spawn zones** (all three maps author them now): run the host with
   `map = testbed`. Pick a spawn point anywhere; once the server has you on
   team 1 you land in one of the three western circles (r = 6 m) and team 2 in
   one of the three eastern ones, whatever you picked, with the solid side wall
   between them. A point already inside your own team's zone is honoured as
   picked — unless another body is standing within 2 m of it, in which case the
   server slides you off it (see the separation rule above). `rolling_hills`
   authors north/south squares and `cave` NW/SE triangles instead.

## Known non-obvious constraints

- A **clamped** networked session (`server_clamp = y0`) uses one fixed shared
  slice at y=0 (the 2D reduction of a 3D plane). An **unclamped** session (the
  default) lets each client's view pick its heading; a side/2D client on an
  unclamped server keeps its local slice-direction heading but has no hard
  plane clamp (an explosion can push it off-plane and nothing snaps it back).
- Admission has **no session token**: a forged Hello can still occupy a slot
  (ISSUES.md, "Forged-Hello session hijack") — with N peers that is now a
  slot-exhaustion shape as well as a hijack one, bounded by the transports'
  `k_max_peers` cap.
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
  `.fpsmap` stored format is unaffected. Render, the wire structs and
  damage/hitpoints are **deliberately not typed**: typing the wire would
  couple `net` to mp-units (the six put/get helpers in `serialization.cpp`
  are the single conversion choke point), and render is untyped by rule.
- `WorldState::constraint` is **not serialized** — deserialized snapshots
  default to clamped, so both the local predicted-client path and a networked
  joiner re-apply the session clamp after every `applySnapshot` via
  `GameClient::setConstraintOverride` (fed from `k_session_info` on the wire).
- `WorldState::phase`/`friendly_fire` are **not serialized**, same rule and same
  fix: deserialized snapshots default to `k_live`/`false`, so a predicted
  client re-applies the server-announced pair after every `applySnapshot` via
  `GameClient::setMatchOverride` (fed from `k_sim_rules`).

## Midair (PLAN-add-midair, 2026-10-07 `06f50d1`)

A direct hit (and that round's own contact blast on the same target) by a lead-worthy body (`ProjectileDescription::midair`: ball, disc, bolt, grenade, mine, mortar shell; never bullets or the rail slug) on an airborne opponent (`physics/midair.hpp` `isAirborne`: none of `grounded`, `skiing`, `ski_locked`; a grapple cord counts as airborne) sets `DamageEvent::midair`; every other blast (ground, structure, fuse, proximity, round-round, mine) never does, so juggling does not count. The trigger is the transient, unserialized `ProjectileState::struck_agent`; the team check uses the round's stored `owner_team`. `DeathEvent::midair` follows the attributed event; the server sends `k_kill` with `value = k_kill_value_midair` and the feed reads "midaired"; `PlayerStats::midairs` counts contacts (server-side only). `k_hit_confirm` is now type + u64 target + u8 midair (`HitConfirmData`, `hitConfirmFor`, no version bump); the ka-tching `SoundKind::k_hit_midair` replaces the pling on local, host and joined client (one round trip late there). Snapshot 61, kernel hash and replay format unchanged. Design: the deleted plan in git (`3e5e398`); leftovers ISSUES "Add-midair leftovers"; playtest PLAYTEST HI.

