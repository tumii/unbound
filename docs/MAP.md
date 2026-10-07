# Module map

One screen per package under `src/unbound/`: what it is for, the headers that
define its public surface, and the dependency direction that is allowed. Read
this before opening code; open STATUS.md only for the section a task points at.
Owner: the orchestrator, updated whenever a module is added, moved or re-cut.

Everything is in namespace `unbound::`. Tests are gtest `*_test.cc` beside the
code they test (77 test targets in total). Shared test support lives in
`src/unbound/testing/`.

## Dependency direction (package level, from `scripts/dependency-graph.sh`, 2026-09-03)

```
core  <- world <- physics(:types | :sim) <- sync <- net <- server
                                   ^          ^      ^
                                   |          |      +-- client
                                   |          +--------- audio (:types only)
                                   +-------------------- render:api <- the render backends
                                                                    <- render:backend_2d
                                                                    <- render:backend_3d
                                                         ui <- render:api (+ render:camera3d, see below)
config <- serve                platform <- net, serve, app
input:keymap <- core, physics:types, common:suit      app depends on everything
game (//unbound/game) <- physics, client, net, input, serve, sync, testing, render:(api, backend_2d,
                          hud, hud_bar_values, shield_regen, suit_render, entity_effects, melee_trail, weapon_pips,
                          backend_3d),
                          tools/scene_viewer, server, ui, app
common (//unbound/common) <- game, core, world, physics, audio, net, overview, ui, client,
                              render:* (api, backend_2d, backend_3d, hud, hud_bar_values,
                              hud_layout, hud_overlays_3d, melee_trail, minimap_layout, suit_render, view_cameras,
                              visuals), input, serve, server, sync, testing, tools/scene_viewer
modelling (//unbound/modelling) <- physics, animation, render:(entity_effects, entity_visual_tuning)  (modelling -> common only)
```

- Leaves: `common` (`//unbound/common`: pure types and definitions, no
  out-edge to `src/`; enforced by `check_structural_deps.sh` assertion 6),
  `game` (`//unbound/game`: common only, no out-edge to `src/`; assertion 7),
  `core` (common only), `world` (core, common), `platform` (OS only),
  `config` (world only, for `ModeKind`), `modelling` (`//unbound/modelling`: common
  only; assertion 8).
- `//unbound/<path>:<t>` shows in the graph as package `<path>`; a name that
  collides with a `//src/unbound` package makes the script exit 2. The query
  keeps every direct edge among cc targets (the pre-2026-09-25 query hid
  about 50), but not exec/tool deps (shader embedding, `map_compile`).
- `physics:types` is data and declarations; `physics:sim` is the kernel. Anything
  that only reads or transports `WorldState`/`PlayerInputState` depends on
  `:types`; only code that *advances* the world (server, client prediction,
  physics tests) depends on `:sim`. The old `:physics` alias is gone.
- **The graph is checked.** `scripts/dependency-graph.sh --check` (a thin
  wrapper over `scripts/depgraph.py`, unit-tested in `scripts/depgraph_test.py`)
  fails on any package cycle, any edge not allowed by
  `scripts/dependency_rules.txt`, and on `world` reaching stb. Run it before a
  merge; tighten the rules file when a plan removes an edge, never loosen it
  silently. `docs/graphs/before.svg` / `after.svg` (+ `.dot`) show the graph
  before and after the 2026-09-03 re-cut; regenerate with
  `scripts/dependency-graph.sh --out docs/graphs` (uses `dot` when installed); the current
  diagram is `docs/graphs/packages.{dot,svg}`. Since PLAN-test-and-deps-hygiene the wrapper also
  runs `scripts/unused_deps.py --check` (allowlist `scripts/unused_deps_allow.txt`, tests in
  `scripts/unused_deps_test.py`, run by hand). `tools/run_tests.sh` is the test command: unit stage,
  then `//:smoke` (root `BUILD.bazel`; `manual` + `smoke` tagged timing probes).
- No renderer depends on `app` any more, and `backend_2d` / `backend_3d` never
  depend on each other. **Known leftovers** (ISSUES "Refactor / architecture"):
  `ui:projectile_tracer` needs `render3d::Vec3`/`Vec4`, which still live in
  `render/camera3d.hpp`, so `ui` → `render:camera3d` and `render:backend_3d` →
  `ui` exist until those types move into `render:api`; files that came from
  `render3d/` keep the `unbound::render3d` namespace.
- Nothing above `platform/` may `#ifdef` on the OS.

## Packages

- **`unbound/common`** (`//unbound/common`, one Bazel package; a leaf, depends on nothing in
  `src/`): pure types and definitions shared by every layer. `fundamental_types.hpp`,
  `units.hpp` (mp-units quantities, incl. `NewtonF64`), `enum.hpp`, `extension.hpp` (per-row optional
  extensions), `color.hpp`; `weapon/fuse.hpp` has `Fuse::arm_delay` since PLAN-mortar-arming (`690ce09`, test `:fuse_test`); `weapon/projectile_palette.hpp` (`:projectile_palette`, since PLAN-move-projectile-palette-narrow-overcharge `687613d`: the projectile colour per payload, kind and weapon as `Color`; `render/visuals.hpp`, the HUD feed and the browser table read it); `weapon/` (`:weapon`): `weapon_type.hpp`,
  `projectile_type.hpp`, `payload_type.hpp`, `impact_behavior.hpp`, the category and
  description headers, the tables `weapons.hpp` (`weapon::describe`, arm predicates
  `isArmThrowable`/`isArmItemWeapon`/`isArmOnly`, `armThrowWeapon`, `k_default_arm_throw`,
  `weaponFromName`), `projectiles.hpp`, `payloads.hpp`, `impact_behaviors.hpp`, and the
  per-row extensions `explosion.hpp` (push, every push fits a byte), `fuse.hpp`, `grapple.hpp`
  (`weapon::Grapple`), `protector.hpp` (`weapon::Protector`, incl. the turret `gun`), `marker.hpp` (`weapon::Marker`, the marker turret),
  `magazine.hpp`, `melee.hpp`, `damage_profile.hpp`, and since PLAN-extract-1 (2026-09-27, moved from physics `:types`) `slot.hpp` (`InventorySlot`), `weapon_table.hpp` (the constexpr weapon catalogue; `weaponSpinup`), `spinup.hpp` (`weapon::Spinup`, the chaingun spin-up extension, PLAN-weapon-warmup), `melee_table.hpp` (the melee spec), `projectile_properties.hpp` (constexpr physics/yield table per projectile kind); `suit/` (`:suit`): `suit_type.hpp`
  (`suit::SuitType`), `suit_description.hpp` (`SuitDescription`, `WeaponCapacity`), `suits.hpp`
  (`k_suits`, `describe`, `name`, `displayName`, `suitFromName`, `weaponPositionCount`). Include the narrowest header (the enum
  header when only the type is named) and give the including target a direct
  `//unbound/common:*` dep so `scripts/dependency-graph.sh` sees the edge. Human review
  pending after the 2026-09-25 refactor series.

- **`unbound/game`** (`//unbound/game`, PLAN-extract-0, 2026-09-27): game rules over the
  `//unbound/common` tables. Depends only on `//unbound/common`, reaches nothing in `//src`
  (`check_structural_deps.sh` assertion 7). Layering: common <- game <- physics <- the rest.
  Today `match_phase.hpp` (`:match_phase`), `bot_name.hpp` (`:bot_name`, `botDisplayName`), and
  since PLAN-extract-2 `arm_item.hpp` (`:arm_item`, `ArmItem`), `arm.hpp` (`:arm`: `armItemName`
  .. `armCarriesMines`, `k_arm_spinup_ns`, `k_grenade_reload_ns`, `k_railgun_reload_ns`), `shock.hpp`
  (`:shock`, the shock payload rules), `shield.hpp` (`:shield`, `k_shield_max_hitpoints`,
  `k_shield_regen_delay`), and since PLAN-extract-3 `damage.hpp` (`:damage`; since PLAN-unify-force-damage `1e63f1b`: κ `k_hitpoints_per_newton_second`, P `k_penetration_factor`, `bluntHitpoints`, `penetratingHitpoints`, `blastCentreHitpoints`; deps `common:{units,weapon}`, `:melee_table` (`meleeHitArmorDamage`); `audio`, `game:loadout_stats` and `serve:config_server` depend on it),
  `weapon_rating.hpp` (`:weapon_rating`), `loadout.hpp` (`:loadout`: `Loadout`, `capacityHolds`,
  `weaponFitsLoadout`, validation; `deployable_choice.hpp` (`:deployable_choice`, PLAN-config-panel-fixes `b607824`: `deployableArmItems`, `isDeployableArmItem`, `defaultDeployable`, `deployableSelectable`, `deployableLabel`, moved from `app/loadout_screen.hpp`, which re-exports them; read by `serve` for `/loadout_tables`); its `namespace detail` stays `unbound::detail`, outside the
  inline `game` namespace, so `detail::` stays unambiguous in core); physics applies these rules,
  it no longer owns them. Since PLAN-extract-4 also `flag.hpp` (`:flag`, the flag's definitions and
  rule constants), `deployable.hpp` (`:deployable`, `DeployableKind`, mine constants, deployable ids)
  and `loadout_stats` (`:loadout_stats`, the loadout readout; the package's first `.cpp`).
  `unbound/common/units.hpp` now also holds `toNanos(NanosecondI64)`. All
  in `inline namespace game`; the extraction series (PLAN-extract-1..4) moves arm/shock/shield,
  loadout/rating/stats and flag/deployable rules here, and PLAN-extract-5/6 create
  `//src/unbound/animation` for presentation poses.

### core
Dependency-free value types and helpers. `types.hpp` (Vec2/3 doubles),
`vec3.hpp` (typed vectors), `units.hpp` (every mp-units alias, e.g.
`MilliMeterF64`; add the alias here first), `angle.hpp` (quantized uint16 turns),
`interp.hpp` (sub-tick lerp). Tests: `angle_test`, `interp_test`.

### world
`team_palette.hpp` (`:team_palette`, the team hue table — one source for
capsules, zones, minimap, browser); `overview_terrain.hpp`
(`:overview_terrain`, the map's grey height-shade grid for minimap and spawn
screen);
The map and everything derived from it, physics-free. `map_data.hpp`
(`GameMap`, layers, structures, regions, spawn zones, objectives; `.fpsmap` I/O),
`region.hpp` (plan-view shapes, the only vertical faces), `spawn_zone.hpp` (+ `spawn_zone.cpp`: `MapZone` with `MapZoneKind` capture|course and optional `ZSpanMm`, `SpawnZone::zone_index` and `z_span`, `mapZoneContains` (edges included), `effectiveSpawnZoneTeam` — the zone-ownership resolver, pure; `volume_sample.hpp` `pointInOrOnPlanShape` is the edge-inclusive twin of `pointInPlanShape`),
`play_bounds.hpp` (`PlayBoundsMm`, `BoundsStyle`, `boundsContain`; the optional
inset play area, `effectivePlayBounds` in `map_data.hpp`),
`structure_primitive.hpp` (box / wedge / pipe, each with a `StructureStyle`), `structure_footprint.hpp` (plan-view footprint + top z of a primitive, for the overviews), `structure_style.hpp` (fill/grid/outline RGBA data leaf; `GameMap::structure_style` is the map default), `volume_sample.hpp`
(`solidIntervals`, `nearestBoundaries`, `sweepBoundaries`, `regionBoundaryLoop`),
`structure_contains.hpp` (`structureContainsPoint`, point-in-primitive for
box/wedge/pipe), `jet_clearance.hpp` (`clearanceAlong`: marching cast to the
first solid sample, terrain + regions + structures; read by `physics:sim`),
`game_mode.hpp`, `match_event.hpp` (kinds incl. kill/joined/left/team-joined, `detail`/`value`) and `score_rules.hpp` (`scoreWeightsFor`/`scoreFor`, the per-mode SCORE formula) (dependency-free leaves), `chat_command.hpp` (`/`-command parsing and map-name matching, pure), `map_catalog.hpp` (`discoverMapNames`, filesystem), `chat.hpp`
(data + sanitizer). Build tools `map_compile` / `map_export` bake
`maps/<name>_source/` (JSON + 16-bit PNG) into `maps/<name>.fpsmap`; their
stb/json deps never enter the game graph. Tests include the baked integration
fixtures `testbed_map_test`, `cave_map_test`.

### overview
The minimap/map-overview model, its own package since `52110bf` (map-editor forward
path): `overview.hpp` (`buildOverviewFrame` — `OverviewAgent/Shot/Blast/Frame`
for the HUD minimap, the map screens and the browser watch view). Depends on
`core`, `physics:types`, `world`; used by `render:hud`/`:minimap_layout`/
`:api`/`:backend_2d`, `app`, `serve`, `net` codecs, `tools/scene_viewer`.

- **`unbound/modelling`** (`//unbound/modelling`, PLAN-modelling-firing-positions, 2026-09-28):
  the geometric facts of suits and weapons as integer mm data plus constexpr lookups; depends only
  on `//unbound/common` (`check_structural_deps.sh` assertion 8). Since PLAN-large-weapon-rail (`2b12a6a`) `:suit` has `suit/rail_claw.hpp` (`RailClawGeometry`, `railClaw`: the large arm's static claws around a `k_large` weapon's rail; includes `weapon/weapon_geometry.hpp`, whose `weaponRail`/`k_weapon_rail_half_section` replace the trigger box for `k_large`). Since PLAN-deep-plates (`a8c4ae0`) `:suit` also has `suit/armor.hpp` (`ArmorLayout` (rewritten by PLAN-plate-redesign-first-pass `80ed862`: scale mail, torso/pauldron/shin chevrons, helmet crest and optics, boots), `k_armor_layouts`, `armorLayout`, `detail::spanValid`: integer, static_asserted relations; the mesh side lives in `render/suit_mesh.hpp`: `buildChevron` (span, lip tone), `buildTubeShell`, `podKeepOuts`, `armorOvershoot`). `:frame_offset`
  (`frame_offset.hpp`: `FrameOffsetMm` (right, up, forward), `mirroredAcrossRight`); `:weapon`
  (`weapon/weapon_part.hpp`, `weapon/round_size.hpp` (drawn round sizes: `k_bullet_draw_radius`, `discDrawRadius`, `drawnRoundRadius`, moved from pose/render in PLAN-weapon-models; `isDiscLikeProjectile`, moved from `animation/weapon_parts.hpp` in PLAN-animation-split), `weapon/weapon_geometry.hpp`: `muzzleIndexForShot` (constexpr, moved from `physics/weapon_pose.hpp` in PLAN-animation-split), `weaponBoxHalfExtents` (bore-and-grip size inside the class maximum `weaponClassTarget`), `weaponBoreHalfExtents`, `weaponTriggerBox`, `chaingunRingRadius`, `weaponParts`,
  `k_weapon_part_max`, `chaingunBarrelCount` (per cluster), `crossbowLimbCount`,
  `weaponMuzzles`/`weaponMuzzleAnchor` (1–2 barrels per weapon, `forward` inset), grapple launcher extents, `k_chaingun_barrel_draw_radius`; PLAN-folding-weapons: impaler limbs are hinged half-limbs (`WeaponPart::folds`), `weaponFoldedHalfExtents` (the rest envelope: impaler limbs folded, melee `k_melee_folded_length` 200 mm), `weaponGripHalfExtents` (the impaler spine)); `:suit`
  (`suit/thruster.hpp`, `suit/suit_geometry.hpp`: `k_suit_geometries` — eye height, thrusters,
  utility-arm root and segments, the four firing positions (`FiringMount`: hand, left/right
  shoulder, throw, sidearm), carrier arms (`CarrierArms`, `derivedCarrierArms`; the rests were replaced by `derivedSwing`/`SuitGeometry::swing` and `derivedHandover` in PLAN-weapon-stow-and-equip; since PLAN-weapon-carrier-arms, `:suit → :weapon`) — `suitGeometry`, `suitThrusters`,
  `SteepStandoff`, `derivedSteepStandoff`, `derivedSteepStandoffs`, `SuitGeometry::steep`, `firingSteepStandoff` (PLAN-steep-aim-standoff `a6a594f`: the forward standoff of the hand and side-arm mounts at vertical aim), `suit/gripper.hpp` (PLAN-robot-grippers `da822bf`: `GripperKind`, `GripperGeometry`, `handGripper`, `clampGripper`; `utilityGripper`, `carrierGripper` in `suit_geometry.hpp`), `suit/hand.hpp` (PLAN-human-hands `0d89b5b`: `Digit`, `DigitGeometry`, `HandGeometry`, `buildHand`; `SuitGeometry::hand`, `suitHand`), `firingOffset`, `firingMount`, `derivedArmRoot`, `derivedThrowOffset`, `derivedArmSegmentLength`; since PLAN-skeleton-joint-tree (2026-09-30) `suit/body_proportions.hpp` (`BodyProportions`, `BodyLandmarks`, `bodyLandmarks`, `backpackHalfRightAt`, moved out of `body.hpp`) and `suit/skeleton.hpp` (`Bone`, `k_bone_count`, `boneParent`, `mirroredBone`, `Skeleton`, `buildSkeleton`: 17 bones, one rest joint each), `body.hpp` reads every joint from `buildSkeleton` and has `BodyPartBones`/`bodyPartBones`, `suit_geometry.hpp` has `SuitGeometry::skeleton` and `suitSkeleton(t)`; since PLAN-thruster-orbs (`f1f4cc6`) `suit/thruster_field.hpp` in `:suit` (`JetDirection`, `k_jet_directions`, `thrusterForbiddenMask`, `k_thruster_forbidden_cone`) and in `suit_geometry.hpp` `ThrusterLayout`/`ThrusterPlacement`, `derivedThrusters(layout)`, `thrusterBone`; since PLAN-anatomy-mesh (`e1c005d`) `:anatomy` (`suit/muscle.hpp` the muscle table, `suit/anatomy.hpp` `anatomyHost`, `muscleSolids`, `undersuitOutsideMm`, `helmetShellOutsideMm`, `helmetEnvelopeOutsideMm`); since PLAN-mannequin-skeleton (`6b21e70`) `:body_solid` (`suit/body_solid.hpp`: `bodyPartOutsideMm`, the one exact part solid with its lower-bound property; deps `:suit`, `:frame_offset`, `common:units`) and in `body.hpp` `buildCoreBody`, `drawnInflation`, `envelopePart`, `inflatedPart`, `buildEyeOrbs`; since PLAN-suit-body-model also `suit/body.hpp` —
  `BodyPart`/`BodyPartKind`, `BodyProportions`, `buildBody`, `bodyLandmarks` — and `suitBody`,
  `makeSuitGeometry`: thrusters, arm root, carrier roots and rests, throw point and utility-arm size are derived from the body proportions). Physics reads firing points from here; animation and
  render read thrusters, arm geometry, carrier arms, rests and parts. Animation stays in `//src/unbound/animation`.

### physics
`deployable.hpp` (`:types`, `DeployableState` data leaf; `DeployableKind`, mine constants and deployable ids are in `unbound/game/deployable.hpp` since PLAN-extract-4 incl. the mine's arming timer / armed-at / alert + `deployableSolid`), `flag_hit_volume.hpp` (`:sim`: `FlagHitVolume`, `sweptSphereFlagHit`, `nearestFlagPoint`, `flagPoleBaseOf`, `flagBlastVelocityDelta`, the blast push on a flag; includes `explosion.hpp`), `flag.hpp` (`:types`, `FlagState` + `initialFlags`, `flagTouches`, `flagIndexHeldBy`, `flagCarryVelocityCorrection`; the flag's definitions — `FlagPhase`, ids, geometry and rule constants, `flagThrowSpeed`, `armCanHandleFlag` — are in `unbound/game/flag.hpp` since PLAN-extract-4), `flag_standing_pose.hpp` (`:types`, `FlagPose`/`flagPoseAt`, the standing or lying flag pose; stays in physics because `flag_hit_volume.cpp` reads it; `heldFlagPose` moved to `animation/flag_pose.hpp` in PLAN-extract-5), `flag_step.hpp` (`:sim`, `advanceFlags`/`resolveFlagTouches`/`launchFlag`/`launchFlagProjectile`/`unearthPlantedFlags`; a free flag flies as a `k_flag_throw` projectile; called by `stepWorld` before the death prune),
`deployable_step.hpp` (`worldSolids`, `applyDeployableDamage`, `deployPlacement`, `placedDeployable`, `mineFromProjectile`, `stepMine`, `stepProtector`,
`stepDeployableShield`, `stepMarker`, `turnYawLimited`; implementation in `:sim`); `laser_ray.hpp` (`:sim`: `castLaserRay`, `LaserRayHit::solid`, `k_marker_laser_range_mm`, `k_marker_laser_solid_step_mm`, the one eye-ray cast the marker turret and the V laser share); `ballistic_aim.hpp` (`:sim`: `ballisticFlight`, `ballisticLaunchDirection`, `ballisticAimApplies`, `ballisticMark`, `ballisticLaunch`, `ballisticAimTarget`, the heavy's elevation solve onto the laser mark, called from `stepWorld`'s fire);
The deterministic simulation. `:types` headers: `ski_field.hpp` (PLAN-ski-and-attach-remodel `1fb45e5`; PLAN-ski-board-visuals `c720a28` adds `skiSurfaceWithin`, `skiLockMinHeight`, `skiLockBoardClearance`: `SkiSurface`, `skiSurface`, `isSkiLockFace`, `skiLayerAccel`, `stepSkiHeading`, `skiEdgeCap`, `applySkiEdge`, `skiLockLine`, `skiLockAssist`, `skiLockFaceNear`; `physics/attach_grip.hpp` and `ui/attach_support.hpp` are deleted), `wrist_laser.hpp` (PLAN-weapon-warmup `a77aeea`: `k_laser_warmup_ns`, `laserWanted`, `nextLaserWarmup`, and `largeCarrierCurrent`/`laserShown` moved here from `animation/human_arm_pose.hpp`, which includes it), `state.hpp` (`PlayerState`,
`PlayerInputState`), `world_state.hpp` (`WorldState`, `WorldInput`),
`physics_world.hpp` (`stepWorld` declaration; `step(prev, AgentInput, now, ...) -> AgentStep`),
`agent_input.hpp` (`PlayerControls` + `PlayerIntents`), `agent_action.hpp` (`AgentAction`,
`LaunchBasis`, verdicts, the 20-tick late window), `player_debug.hpp` (debug side channel),
`action_gate.hpp` (`:sim`: gate predicates, `spawnFromBasis`, `stepAuthored`,
`checkAuthoredActions`), `entity.hpp`, `suit.hpp`,
(`weapon_table.hpp`, `melee_table.hpp`, `slot.hpp` and `projectile_properties.hpp` moved to `//unbound/common:weapon` in PLAN-extract-1) `weapon_table.hpp` (the constexpr weapon catalogue with a `DamageProfile` per row, data leaf), `weapon_rating.hpp` (the size × profile dps rating: `targetDps`, `nominalDps`, `ratingApplies`; pure, `:types`),
`melee_table.hpp` (the melee spec, data leaf) and `loadout.hpp` (weapon positions 1–4 + melee + arm, `Loadout`, `capacityHolds` (reads `suit::describe(t).capacity`)/`weaponFitsLoadout`, `validateLoadout`, `sanitizeLoadout`, `defaultLoadout`; data +
(`loadout_stats` moved to `//unbound/game:loadout_stats` in PLAN-extract-4; `:types` is now header-only);
pure checks) under `weapon.hpp` (table reads), `unbound/common/weapon/projectile_type.hpp` (`weapon::ProjectileType`, the enum; `projectiles.hpp` its table), `projectile_properties.hpp` (constexpr physics/yield table per kind —
what `audio` and `render` read, so they stay on `:types`) / `projectile.hpp`
(algorithms, `:sim`; a projectile's only identity is its `weapon`: `projectileBody`,
`projectileBehavior`, `projectilePayload`, `contactRule`, `carryAttachedProjectiles`), `projectile_motion.hpp`
(`ProjectileMotion` incl. `k_attached`, data leaf; was `grenade.hpp`),
`explosion.hpp` (`Explosion` = position, `source_weapon`, time, damage; `explosionRadius`,
`explosionPushPercent`, `explosionPayload` read the table), `bot_name.hpp` (`botDisplayName`, the one bot-name table for server and clients, deps `unbound/common/suit/suit_type.hpp` only), `shock.hpp` (the shock payload's constants and `shockHitpoints`, deps `core` only), `impact_damage.hpp` (`:types`, header-only; since PLAN-unify-force-damage `1e63f1b` momentum-based: `k_impact_safe_speed`, `crashImpulse`, `impactHitpoints(mass, impulse)` for crashes; since PLAN-landing-and-dash-balance `k_landing_lethal_speed`, `landingKeptEnergyFraction`, `landingHitpoints` for surface landings; deps `core`), `look_rig.hpp` (PLAN-look-pitch `afcd8e3`, in `:types`: `lookPose`, `lookPointOffset`, `lookEyeOffset`, `lookHeadFrontMm`, `lookSteepStandoff` and the look constants; the head/body follow and the eye), `grapple_state.hpp` (`GrappleTargetKind`, `GrappleCastOutcome`, `GrappleMissKind`, data leaf), `grapple_step.hpp` (`:sim`, pure: `grappleMaxLength`, `tetherImpulse`, `updateGrappleBends`, `applyGrappleTethers` — the tether's spring/hard-stop impulses, wrapped around structures), `grapple.hpp` (`grappleCast`: the grappling hook's swept attachment cast with ground/miss outcomes, `:sim`), `events.hpp` (`WorldStepEvents`: damage with cause, `FlagDropKind` and `midair`, deaths, fire), `midair.hpp` (`:types`, header-only, PLAN-add-midair `06f50d1`: `HitDelivery`, `isAirborne`, `isMidairHit`),
`movement.hpp`, `movement_constraint.hpp` (clamped slice vs. free heading),
`surface_contact.hpp`, `volume_contact.hpp`, `collision.hpp`, `match_phase.hpp`,
`slot.hpp`, `constants.hpp` / `sim_constants.hpp` (tuning `k_` values),
`jet_ground_effect.hpp` (the jet ground-effect gain + its constants),
`weapon_pose.hpp` (the sim-read held pose from `modelling:suit` firing positions: `weaponFrameVec`, `firingMountForSlot`, `firingPoint`, `weaponAimForLook` (render-only: the own mouselook aim from the frame's look), `WeaponAim`/`weaponAim`/`weaponAimOf`/`effectiveAimTarget`/`roundDirection` (one aim model for sim and render), `firingWeaponPose` (the box's muzzle anchor on the firing point, pointing at the aim target; since PLAN-held-weapon-poses `firingPoint` turns every non-throw mount about the shoulder line (and since PLAN-steep-aim-standoff adds `firingSteepStandoff` scaled by the aim's vertical component squared for the hand and side-arm mounts) and `firingMountForSlot(suit, slot, weapons)` keys on `carrierClass` from `//unbound/game:loadout`), `heldWeaponPose`, `muzzlePoint` (per-shot barrel), `throwOrigin`, `grappleMuzzlePoint`, `meleeSwingDirection`/`meleeSwingNormal`; header-only; `weapon_shape.hpp` and `thruster_layout.hpp` were deleted in PLAN-modelling-firing-positions — geometry lives in `//unbound/modelling`, `slotSwitchProgress`/`idleWeaponPose` in pose, arm-throw timing in `unbound/game/arm.hpp`), (`arm_chain`, `arm_pose`, `grapple_pose` and `heldFlagPose` moved to `//src/unbound/animation` in PLAN-extract-5) `arm_chain.hpp` (formerly `:arm_chain`, deps `core` only: `ArmChainSpec`/`ArmPosture`, `solvePosture` FABRIK, `advancePosture`, `posturePath`; pure), `arm_pose.hpp` (the utility arm's three-segment pose on the chain from `PlayerState`, per-item suit-scaled keyframes, `armWeaponBoxPose` for the arm-slot weapon/launcher box; pure),
`suit.hpp` (the derived suit physics over `suit::describe`: `suitCapsule`, `thrustAccel`,
`groundFrictionCoeff`, `dashImpulse`, `dashOverchargeNs`, `eyeHeightMm`, and the typed shared
movement constants),
`tutorial_course.hpp` (`:tutorial_course`, deps `world`: the tutorial's phases,
zone-name constants, `resolveCourseMap` — every target, blocker and respawn anchor
comes from the map's `k_course` zones and linked spawn zones, no world coordinate
in code — blocker sets, per-phase loadouts/visibility, course constants).
Invariants: `stepWorld(WorldState, WorldInput, map) -> WorldState` is pure, fixed
point (int mm, mm/s), time is the affine `TickPoint` at 100 Hz. Suits are rows of
`//unbound/common:suit` (`suit::describe`); `step` reads `prev.suit_type`, no CRTP, no vtables. 13 test targets, `replay_test` pins determinism.

### sync
Thread hand-off and serialization. `snapshot_buffer.hpp` (generic, dep-free),
`latched_input_buffer.hpp` (render -> sim input, presses latch until consumed),
`state_history.hpp` (rollback ring), `serialization.hpp` (versioned
little-endian `WorldState`/input encode/decode, bounds- and range-checked),
`byte_delta.hpp` (schema-agnostic delta codec).

### net
Transport and wire protocol. `channel.hpp` (the one deliberate runtime
interface), `loopback_link.hpp` (deterministic lossy in-process link for tests),
`udp_channel.hpp`, `port_mapping.hpp` (UPnP IGD request/release, the one includer of `//third_party/miniupnpc`), `websocket_channel.hpp`, `peer.hpp`, `messages.hpp``udp_channel.hpp`, `websocket_channel.hpp`, `peer.hpp`, `messages.hpp`
(type-tagged datagrams: hello/welcome, snapshots full/lean, spawn, events, acks,
chat, stats, and since PLAN-client-actions `k_agent_loadouts`, `k_actions`, `k_action_verdicts`,
`k_game_events`), `game_events.hpp` (`:game_events`: the fire/attach/explosion/despawn events and
their map-generation-stamped codec, carried on each joiner's reliable stream),
`reliable_stream.hpp` (the one reliable channel; `reliable_events` is gone). Tests include `net_session_test` (server + client
through a real link) and per-transport session tests.

### replay
(Playback speed math shared with render lives in `//unbound/common:playback_speed`: `snappedPlaybackPercent`, `playbackPercentAtFraction`, `playbackFractionOfPercent`.) `src/unbound/replay` (R1 PLAN-replay-recording; deps common, physics, sync, net; `server -> replay:format` only; nothing in replay reaches server, client, app or render): `replay_format.hpp` (`:format`, data leaf: `Fidelity`, `Role`, `RecordKind` incl. the viewer rule, `Header`, `Record`, constants), `replay_codec.hpp` (`:codec`: `encodeHeader`/`encodeRecord`/`decodeReplay`, `scanReplay` (R5), `ChainDecoder` — the delta-chain rebuild R2 reads with), `stream_memory.hpp` + `recorder.hpp` (`:recorder`: message whitelists, convergent memory, the per-tick `Recorder`), `ring.hpp` (`:ring`), `summary.hpp` (`:summary`), `interpolate.hpp` + `reader.hpp` + `playback_clock.hpp` (`:playback`, R2: `interpolateWorld`, `ReplayReader` with `worldAt`/`convergentAt`/`oneShotsBetween`/`viewerAt`, `PlaybackClock`; rule `replay -> core`), `recording_session.hpp` (`:recording_session`: `Settings`, `Status`, `replayFileName`, `RecordingSession` — file lifecycle, map roll, flush, ring save, and the R6 live buffer `liveReader`/`liveHead`/`clearLive`; now depends on `:playback`), `replay_info_main.cpp` (`:replay_info` binary). App side: `app:replay_label`; `GameHost` gains the record feed (`setRecordFeed`, `takeRecordFeed`, `lastAppliedInput`, `mapGeneration`).

### server
`slice_wars.hpp` (`:slice_wars`, pure: the slice-wars map contract, front, zone owners, capturer, protector; deps core, physics:types, world) — read by `game_server` and both binaries' startup refusal.
The authoritative headless sim. `overtime.hpp` (`:overtime`, pure: `scoresTied`, `decidingFlagHeld`, `overtimeVerdict`, the CTF overtime rules GameServer applies; PLAN-ctf-overtime). `game_server.hpp` (`GameServer`: tick, inputs,
roster, stats, modes), `spawn_select.hpp` (`selectSpawn`, `spawnPickAllowed`;
pure, team-aware placement over spawn zones), `chat_commands.hpp` (`runChatCommand`/`handleChatOrCommand`/`resolvePlayer`: the private reply to `/map`, `/mode`, `/restart`, `/bot`, `/kick`, `/spec`, `/team` and the one chat entry), `server_command.hpp` (`:server_command`, data leaf: the `ServerCommand` variant, `PendingCommand`, `CommandPlayer`; deps world, common), `bot_roster.hpp` (`:bot_roster`: `BotEntry`, `seedBotRoster`, `rotatedBotSuit`, the bot caps), `game_host.hpp` (`GameHost`:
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
Also the crosshair-file helpers (`crosshairFileName`, `discoverCrosshairNames`,
`defaultCrosshairFileText`; `configs/<name>.crosshair.cfg` is not a domain).

### serve
The loopback HTTP config/launcher UI the binary serves (`config_server.hpp`). Owns the replays tab and `/replays`, `/replay_terrain`, `/replay_overview`, `/start replay` (R5; rule `serve -> replay`).
Round-trips the same text form as the config files; `/crosshairs*` and
`/crosshair_selectors` serve the crosshair files, validated through
`render:hud_layout` (the one `serve → render` edge, a parser leaf; allowed in
`scripts/dependency_rules.txt` since `a527e72`).

### dist (top level, not under `src/`)
Packaging only, no C++: `rules_pkg` `pkg_files`/`pkg_filegroup`/`pkg_zip`. `:data` (maps, default configs, README, the `unbound.portable` marker) builds everywhere and is checked by `:layout_test`; `:windows_bin` and `:unbound_windows_zip` are `target_compatible_with` Windows and take the DLL from `//third_party/sdl3:runtime_dll`. Depends on `app:main`, `//maps`, `//configs`; nothing depends on it.

### platform
The OS seam: `socket.hpp` (+ `socket_types.hpp` data leaf), `process.hpp`,
`paths.hpp` (`resolveRuntimePath`: exe dir, then cwd, then install prefix). One
implementation per OS chosen by a `select()` with no default arm: `*_posix.cpp`
and `*_windows.cpp` (Winsock / `CreateProcessW`, landed 2026-09-09, never
compiled on the Linux box). `windows_command_line.hpp` is a pure leaf built and
tested everywhere (the `CreateProcessW` argument quoter). `socket_types.hpp`
also carries the three call-site adapters `sendBuffer`/`recvBuffer`/`bufferLen`
that let `net`/`serve` spell `send`/`recv`/`setsockopt` once for both OSes.

### animation
`//src/unbound/animation` (PLAN-extract-5, 2026-09-27, as `//src/unbound/animation`; renamed by PLAN-animation-split 2026-09-30 `693a301`, all 28 target names unchanged, the old package shorthand is now `//src/unbound/animation:pose`): presentation poses that renderers draw and the
simulation never reads. `:sub_tick` (`sub_tick.hpp`, `subTickPoseState`: a `PlayerState` with its animation timers advanced by a sub-tick amount, used by `app:frame_scene` for `FrameScene::pose_ns`; PLAN-dev-time-scale). `:arm_chain` (`slerpUnit`, `ChainPosture`/`solveChain` bounded FABRIK with a two-bone finish,
`solveTwoBone` (exactly straight within `k_two_bone_full_reach_tolerance_mm` = 1e-6 mm of full reach since PLAN-human-proportions); PLAN-utility-arm-rig deleted the constrained FABRIK API), `:arm_rig` (`arm_rig.hpp`:
the utility arm's named keyframes, `armForward`/`blendArmJoints` FK, the hanging weapon arms
`hangingWeaponPose`/`weaponArmPose`/`firingGripParameter`; deps `:arm_chain`, `:body_frame`),
`:handover` (`handover_pose.hpp`: `swingKeyframe`/`SwingKey` (stow, hip, hand-over and hand-back keys), `returnsBesideOwnFlank`, `currentSlotNeedsHand`, `unequipSwingPose`, `blendWeaponPose`; `handoverWeaponPose` removed in PLAN-weapon-stow-and-equip), `:pose` (`flag_grip.hpp`: `flagGripPoint`; `arm_pose.hpp`: the utility arm's keyframed pose (`armPose`, `flagPullInGrip`, `heldPlaceablePose`; `grappleReadyWeight` and the launcher's hang-to-ready swing via `detail::grappleLauncherVias`, PLAN-weapon-readiness) and
`armWeaponBoxPose`; `flag_pose.hpp`: `heldFlagPose` and the held-flag lean and charge-pullback
constants; `grapple_pose.hpp`: `grappleRopeGeometry`), `:weapon` (PLAN-extract-6: `weapon_motion.hpp`,
the drawn weapon motion — `weaponPartPoses`, chaingun/crossbow spin, `idleWeaponPose`,
`blendWeaponPose`, `meleeSwingProgress`, `meleeBladePose` (extends from 200 mm over the first `k_melee_extend_fraction` of the swing), `meleeBladeReachPose` (the full-length sim-range blade the trail draws), `weaponOpenFraction` (impaler limbs: open in hand, folded at rest and through the reload), `weaponPartPoses(…, fold)`, `weaponBoxPoses`, `slotSwitchProgress`
(reads `slot_switch_duration`), `detail::bodyPoint`; `weapon_parts.hpp`, drawn-only sizes — disc
render radius; idle mounts, limb counts and arm segment sizes moved to `//unbound/modelling`),
`:thruster_mount` (`thruster_mount.hpp`, PLAN-compact-pods `0890a65`: `suitThrusterCandidate`, `thrusterMounts` (pans, bosses, struts, yokes, `host_kind`), `mountOutsideMm`, `connectorOutsideBallMm`, `yokePivotAxis`/`yokeOutsideMm`, `armSockets`, `integratedPackPart`, `chestBaseOutsideMm`) and `:thruster_layout_check` (`thruster_layout_check.hpp`: the 9 check poses and scenes, `thrusterFiredFlameHits`, `thrusterOrbGapMm`, `thrusterShoulderRestUpMm`, `coverageExempt`, `thrusterExcessTerms`, `thrusterLayoutKeys`; used by `tools/thruster_layout`). `thruster_firing.hpp` (own target `:thruster_firing` since PLAN-thruster-pods `6d37528`, rewritten by PLAN-thruster-orbs `f1f4cc6` (`thruster_firing.cpp`, deps core, common:suit/units, modelling:suit/frame_offset and `:thruster_clearance`): `thrusterFiring` (every orb that allows the exhaust fires, else a split into axis members; `ThrusterPodInput`, `ThrusterFire`, `thrusterPodAllows`), `thrusterJetDirection`, `thrusterForbidden`, `flameClearsOrb`, `flameObstaclePart`, `exhaustClearsBody`, `thrusterClearanceCell`/`thrusterClearanceCellRepresentative`, `buildThrusterClearance`, `thrusterFieldViolations`/`suitThrusterFieldViolations`, `k_thruster_idle_axis`, `thrusterFlameRadiusMm`; `render:suit_mesh` and `render:entity_effects` depend on it; housings and `thrusterAim` are gone). `:thruster_clearance` (`thruster_clearance.hpp`, header-only data leaf, deps modelling:suit: the 13-per-edge cube-face cell constants and `ThrusterClearance`, the per-pod clear bits; held per suit in `SuitMeshTable::clearance`). `:body_frame` (`body_frame.hpp`: `detail::bodyPoint`, the heading-frame placement every
pose uses), `:skeleton_frame` (`skeleton_frame.hpp`, PLAN-movable-rig `07ef98a`: `BoneFrame`, `SkeletonPose`, `bonePoint`, `restSkeletonPose` (moved from `skeleton_pose.hpp`), `boneDirection`, `restPointOn`; includes only `body_frame.hpp`) and `:body_motion` (`body_motion.hpp`: `BodyMotion` incl. `drop`, `torsoSkeletonPose` with the leg rule and the waist bend `k_waist_abdomen_share`, the direction helpers (moved from `skeleton_pose.hpp`)) and `:body_motion_drive` (`body_motion_drive.hpp`, PLAN-body-motion `37a7a34`: `bodyMotionTarget`, `approachBodyMotion`, `BodyMotionHold`, `crouchDrop`, since PLAN-stride-and-surface-lean `8931a30` also `walkDrop`, `walkLookScale` and the stride (`BodyMotion::stride_*`, the side-step leg rule in `torsoSkeletonPose`); promises A-E in its file comment; the 3D renderer resolves a per-agent hold at the start of `drawFrame` and prunes at its end (2D poses at zero motion since PLAN-2d-capsule-world); config `body_motion`, scene viewer `--body-motion`); earlier: chain `:body_frame <- :skeleton_frame <- :body_motion <- :arm_rig, :handover, :human_arm, :weapon, :pose, :carrier_arm, :skeleton, :body, :hand, :gripper`; every presentation pose takes a defaulted `BodyMotion` and follows the torso skeleton, each helper documents what is body-attached and what world-referenced; `detail::bodyPoint` remains only in `body_frame.hpp`, `skeleton_frame.hpp` and `flagPullInGrip`), `:gripper` (`gripper_pose.hpp`, PLAN-robot-grippers: `GripperGrip`, `GripperPose`, `gripperCurl`, `gripperPose`, `utilityGripperPose`, `carrierGripperPoses`; `CarrierArmPose::holding` in `carrier_arm_pose.hpp`; deps include `//unbound/game:loadout`; `render:entity_effects` and `render:backend_2d` depend on it, 2D draws only the utility gripper; since PLAN-large-weapon-rail `2b12a6a` also `railClawPose`, the static claws on a `k_large` weapon's rail; deps `//unbound/modelling:weapon`, `:frame_offset`), `:hand` (`hand_pose.hpp`, PLAN-human-hands: `HandPart`, `HandPose`, `HumanHandPoses`, `handPose`, `humanHandPoses`, the 14 hand boxes; `DigitCurl`/`digitCurl` live in `human_arm_pose.hpp`, which `:hand` includes; `render:entity_effects` depends on it (`render:backend_2d` no longer, PLAN-2d-capsule-world); `human_arm_pose.hpp` now has `HandGrip`, `palmCenter`, `gripPalmPoint`, the hand targets per hold and the laser box on the back of the left hand; the drawn `k_hand` sphere is `k_wrist_joint`) and `:body` (`body_pose.hpp`: `bodyPartPoses`, the drawn body in world space), PLAN-suit-body-model. `:skeleton` (`skeleton_pose.hpp`, PLAN-skeleton-joint-tree: `BoneFrame`, `SkeletonPose`, `bonePoint`, `restSkeletonPose`, `posedSkeleton`; deps `:body_frame`, `:human_arm`, modelling, `common:enum`; must not include `body_pose.hpp`); `:body` is built on it (`bodyPartPosesOn` places every part through its bone's frame; `bodyPartPoses` and `posedBodyPartPoses` are one call onto it; `:body` no longer depends on `:body_frame` or `:human_arm`). `:arm_ready` (`arm_ready_pose.hpp`, PLAN-arm-weapon-ready `697ffa3`: `armReadyEase`, `ArmReadyPose`, `armReadySolve`, `armReadyVia`, `armReadyPose` — the one ready/stow rule for every robot-carried gun and the grapple; `arm_pose`, `carrier_arm_pose` and `weapon_motion` call it). `:arm_layout` (`arm_layout.hpp`, PLAN-utility-arm-layout `26420d7`: the arm-layout model — `armGunSet`, `armLayoutState`/`armLayoutAim`, `suitArmLayout`, drawn and hang poses, `armFiringViolations`, `armHangViolations`, `idleTiltViolations`, `handMountViolations`, `armLayoutStows`; consistent with `armPose`/`carrierArmPoses`). `:rail_arm` (`rail_arm.hpp`, PLAN-weapon-arm-rails `80092c6`; since `26420d7` also `RailReach`, `railReachInterval`, `railReachSlide`, `railArmFireHint`, `railArmSolve`; `railRestSlide`/`railDrawnSlide` gone, `railClawAnchor`/`railSlideLimit` moved to `:arm_rig`: `railArmPose`/`RailArmPose`, the one two-segment arm rule for every robot arm on a rail (utility arm with an arm-slot gun or the grapple, the heavy's large arm): reach interval on the rail, soft reach band `k_rail_arm_soft_reach_band`, body-fixed elbow hint `k_rail_arm_outward_deg` 30; `railSlideLimit`, `railClawAnchor(box, rail, g)` (moved here from `:carrier_arm`), `railRestSlide`, `railDrawnSlide`; `:arm`, `:carrier_arm` and `:gripper` depend on it). `:carrier_arm` (`carrier_arm_pose.hpp`: `carrierArmPoses`, the robotic carrier pairs and large arm reaching each weapon's drawn box, hand-over and flat fold; `railClawAnchor` (in `:rail_arm` since `80092c6`; was here, not in `gripper_pose.hpp`, because `:gripper` depends on `:carrier_arm`; PLAN-large-weapon-rail), the large arm targets the rail's claw anchor for a `k_large` weapon; dep `//unbound/modelling:weapon`; PLAN-weapon-carrier-arms; deps `:arm_chain`, `:body_frame`, `:weapon`; `render:entity_effects → animation:carrier_arm`). PLAN-held-weapon-poses (2026-09-28): `:arm_chain` also has `solveTwoBone` (`TwoBonePosture`, two-segment IK); `:weapon_progress` (`weapon_progress.hpp`: `slotSwitchProgress` (the current slot's draw), `slotStowProgress` (the just-left slot's stow on the suit duration, PLAN-weapon-readiness), `meleeSwingProgress`, moved out of `weapon_motion.hpp`, which includes it); `:weapon_parts` (`weapon_parts.hpp` is its own target now); `:human_arm` (`human_arm_pose.hpp`: `triggerGripPoint`, `fistGripPoint` (the right wrist, one hand radius under the grip box; PLAN-weapon-models), `leftSteadyPoint`, `meleeHandPoint`, `humanArmPoses` — the posed human arms per carrier class; must not include `body_pose.hpp` or `weapon_motion.hpp`); `:body` also has `posedBodyPartPoses`. `:body_overlap` (`body_overlap.hpp`, PLAN-mannequin-skeleton: `partsAdjacent`, `bodySelfOverlaps`; deps `:body`, `:skeleton_frame`, `modelling:body_solid`). `:joint_angles` (`joint_angles.hpp`, PLAN-joint-limits: `jointAngles`, `limbJointsFrom`, `limbBend`, `lateralDirection`), `:joint_limits` (`joint_limits.hpp`: the limit table types and file format, `limbAllowed`, `withinJointLimits`, `clampToJointLimits`), `:joint_limit_build` (package-private: the generator library, `buildJointLimitTable`, envelope field), the tool `:joint_limit_gen` and genrules `:joint_limits_{light,medium,heavy}_gen` baking `<suit>.jlt` into the filegroup `:joint_limit_tables` (nothing reads them at runtime yet). Edges `:body`/`:weapon` → `:human_arm`, `:weapon`/`:pose` → `:weapon_parts`.
Depends on `physics:types`, `core`,
`//unbound/common`, `//unbound/game`, `//unbound/modelling`; `render:backend_2d`, `render:backend_3d` and
`render:entity_effects` and `render:melee_trail` depend on it (`render:disc_pose` reads the disc radius from `modelling:weapon` since PLAN-weapon-models; `render:backend_3d` no longer depends on `animation:weapon_parts` since PLAN-animation-split) (tools and `app:main` only through render). Physics must
never depend on animation.

### preview
`src/unbound/preview` (`:preview`, headless, pure, SDL-free; `grapple_aim.hpp` (`previewGrappleAim`: the exact cast a grapple release would make, PLAN-arm-aim-aids); deps physics (`:sim`, `:types`), world, core, common; nothing in render depends on it; PLAN-trajectory-preview): `trajectory.hpp` (`predictTrajectory`: one agent stepped through the real `step()` with fixed held controls, `inferHeldControls` for an agent whose input is unknown), `marker_laser.hpp` (`castMarkerLaser`: first agent capsule or solid along the eye ray). Read by `app:preview_overlays` and `tools/scene_viewer`. The drawn shapes (`TrajectoryTube`, `MarkerBeam`) live in `render:api`; `render:entity_effects -> render:api` is an allowed edge since this plan.

### render
`spectator_row.hpp` (`:spectator_row`, data leaf: `SpectatorStatus`, `SpectatorRow`), `spectator_hud_geometry.hpp` (`:spectator_hud_geometry`, pure: list/timeline/transport/dial rects, `spectatorHudHit`, `playerListCapacity`, `shownListRows`; rule `-> render:api`, D5); `view_state.hpp` now holds `PlaybackView` (R4). `camera_pose.hpp` (in `:api`: `CameraPose`, `Ray3d`, the camera pitch limits `k_camera_pitch_limit_rad`/`k_orbit_pitch_limit_rad` with `render::k_*_pitch_limit` aliases; the 3D backend's own fly camera `integrateFly` is gone, R3). One package, four layers (re-cut 2026-09-03; `render_api/` and `render3d/` no
longer exist):
- `:api` — the renderer-agnostic contract the session hands to any backend:
  `renderer_api.hpp` (abstract `Renderer`, `FrameScene`, `RenderColor`,
  `ViewMode`), `view_state.hpp`, `screenshot.hpp`. SDL-free. `:suit_model` (`suit_model.hpp`, leaf, no deps: `SuitModel` body|capsule|mesh (mesh since PLAN-suit-mesh-pipeline `8220c8c`; the 2D view always draws capsules, PLAN-2d-capsule-world) and its tokens; `:api`,
  `config`, `app` and `tools/scene_viewer:scene_script` name it). `:ended_round`
  (`ended_round.hpp`: the `EndedRound` leaf and `k_trail_history_retention_ns`,
  shared by `:api` and `:visuals` without either depending on the other). Backend selection
  (`--//src/unbound/render:backend=both|2d|3d`) is the `:backend` flag here,
  with `config_setting`s `:backend_2d_flag` / `:backend_3d_flag` / `:backend_both`.
- shared leaves (the `:common` umbrella target was removed 2026-09-29, `a7b60c4`) — what both backends share and `app` used to own: the tuning
  leaves `view_tuning.hpp`, `hud_overlay_tuning.hpp`, `entity_visual_tuning.hpp`,
  `suit_render.hpp`, `hud_common.hpp`, plus the mesh builders `terrain_mesh`,
  `region_wall_mesh`, `structure_mesh`, `spawn_zone_mesh`, `bounds_grid_mesh` +
  `bounds_grid_tuning` (the play-area boundary's faces/ring and its fade
  constants), `primitives`.
  `visuals.hpp` (`:visuals`, the one team/entity palette, `weaponColor`,
  `TrailEntry`, `beamMuzzleFromFlight`). `entity_shader_uniforms.hpp`
  (`:entity_shader_uniforms`, leaf, no deps: the one C++ mirror of
  `shaders/entity.vert`/`.frag` uniform blocks, incl. the glow lanes; since PLAN-suit-mesh-pipeline `8220c8c` `EntityFragUniforms` is 96 bytes with a four-tone palette and per-tone glow, `uniformColorFragUniforms` for one-colour draws). `entity_vertex.hpp` (`:entity_vertex`, leaf, no deps: `MeshTone`, `EntityVertex` (28 bytes, position, normal, tone index), `EntityMeshData`; the entity and spawn-zone passes push this layout). `surface_nets.hpp` (`:surface_nets`, pure, deps `:entity_vertex` only, PLAN-thruster-housings `e38e08b`: `SurfaceNetsGrid`, `buildSurfaceNets`, a deterministic surface-nets mesher of a signed-distance function; `:loft_mesh` (`loft_mesh.hpp`, PLAN-compact-pods `0890a65`: `LoftRing`, `buildLoft`, `buildFacetedLoft`, moved out of `suit_mesh.hpp`) and `:mount_mesh` (`mount_mesh.hpp`: `buildPanMesh`, `buildTubeMesh`, `buildYokeMesh` (loft), `buildArmSocketMesh`; the thruster mounts drawn by `buildSuitMeshes` and `entity_effects` `thrusterYokeDraws`); `:suit_mesh` depends on it). PLAN-suit-shading `b77a209`: `EntityFragUniforms` is 144 bytes (adds `light`, `tone_specular`, `view`), `EntityLighting` with `k_flat_entity_lighting` / `k_suit_lighting` and `setFragLighting` in `entity_shader_uniforms.hpp`; `entity_lighting.hpp` (`:entity_lighting`, pure, deps `:entity_shader_uniforms`: `entityLitColor`, the C++ statement of the shader's lighting); `contact_shadow.hpp` (`:contact_shadow`, pure, deps common, core, physics, world: `ContactShadow`, `contactShadow`, the patch under a mesh suit from a ground march); `EntityRenderer::setLighting` (each draw records its lighting, `begin()` resets to flat); the 3D backend brackets suit-owned draws with suit lighting in mesh mode only. `arm_mesh.hpp` (`:arm_mesh`, PLAN-utility-arm-mesh `74e7ef0`, pure: `buildArmSegmentMesh`, `buildArmBallMesh`, `buildChamferedBoxMesh`, `armSegmentDrawnLengthsMm`, `armMeshSet`; deps animation, common, modelling, `:entity_vertex`, `:suit_mesh`; `:entity_effects` (`armMeshDraws`, `SuitMeshTable::arm`) and `:backend_3d` depend on it). `anatomy_mesh.hpp` (`:anatomy_mesh`, PLAN-anatomy-mesh: `undersuitCellMm` (host-only, D22), `buildUndersuitPartMesh`, `buildHelmetShellMesh`, `buildHandPartMesh`; deps animation, common, modelling:anatomy, `:entity_vertex`, `:mannequin_mesh`, `:surface_nets`; `:suit_mesh` and `:backend_3d` depend on it). `mannequin_mesh.hpp` (`:mannequin_mesh`, PLAN-mannequin-skeleton, pure: `mannequinCellMm`, the body model's part meshes as surface nets of `bodyPartOutsideMm`; deps `:entity_vertex`, `:surface_nets`, `modelling:body_solid`, `modelling:suit`). `suit_mesh.hpp` (`:suit_mesh`, pure, deps `:entity_vertex`, `:surface_nets`, `common`, `modelling`; since PLAN-thruster-housings `e38e08b` `buildThrusterHousing`/`k_housing_cell_mm` (replaces `buildThrusterSockets`), `podKeepOuts` (ball radius) and `podScaleKeepOuts`, `k_tube_keep_out_strips`: `LoftRing`/`buildLoft`, `FacetedFace`/`buildFacetedSolid`, `buildSuitMeshes` (one undersuit mesh per body part, 26 per suit, in the bone's frame); since PLAN-deep-plates `a8c4ae0` also `buildFacetedLoft`, `buildPlateBand`, `buildChevron`, `buildNozzle`/`nozzleOutlet`, `suitNozzle`, `appendMesh`, and `buildSuitMeshes` adds the armour (edge `render:entity_effects -> render:suit_mesh` for the nozzle outlets); the 3D backend keeps them in `entity_effects.hpp`'s `SuitMeshTable` and draws them with `EntityRenderer::addRigidMesh`/`addTranslucentRigidMesh`; `BodyPartPose` and `DebrisPiece` carry the bone frame). PLAN-add-glow: `:glow_tuning` (leaf: `GlowLevel`, bloom and per-element level constants), `:glow` (pure: `glowPeak`, `glowForAlpha`, `glowStrength`, `bloomMipChain`), `:bloom_renderer` (GPU: `BloomRenderer`, `k_scene_color_format`; the fullscreen vertex and bloom downsample/upsample/composite shader targets), used by `:gpu_context`. `primitives` has `buildBoxMesh` and `buildSphericalCapMesh`; `ski_dish.hpp` (`:ski_dish`, pure: `skiDishPose`/`skiDishSliceProfile`, the ski dish under a skiing agent for both backends, lifted out of the terrain; `SkiDishHold`/`resolveSkiDish`/`pruneSkiDishHold`, the per-agent hold-and-fade memory each backend owns; deps common, core, physics, world, `:ski_dish_tuning`) and `ski_dish_tuning.hpp` (`:ski_dish_tuning`, leaf: the `k_ski_dish_*` constants, read by `entity_renderer` without a physics edge), PLAN-ego-view-polish; `entity_renderer` has
  `addOrientedBox` (either handedness); `entity_effects::addWeaponBoxes` takes
  the colour as a function pointer (no `entity_effects -> visuals` edge).
- `:backend_2d` — `renderer.hpp`/`renderer.cpp` (SDL_Renderer slice view).
  `hud.hpp` (`:hud`, ImGui HUD drawing) is shared by both backends;
  `minimap_layout.hpp` (`:minimap_layout`, pure: overview view fit,
  world→element mapping, symbol scale);
  `skybox_renderer.hpp` (`:skybox_renderer`, the baked cubemap as the 3D
  background; `buildFaceUploadBuffer` pure);
  `melee_trail.hpp` (`:melee_trail`, pure: the swing's fading slab trail
  from `PlayerState`); `disc_pose.hpp` (`:disc_pose`, pure: the flat-cylinder pose of a disc-like projectile) and `bolt_pose.hpp` (same target: the cylinder-along-velocity pose of a bolt); `overcharge_visual.hpp` (`:overcharge_visual`, pure: `k_overcharge_color` (= `k_shock_hue`) and `overchargeBlinkOn(bool overcharged, TickPoint now)`, PLAN-overcharge-visuals; on `:visuals`, core and `//unbound/common` only since PLAN-move-projectile-palette-narrow-overcharge) and `hurt_ring.hpp` (`:hurt_ring`, pure: the hurt ring's fade, radii, radial falloff, arc angle and weight from values (`hurtRingAlpha(last_damage, alive, now)`, `overchargeRingAlpha(overcharged, alive)`), PLAN-hurt-ring; core only); `debris.hpp` (`:debris`, PLAN-death-debris `6b5e2a3`: `DebrisPiece`, `DebrisSuit`, `spawnDebris`, `stepDebris` (against the static map, rests only after a mostly downward hit), `debrisAlpha`, `DebrisField`, `updateDebrisField`, `clearDebrisField`; no SDL runtime, `SDL_FColor` via `bodyPartTone`; the 3D backend keeps a field (`render:entity_effects` `addDebris`; 2D draws none since PLAN-2d-capsule-world); config `death_debris`, scene viewer `--death-debris`); `shield_flash.hpp` (`:shield_flash`, pure, `core` and `physics:types`: `shieldFlashAlpha`, the fade of a suit's shield shell after a block, PLAN-night9); `hover_mine_pose.hpp` (`:hover_mine_pose`, pure, no deps: the two disc angles of a hover mine from time and id, PLAN-night6); `weapon_pips.hpp` (`:weapon_pips`, pure, `physics:types` only: `weaponRowPipFills`, one fill per round for a weapon row, PLAN-night4); `hud_bar_values.hpp` (`:hud_bar_values`, since PLAN-weapon-readiness `weaponRowReadiness`/`armRowReadiness` for the grey not-ready overlay (colour `k_not_ready_overlay_color` in `hud_overlay_tuning.hpp`), pure: bar fractions and labels
  from `PlayerState`, depends on `:hud_layout` and `physics:types`);
  `score_clock.hpp` (`:score_clock`, pure: `scoreClockText`, `scorePhaseText`, the score
  element's phase text incl. `overtime m:ss`; read by `:hud`, PLAN-ctf-overtime);
  `hud_layout.hpp` (`:hud_layout`, pure: the HUD element grammar, parse/
  serialize, `resolveHudRect`, `defaultHudLines`, and since `a527e72` the
  crosshair file: `parseCrosshairFile`, `CrosshairSet`, `isCrosshairSelector`,
  `crosshairCandidates`, `resolveCrosshairGroup`, `defaultCrosshairLines`; no
  ImGui, deps `:hud_row_geometry` and `physics:types` for the weapon/projectile
  tokens) feeds `HudState::layout`/`HudState::crosshair` and is read by `:hud`,
  `:api`, `app`, `config` seeding and `serve` (crosshair validation);
  `keycaps.hpp` (`:keycaps`, the `keymap` HUD element: `Keycap`, `keymapCaps`,
  `keymapGrid`, `resolveKeySet`, `drawKeycaps`; `Keycap::group` and
  `group_gap_px` split the free-heading cluster into three groups);
  `compass_layout.hpp` (`:compass_layout`, deps `core` only: `compassMarks`,
  the pure layout of the `compass` HUD element — heading ticks and flag
  targets on a FOV-wide bar; read by `:hud`).
- `:backend_3d` — `renderer3d_impl.cpp`, `camera3d.hpp` (its header comment is
  the canonical 3D convention: SDL_GPU NDC is y-up on every backend),
  `camera_arm.hpp`, `view_cameras.hpp`, `entity_effects.hpp`,
  `hud_overlays_3d.hpp`, `entity_renderer`, `terrain_renderer`,
  `structure_renderer` (one indexed draw per run of equal style, `structure.vert`/`structure.frag`: world x/y grid + crease outline from `structure_mesh`'s `StructureVertex` edge distances and `StructureBatch`es), `spawn_zone_renderer`, `bounds_grid_renderer` (the
  boundary grid pass, `bounds_grid.frag`), `star_renderer`,
  `heightfield_pick.hpp`, `gpu_context.hpp` (`:gpu_context`), shaders under
  `render/shaders/` (GLSL source plus the checked-in `.spv`; regenerate with
  `tools/shaders/recompile.sh`) embedded via `tools/shaders/shader.bzl`.
Rules: `render:*` never depends on `app`; the two backends never depend on each
other (shared data goes to `:visuals` or `:common`). Render code stays untyped
(no mp-units); it crosses through `core/units.hpp` / `core/vec3.hpp` helpers
(`toRenderVec3i` lives there).

### world (additions 2026-09-30)
`play_bounds.hpp` + `play_bounds.cpp` (in `:world`, PLAN-drop-map: rectangle or circle play areas, `clampToBounds`, `clampToBoundsWholeMm`, `boundsLineCrossings`); `structure_primitive.hpp` gains `k_frustum`/`k_sphere`. Maps: `maps/drop_source/` with `gen_drop.py` (genrule) bake `drop.fpsmap`.

### ui
`death_zoom.hpp` (`:death_zoom`, PLAN-spawn-loop-and-death-camera: `deathZoomStartPose`, `deathZoomPose`, the 4 s glide to the top view), `spawn_screen_exit.hpp` (`:spawn_screen_exit`: `spawnScreenExit`, `spawnExitRefusedPrompt`, `spawnZoneBlinkOn`; deps `join_flow`, `join_prompt`, `core`, `render:api`); `spawn_marker` gains `spawnDragArrow` (drawn by `render:hud_common` `drawSpawnDragArrow` in both backends); `join_flow` lost `respawnKeyReopen`/`forfeitBody`.
`spectator_rows.hpp` (`:spectator_rows`, R4: `buildSpectatorRows`, `weaponBadge`). `follow_announcement.hpp` (`:follow_announcement`, header-only, PLAN-respawn-flow: `FollowAnnouncement`, `nextFollowAnnouncement`, `followAnnouncementAlpha`; `app` depends on it, render only sees `FollowAnnouncementView`). `spectator_camera.hpp` (`:spectator_camera`, pure, SDL-free, R3 PLAN-spectator-cameras: `FreeFly`, `FlyTo`, `SpectatorCamera` mode machine, `nextInTeam`, `pickAgentAlongRay`, `topViewPose`; pitch limits from `render/camera_pose.hpp`). Pure, tested leaves that shape what the shell shows, split out of `app`
2026-09-03 (namespace `unbound::ui`): `join_flow`, `join_prompt`, `duel_spawn`,
`spectate`, `scoreboard_layout`, `funnel_dialog_layout`,
`spawn_marker`, `projectile_tracer`, `bodiless_kind`, `session_derivations` (`scoreRowsFrom`, `chatOverlayLinesFrom`, `eventLogFrom`, `announcementsFrom` over the `render/session_types.hpp` data), `event_log` (`eventLogLineFor`: the kill/grab/connect feed lines as coloured `TextSegment`s; depends on `render:speed_unit`), `flag_announcement`
(the ctf feed lines: `flagAnnouncementFor`, `announcementAlpha`; `AnnouncementTone`
lives in `render/view_state.hpp` because `render:hud` may not depend on `ui`),
`flag_highlight` (`flagHighlights`: which off-stand flags and stands get a
CAPTURE/RETURN marker; `physics:types` only), `tutorial_view` (the
tutorial checklist/gates/key-name substitution, popups, `tutorialNameFromInput`;
dependency-free). Depends on `render:api`
(and, for now, `render:camera3d` — see the leftovers above), never on `app`.

### audio
Since PLAN-sound-design-pass (`e6c51b4`): `sound_types.hpp` (data: `SoundKind`, `SoundEvent`, `ListenerPose`, `LoopKind`, `LoopSource`, `TapeState`, `SoundScene`), `sound_queue.hpp` (`SoundQueue`, latest-wins `SoundSceneQueue`), `spatial.hpp` (placement, Doppler, fly-by gain, extrapolation, `tapeSpeed`), `synth.hpp` (`SynthRecipe`, `renderRecipe`, `SvfFilter`), `sound_cues.hpp` (`cueRecipe`, voice classes), `voice_budget.hpp` (`admitOneShot`, `loopCap`, `selectLoops`), `voice.hpp` (`OneShotVoice`, `LoopVoice`), `sound_mixer.hpp` (`SoundMixer`: epochs, tape, loop grace and caps), `sound_player.hpp` (the SDL audio thread); all SDL-free except the player; `sound.hpp` deleted; no `audio -> physics` edge. The session-side feed is `app/sound_feed.hpp` (`collectSoundScene`, `authoritativeEventSounds`, `liveNetEventSounds`, `bounceSoundEvents`, hurt/hit cues, `chaingunSpinLevels`). Reads projectile yield data from
`unbound/common/weapon/projectile_properties.hpp` (`//unbound/common:weapon`; since PLAN-extract-1).

### input
`input_sampler.hpp`: SDL key capture to `ActionLevels` (`sampleActions`, target
`:input`, SDL). `keymap.hpp` (target `:keymap`, deps `core` + `physics:types`
only — no SDL, no config): `KeyMapper` turns action levels plus an `EgoContext`
into the command fields of `PlayerInputState` (`jet_held`, `thrust_z`,
`jump_pressed`, `ski_held`, `attach_held`, `dash_pressed`, `fire_pressed`,
weapon selection); edges, the dash double-tap window and attach hold/toggle
live here, never in `step()`. `app/frame_scene.hpp` (`:frame_scene`) builds the
world-facing `FrameScene` for both main.cpp and `tools/scene_viewer`. `app/host_port_mapping.hpp` (`:host_port_mapping`, deps `net:port_mapping`: `HostPortMapping`, the RAII thread that maps, renews and releases the host's UDP port; built in `session.cpp`'s two host paths). `app/connect_progress.hpp` (`:connect_progress`, pure leaf, no deps: `ConnectProgress` and `connectHintLines`, the joining handshake's state and the text the connecting box shows; carried in `SessionView::connect`). `app/session_view.hpp` (inside `:session`: `SessionView`, the one struct the session threads publish per tick, and `SessionViewBuilder`; its data types live in `render/session_types.hpp`), `app/hud_state.hpp` (`hudStateInputFrom(view, ShellHudInputs)`), `app/tutorial_shell.hpp` (`TutorialShell`: the shell half of the tutorial as one-shot actions), `app/mine_sound_edges.hpp` (`MineSoundEdges`: arm/alert beep cues from successive deployable lists). `app/ego_context.hpp` (`:ego_context`, deps
`:session`, `core`, `input:keymap`) builds the `EgoContext` from the local
player view.

### app
The shell. `session.hpp` (the three per-role thread mains: local / host /
joining client, `LocalPlayerView`, `publishWorld`), `session_feed.hpp` (inside `:session`, not its own target (cycle): the view helpers shared with the replay thread, `StreamViewState`, `applyViewMessage`), `replay_thread.hpp` (`:replay_thread`: the fourth thread main `runReplayThread`), `loadout_notice.hpp` (`:loadout_notice`, header-only, no deps: the Keypad pick notice text and fade), `killcam.hpp` (`:killcam`, pure, R7: `classifyKillCamInput`, `requestsSpawnRelease`, `killCamLabel`, `spawnButtonText`, `spawnButtonRect`; since PLAN-spawn-loop-and-death-camera `killCamLead`, `localDeathCause`, `killCamViewer`, `deathZoomFollows`, `deathPromptTimerText`, `deathPromptVisible`; `startsKillCam` gone), `death_cause.hpp` (`:death_cause`, data leaf: `DeathCause` killed/crater/suicide), `local_death.hpp` (`:local_death`: `LocalDeathView`, `LocalDeathTracker`, `PendingKillCam`, `pendingKillCamFor` — the session threads' per-cause kill-cam rules), `playback_command.hpp` (`:playback_command`, data leaf: `PlaybackCommandKind`, `PlaybackCommand`; R6), `session_feed.hpp` also holds `SpoolPublisher`, `SpoolState`, `nextSpoolState` (R6 live spooling), `follow_camera_pose.hpp` (`:follow_camera_pose`: `followCameraPose`, `maxTerrainHeightMm` — the renderer's follow camera recomputed for glide destinations; links `render:view_cameras`, so the `main` BUILD rule "never a concrete renderer's internals" is bent through this leaf), `main.cpp` (minimal
orchestration by intent), `cli_args.hpp` (dependency-free argv parsing shared by
both binaries), `launch.hpp` (child-process spawner for the panel), `time_scale.hpp` (`:time_scale`, header-only pure leaf: `TimeScale`, its commands, wall period and label; PLAN-dev-time-scale),
`ego_context.hpp`, `loadout_config` (config ↔ `Loadout` bridge), `hold_or_toggle.hpp` (`:hold_or_toggle`, no deps: a shell key that is held or toggled), `view_cycle.hpp` (`:view_cycle`, header-only, no deps: `nextMouselookView`/`launchThirdPort`, the Z cycle over first person and the three third-person ports; PLAN-ego-view-polish), `ballistic_tilt.hpp` (`:ballistic_tilt`: `ballisticTilts`, `BallisticTiltCache` (one solve per agent per tick, reuse tolerances), `drawnBallisticLaunch`, `crosshairOwner`, `crosshairLaunchElevation` — the drawn large-weapon tilt and the crosshair height; deps physics `:sim`, render:api), `preview_overlays.hpp` (`:preview_overlays`: `smallLaserPreviewOn`, `buildPreviewOverlays`, `PreviewOverlayCache`, `previewWorld` — the one place that decides what the trajectory tube and marker laser show, incl. other agents' `agent_beams` and `anyLaserShown`; deps preview, physics, animation:human_arm, render:api),
`loadout_screen_row`, `loadout_panel_model` (pure right-column lines from `unbound/game/loadout_stats.hpp`), `loadout_screen` (the two-column ImGui modal), and the
small pure leaves that are shell-only: `sim_input_gate`, `mouselook_pitch`, `mouse_mode` (`wantsRelativeMouse`: who owns the mouse this frame),
`mouse_sensitivity`, `view_policy` (pure no-slice rules: `forcesMouselook`, `sliceToggleAllowed`, `sliceViewAllowedByClamp`; also linked by `:server_main`), `window_mode_apply` (`applyWindowMode`: SDL window to borderless / fullscreen / windowed, PLAN-night3-fullscreen; its token leaf is `config/window_mode.hpp`, `:window_mode`, no deps), `config_menu`, `binding_capture` (SDL event → binding name, shared by the settings menu and the tutorial walkthrough), `key_picker` (the walkthrough's step table and stage machine), `player_config` (name → config slug, uniquing, six-domain install), `screenshot_writer`, `round_ledger` (`RoundLedger`: rounds that ended, muzzle to end, for trail drawing; fed by every thread main through `SessionViewBuilder::observeRounds`); `hud_state` (`buildHudState`,
the HUD builder both `main.cpp` and the scene viewer use). The tutorial lives
in `app:tutorial`: `tutorial_channels.hpp` (the director's virtual seam and the
main↔physics channels), `tutorial_director` (phase machine on the physics
thread), `tutorial_input.hpp` (per-phase action gating), `tutorial_boss.hpp`
(the scripted boss's input). `app:shell_panels` draws the WELCOME name dialog and
the tutorial popups and depends on `app:tutorial_shell` (which pulls in
`app:session`, also reaching `tools/scene_viewer`). `maps/tutorial_source/tutorial.json`
is edited in the map editor; `gen_tutorial.py` is gone (2026-09-22). The presentation
leaves moved to `ui/` and the tuning leaves to `render` on 2026-09-03 (the `render:common`, `common:common` and `game:game` umbrella targets were removed 2026-09-29, `a7b60c4`);
`app` exports no tuning leaf any more. Binaries: `//src/unbound/app:main`
(client; selects the backends by the `render:backend_*` labels) and
`:server_main` (dedicated server, links no SDL).

### testing
Test-only support: `quantity_matchers.hpp` (`EXPECT_QUANTITY_EQ/NEAR`),
`map_fixtures.hpp` (small in-C++ map builders, one volume property each),
`net_test_util.hpp` (flat map, agent and input factories, world signature).

### tests/render_sim
Render helpers checked against a real `stepWorld` (integration tests that would otherwise
make a `render` test reach `physics:sim`, which `check_structural_deps.sh` assertion 5
forbids): `beam_segment_step_world_test`.

### tests/stress
`stress_client`, `stress_harness`, `stress_test`: many scripted clients against a
`GameHost` over UDP (`maps/cave_stress`), writes `stress_report.csv`.

## Data outside `src/`

- `maps/`: fifteen maps (`cave`, `cave_stress`, `rolling_hills_1600x1600`,
  `testbed`; T2 `katabatic_t2`, `riverdance_t2`, `dangerous_crossing_t2`,
  `raindance_t2`; T1 `raindance_t1`, `dangerous_crossing_t1`; T:A
  `katabatic_ta`, `raindance_ta`, `dangerous_crossing_ta`, `arx_novena_ta`,
  `drydock_ta`);
  `maps/tools/ter_to_source.py` converts Tribes 2 `.mis`/`.ter` or the
  heightmap pack in the gitignored `maps/classic_import/` drop folder into a
  `<name>_source/`. `maps/tools/map_pack.py` packs a `_source/` directory into a
  portable `<name>.unbmap` zip and back (`check` validates one); `maps/tools/editor/`
  is the dependency-free browser map editor that opens and saves those bundles
  (`index.html` from `file://`; `png.js`, `zip.js`, `model.js`, `brushes.js`,
  `geometry.js`, `views.js`, `editor.js`, `server.js`, no build step, outside the
  Bazel graph). `./run_map_editor` (repo root) runs `maps/tools/map_editor_server.py`,
  a stdlib HTTP server on 127.0.0.1 that lists every `maps/*_source/`, packs and
  unpacks bundles in place and runs the map's Bazel bake (`map_editor_server_test`
  is a `py_test`; `map_editor_server.py → map_pack.py`, Linux-side only).
  Sources are checked in, `.fpsmap` files are build products
  (`bazel build //...` to run the game).
- `configs/`: `default.*.cfg` are shared (filegroup `//configs:default_cfgs`,
  pinned complete by `config/default_config_files_test`); other names are
  personal and gitignored.
- `csvs/`: the game-design source of truth (human-owned).
- `tools/arm_layout/` (PLAN-utility-arm-layout `26420d7`): `layout_search.hpp` (`searchArmLayout`, deterministic from the frozen anchors (the rows were its output on the pre-PLAN-body-proportions body) `k_right_shoulder_anchors`, `k_reference_backpack_top_half_right`, `k_firing_window_mm`; `firingScore`, `hangScore`) and the `search` binary that produces the utility-arm rows.
- `tools/thruster_layout/` (PLAN-thruster-layout `7d3eb97`): `layout_search.hpp` (`searchThrusterLayout`, `layoutScore`, `layoutViolationCount`, `firstPassThrusterLayout`, `packFollowingInnerMains`) and the `search` binary that finds orb rows with a strictly clear field; deps animation, common, modelling, render:entity_visual_tuning (tools sit above every module).
- `tools/scene_viewer/`: the agents' eye — `scene_viewer` (`testonly`
  cc_binary) boots the 3D renderer on a scripted scene and writes screenshots;
  `scene_script.hpp` (pure: CLI → `SceneScript`, N-agent grammar `--agent`,
  `<i>:` action prefix, `aim_at:<i>`, `--spawn-xy`, `--trace`, `--until`,
  `--verify-determinism`; `inputForTick(script, agent, tick)`);
  `scene_runner.hpp/.cpp` (`:scene_runner`, `testonly`, no SDL/GPU: builds
  the map and world from a `SceneScript`, `sceneInputsForTick`, `stepScene`,
  `appendTrace`, `firstDivergingTick`) shared by `scene_viewer` and the
  sandbox-runnable `scene_trace` cc_binary (since `c720a28` its agent line also carries `skiing`, `ski_locked`, `ski_lock_assisting`, `ski_preparing` and `ski_axis`), which writes the plain-text
  integer-only state trace (format documented in STATUS "Scene trajectories").
  `scene_viewer` depends on
  `app` (`frame_scene`, `session`, `screenshot_writer`), `render:backend_3d`,
  `render:api`, `render:view_tuning`, `render:hud_common`,
  `render:hud_layout`, `render:speed_unit`, `render:visuals`, `ui`,
  `overview`, `physics`, `world`, `core`, `config`, `platform`, `testing`;
  never `net`/`serve`.
- `tools/`: `format_and_tidy.sh` (pre-commit), `gen_compile_commands.py`,
  `shaders/` (GLSL to SPIR-V embedding), `toolchain/` (compiler selection,
  Windows notes). `scripts/`: `dependency-graph.sh` (package graph to SVG),
  `usage_gauge.py` (advisory token spend).

Edge note (PLAN-ski-board-visuals `c720a28`): `render:ski_dish -> animation` (the board lift is capped by `maxSkiFootLift` from `animation:body_motion_drive`), listed in `scripts/dependency_rules.txt`.
