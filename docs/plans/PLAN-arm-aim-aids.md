# PLAN-arm-aim-aids: grapple aim help and the marker turret

Status: ready
High pair: yes (a new deployable in the deterministic sim, a wire bump, and every ArmItem/DeployableKind switch)
Backlog source: docs/backlog/misc-smaller-improvements.md, items "add marker turret (deployable with laser, marking the closest enemy and thus providing prediction for all teammates), range 100m, one target at a time, physical tower limits apply for turning, line of sight must be given." and "add aiming help for grapple: while charging, draw a transparent orb around the player with the grapple's range, indicate hit position with little grapple-colored orb which accounts for ego speed and grapple drop"
Concept sources:
- csvs/unbound - numbers - weapons.csv rows ",deployables,…", ",makerturret  ,\"(needs at least 3 gren slots) marks opponent in LoS within X[m]\"", ",protectorturret,\" (needs at least 5 gren slots) …\""
- csvs/unbound - weapons - public summary.csv rows ",deployables,\"alternative to grenades, one takes all greande slots\"" and ",,(marker),\"has target laser, marks enemies (one at a time) within certain range\"", ",grappling hook,\"as many shots as grenade slots, only clamps to 'hard' materials (this includes players and flags), cord can be cut by damage\""
- csvs/unbound - gunplay.csv row ",idea,\"marking enemies helps your team in positioning, focus fire etc. …\""
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Two aim aids built on the trajectory-preview machinery (`preview/`, `app:preview_overlays`):

- **Grapple aim.** While the grapple is charging, the player sees the grapple's reach as a faint shell and the exact point the hook would grab.
- **Marker turret.** A new deployable arm item. It locks a laser onto the closest visible enemy within 100 m and shows that enemy's predicted path to the whole team: the gunplay CSV's "marking enemies helps your team in positioning, focus fire", handed to a placed object.

## Scope

- In:
  1. **Grapple aim help (local only, 3D).**
     - Shown while `ego.arm.item == k_grapple` and `ego.arm.charge_ns > 0`.
     - A translucent grapple-coloured shell of radius `Grapple::range` around the cast origin.
     - An orb at the hit point of the exact cast a release would make this tick. It is grapple-coloured on `k_attached`, translucent grey on `k_ground` ("won't hold"), and absent on `k_miss`.
     - Developer 2026-09-28: the cast is an instant straight hitscan today, so the orb shows the real `grappleCast` result. If the grapple ever gets flight time or drop, the preview follows because it calls the same cast.
  2. **Marker turret.**
     - `WeaponType::k_marker`, `ArmItem::k_marker_turret`, `DeployableKind::k_marker_turret`.
     - Placed by the arm like the protector.
     - Each tick it picks the closest hostile agent within 100 m in line of sight and turns toward it under the protector's yaw limits. It *marks* whichever hostile agent its beam actually hits.
     - The mark is on the wire.
     - Every client draws every live marker's beam.
     - Clients on the turret's team (the owner in a teamless mode) also see the marked enemy's predicted path tube. It is always on; no key.
  3. **Deployables cost grenade slots per unit** (developer 2026-09-28).
     - Marker: 2 slots each, so light/medium/heavy carry 1/2/2. Each refill takes 20 s. 100 hitpoints, 500 shield.
     - The protector moves to the same rule: 5 slots each, so heavy 1, others 0 (unchanged in effect).
     - A placed marker keeps its pouch slot until destroyed (refill capped by live markers, as for mines).
  4. The loadout (config token `marker`, loadout screen, browser loadout line, HUD arm row with crossed-out pips for live markers) and the scene viewer (`--arm-item marker`).
- Out (non-goals and follow-ups):
  - Marked enemies on the minimap (gunplay CSV "visible on minimap for like 2[s]"): follow-up.
  - Sounds for placing or locking.
  - Lead for the marker's aim.
  - Marking through deployables (deployables do not block the beam, as for the V laser).
  - Pitch turn limits (pitch snaps, as the protector's does).
  - A marker in the 2D backend beyond its solid box: the beam and tube are 3D only, like the trajectory preview.
  - A ballistic grapple.
  - The grapple's cast-below-crosshair offset (ISSUES "Grapple leftovers" (a)): the orb makes it visible, it does not fix it.
  - Protector behaviour changes.

## Current state

- Preview (`src/unbound/preview`, `:preview`, deps physics `:sim`/`:types`, world, core, common):
  - `trajectory.hpp` `predictTrajectory`, `inferHeldControls`.
  - `marker_laser.hpp` `castMarkerLaser` (agent capsules + `clearanceAlong` solids, deployables not solid) and `k_marker_laser_range_mm`, `k_marker_laser_solid_step_mm`.
- `app/preview_overlays.hpp`:
  - `PreviewOverlayInputs`, `PreviewOverlays {tubes, beam, lasered_agent}`, `buildPreviewOverlays`.
  - `PreviewFrame` (tick, map, constraint, ego, others, deployables, held, show_path, laser_on, effect_color), `previewWorld`, `PreviewOverlayCache`.
- Drawn shapes in `render/renderer_api.hpp`: `TrajectoryTube`, `MarkerBeam {start_mm, end_mm, color}`; `FrameScene::trajectory_tubes`, `std::optional<MarkerBeam> marker_beam`. Drawn by `render/entity_effects.hpp` `addTrajectoryTube`, `addMarkerBeam`.
- Grapple:
  - `unbound/common/weapon/grapple.hpp` `weapon::Grapple` (`range` 40 m).
  - `physics/grapple.hpp` `grappleCast(origin, dir, range, map, solids, agents, self, flags) -> GrappleHit {anchor, kind, target_id, outcome}`.
  - The sim's call is in `physics/world_step.cpp` ~350: `basis = grappleLaunchBasis(agent, decidingAimTarget(...))`, `dir = basisViewAimDirection(basis)`, `solids = worldSolids(map, deployables)`.
  - `physics/weapon_pose.hpp` `effectiveAimTarget`.
  - Cord colour `k_grapple_line_color` in `render/visuals.hpp`.
- Protector:
  - `unbound/common/weapon/protector.hpp` `weapon::Protector` (incl. `min_grenade_slots` 5, `turn_rate_max_rad_per_s`, `turn_accel_max_rad_per_s2`, `hitpoints`, `shield`, `pouch_reload` 50 s).
  - `unbound/game/arm_item.hpp` (`ArmItem`, `k_arm_item_count` 5, tokens).
  - `unbound/game/arm.hpp`: `armCapacity` gives 1 for the protector; `armReloadNs`, `armSpinupNs`, `armFireCooldownNs`, `armPlaces`; a static_assert that `pouch_reload == 5 * k_grenade_reload_ns`.
  - `unbound/game/loadout.hpp` (`armItemForWeapon`, the arm weapon for an item, and the `min_grenade_slots` fit check ~408).
  - `unbound/game/deployable.hpp` (`DeployableKind`, `k_deployable_kind_count` 3).
  - `physics/deployable.hpp`: `DeployableState` with protector-only `aim_yaw`/`aim_pitch`/`aim_yaw_rate`/…; `deployableHalfExtents`; `liveMineCountForOwner`; `hostileToDeployable(agent, d)`.
  - `physics/deployable_step.hpp` `placedDeployable`, `stepProtector`, `protectorAimDirection`.
  - `physics/world_step.cpp`: placement ~277 (a new protector destroys the owner's old one); the protector pass ~400; the refill cap via `live_owned_mines_count` ~155.
  - The weapon row `k_protector` (`weapons.hpp` ~415, payload `PayloadType::k_deployable_protector`).
  - Protector references to update in kind: `app/loadout_screen.cpp`, `serve/config_server.cpp` ~1358 (JS arm line), `render/hud_bar_values.hpp`, `render/renderer3d_impl.cpp` ~1050/1078, `render/renderer.cpp`, `sync/serialization.cpp` ~840–915, `server/slice_wars.cpp` (its fixed protector stays as is), `unbound/game/loadout_stats.cpp`.
- Wire: `k_snapshot_format_version` (`sync/serialization.hpp`). PLAN-ego-view-polish bumps it first.
- Scene viewer: `--arm-item grenade|protector|weapon|grapple`, per-agent `team`, the `throw` action.
- ISSUES: "Trajectory-preview leftovers", "Grapple leftovers", "Deployables leftovers" (none closed; this plan adds to the preview machinery).

## Design

### Part A: grapple aim (local presentation)

- New `src/unbound/preview/grapple_aim.hpp` / `.cpp` in `:preview`. `previewGrappleAim` reproduces the sim's cast input exactly:
  - `aim_target = effectiveAimTarget(ego, held.aim_target)` (the two-argument form `decidingAimTarget` uses);
  - `basis = grappleLaunchBasis(ego, aim_target)`;
  - `dir = basisViewAimDirection(basis)`;
  - `hit = grappleCast(basis.origin, dir, Grapple::range, map, worldSolids(map, world.deployables), world.agents, ego.agent_id, world.flags)`.
- render:api gains `GrappleAimOverlay` and `FrameScene::std::optional<GrappleAimOverlay> grapple_aim`.
- `entity_effects` gains `addGrappleAim`:
  - The shell is drawn with `addGhostShell` (cull-none, translucent). From inside, every surface nearer than the range occludes it, so the tint shows exactly where the world is out of reach.
  - The orb is an opaque `addSphere` (attached) or `addTranslucentSphere` (ground).
- `PreviewOverlays` gains `std::optional<GrappleAimOverlay> grapple_aim`. It is built every frame it is shown, uncached, because it is one cast.
- `PreviewFrame` gains `std::vector<FlagState> const* flags`, and `previewWorld` copies them.

### Part B: the marker turret

Data, `//unbound/common:weapon`:

- New `unbound/common/weapon/marker.hpp`, an extension `weapon::Marker` on `WeaponType::k_marker`, with fields:
  - `grenade_slots_per_unit` (U8 2);
  - `pouch_reload` (20 s);
  - `range` (MilliMeterF64 100 000);
  - `turn_rate_max_rad_per_s` and `turn_accel_max_rad_per_s2` (the protector's values: `4π` / `8π`);
  - `hitpoints` (I32 100) and `shield` (I32 500).
- `WeaponType::k_marker` goes right after `k_protector`. Its weapon row copies `k_protector`'s shape: name `marker`, display `Marker Turret`, family `marker`, category `k_arm`, projectile `k_none`, behavior `k_placed`, payload new `PayloadType::k_deployable_marker`, cooldown 0, lifetime infinite, pellets 0.
- `weapon::Protector::min_grenade_slots` is renamed `grenade_slots_per_unit` (value 5, same doc source).
- `arm.hpp` gains the static_assert that `Marker::pouch_reload == Marker::grenade_slots_per_unit * k_grenade_reload_ns`. The protector's assert becomes `== grenade_slots_per_unit * k_grenade_reload_ns`.

Rules, `//unbound/game`:

- `ArmItem::k_marker_turret` goes after `k_protector_turret`; `k_arm_item_count` 6; token `"marker"`, `armItemName` `"Marker"`.
- `DeployableKind::k_marker_turret`; `k_deployable_kind_count` 4.
- `arm.hpp`:
  - `armCapacity(suit, k_protector_turret | k_marker_turret) = suit::describe(suit).grenades / grenade_slots_per_unit` (integer division);
  - `armReloadNs` = the item's `pouch_reload`;
  - `armSpinupNs` = `k_arm_spinup_ns`;
  - `armFireCooldownNs` = the arm throw cooldown (same as the protector);
  - `armPlaces(k_marker_turret, *) = true`.
- `loadout.hpp`:
  - `armItemForWeapon(k_marker) = k_marker_turret`, and the inverse;
  - `k_marker` fits the arm slot;
  - a placed deployable fits a suit iff its `armCapacity >= 1` (replaces the `min_grenade_slots` comparison for both turrets).
- Config: the `loadout_N_arm_item` choices gain `"marker"` (`game_config_fields.cpp` literal list), and `loadout_N_arm_weapon` accepts `marker`.

Sim, `//src/unbound/physics`:

- `DeployableState`:
  - `aim_yaw`, `aim_pitch` and `aim_yaw_rate` become "k_protector_turret and k_marker_turret";
  - new field `std::optional<std::uint64_t> marked_agent` (k_marker_turret only; the hostile agent its beam hit this tick).
- `deployableHalfExtents(k_marker_turret) = {250, 250, 500}` mm.
- `markerEmitterPoint(d)`, header-only in `deployable.hpp`, is the top-face centre `center + (0, 0, half_extents.z)`.
- `placedDeployable(k_marker_turret, …)`: team = placer's team, owner = placer, hitpoints/hitpoints_max = `Marker::hitpoints`, shield/shield_max = `Marker::shield`, aim fields 0, `marked_agent` empty.
- Laser ray moves into the sim: new `physics/laser_ray.hpp` / `.cpp` in `:sim`, `castLaserRay`, which is `castMarkerLaser`'s current algorithm with the excluded agent optional and the solid step a parameter. `preview/marker_laser.cpp` `castMarkerLaser` becomes a call to it; its contract and tests stay unchanged.
- Yaw turning is shared: the protector's rate/accel-limited yaw step is extracted into `turnYawLimited` (`deployable_step.hpp`). `stepProtector` calls it with identical results; its existing tests are the check.
- `stepMarker` (`deployable_step.hpp`, `:sim`). The pass in `stepWorld` comes right after the protector pass, over every `k_marker_turret` with `hitpoints > 0`, reading `next.agents` (this tick's post-step positions).
- Placement in `world_step.cpp`: `kind = k_marker_turret` for `ArmItem::k_marker_turret`. The "a new one destroys your old one" rule stays protector-only.
- Refill cap: the count passed as `live_owned_mines_count` becomes the live owned deployables the arm's pouch is tied to: mines when `armCarriesMines`, live owned `k_marker_turret`s when the arm holds `k_marker_turret`, else 0. `liveDeployableCountForOwner(deployables, owner, kind)` generalizes `liveMineCountForOwner`, which stays as its mine wrapper. The parameter is renamed `live_owned_placed_count` in `step`/`stepAuthored`, with its doc updated.
- The HUD's crossed-out arm pips (`app::HudStateInput::live_owned_mines`) are fed the same count, renamed `live_owned_placed`.

Wire:

- `sync/serialization.cpp`:
  - encodes `marked_agent` for every deployable (u8 presence + u64);
  - encodes the aim fields for both turret kinds;
  - applies the `aim_yaw_rate` bound per kind (the marker's own turn-rate max);
  - keeps `burst_remaining` protector-only;
  - the kind, `ArmItem`, `WeaponType` and `PayloadType` range checks follow the new counts.
- `k_snapshot_format_version` + 1 relative to main at merge.

Presentation:

- 3D (`renderer3d_impl.cpp` deployable switch): the marker's solid box, in the same damage colour ramp the protector uses; an emitter sphere of `k_marker_emitter_draw_radius_mm` at `markerEmitterPoint`; a barrel box `k_marker_barrel_length_mm` long, half-width `k_marker_barrel_half_width_mm`, from the emitter along `(aim_yaw, aim_pitch)`.
- 2D (`renderer.cpp`): the solid box like any deployable.
- `FrameScene::marker_beam` (optional) becomes `std::vector<MarkerBeam> marker_beams`: the ego's V laser first when on, then one per live marker turret. The renderer draws each with `addMarkerBeam`.
- `app:preview_overlays`:
  - `PreviewFrame` gains `viewer_id` and `viewer_team`.
  - `PreviewOverlays` gains `std::vector<MarkerBeam> turret_beams`.
  - The marker tubes are appended to `tubes` after tubes (1) and (2).
  - The turret beams and marker tubes are rebuilt when the tick changes (a third cached part in `PreviewOverlayCache`, counted by `markerBuilds()`).
  - Beam colour: `teamColor(turret.team_id)` (`render/visuals.hpp`) when the team is non-zero, else `k_bot_effect_color`, at alpha 1. The tube uses the same RGB at `k_trajectory_tube_alpha`.
- Scene viewer: `--arm-item marker`.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `Marker::grenade_slots_per_unit` | 2 | `marker.hpp` | developer 2026-09-28 ("needs equivalent of 2 grenades, round down"; capacity light/medium/heavy 1/2/2 from grenades 3/4/5) |
| `Protector::grenade_slots_per_unit` | 5 | `protector.hpp` | weapons CSV "needs at least 5 gren slots"; developer 2026-09-28 "apply logic to protector" |
| `Marker::pouch_reload` | 20 s | `marker.hpp` | 2 × `k_grenade_reload_ns`, the protector's one-refill-per-slot rule |
| `Marker::range` | 100 m | `marker.hpp` | draft "range 100m" |
| `Marker::hitpoints` / `shield` | 100 / 500 | `marker.hpp` | developer 2026-09-28 ("fragile") |
| `Marker::turn_rate_max_rad_per_s` / `turn_accel_max_rad_per_s2` | 4π / 8π | `marker.hpp` | the protector's tower (draft "physical tower limits apply for turning") |
| marker half extents | 250 × 250 × 500 mm | `deployableHalfExtents` | engineering: a 0.5 m × 0.5 m × 1 m mast, emitter at 1 m, slimmer than the protector's 1 m cube |
| `k_marker_emitter_draw_radius_mm` / `k_marker_barrel_length_mm` / `k_marker_barrel_half_width_mm` | 120 / 300 / 40 | `render/entity_visual_tuning.hpp` | engineering (drawn only) |
| `k_marker_laser_solid_step_mm` reuse for the turret ray | 250 mm | `preview/marker_laser.hpp` → passed to `castLaserRay` | same step as the V laser |
| `k_grapple_aim_shell_alpha` | 0.08 | `render/entity_visual_tuning.hpp` | engineering: a faint tint of everything out of reach |
| `k_grapple_aim_orb_min_radius_mm` / `k_grapple_aim_orb_angular_radius` | 150 / 0.006 rad | `preview/grapple_aim.hpp` | engineering: about 6 px at 40 m, 1080p, 90° FOV |
| `k_grapple_aim_ground_color` | grey (0.6, 0.6, 0.6, 0.6) | `render/entity_visual_tuning.hpp` | engineering: "won't hold" |

### Public API sketch

```cpp
// src/unbound/preview/grapple_aim.hpp
/// \brief What a grapple release this tick would do: where the cast starts, how far it reaches,
///   and what it hits.
struct GrappleAimPreview {
    Vec3<Length> origin;
    Length range;
    GrappleHit hit;
};
/// \brief The grapple cast `ego` would make if it released the throw key this tick, or nullopt
///   when it is not charging a grapple (`ego.arm.item != ArmItem::k_grapple` or
///   `ego.arm.charge_ns <= 0`).
/// \pre `ego` is in `world.agents` or is the ego of a preview world built by previewWorld.
/// \detail The same composition stepWorld's cast uses (world_step.cpp's decidingAimTarget +
///   grapple pass): aim target = effectiveAimTarget(ego, held_aim_target); basis =
///   grappleLaunchBasis(ego, aim target); dir = basisViewAimDirection(basis); hit =
///   grappleCast(basis.origin, dir, Grapple::range, map, worldSolids(map, world.deployables),
///   world.agents, ego.agent_id, world.flags). origin = basis.origin. range = Grapple::range.
///   The sim casts from the release tick's post-step state, so the orb leads the real cast by at
///   most one tick of the ego's own motion. It is identical for an agent that does not move in
///   that tick. Pure.
[[nodiscard]] std::optional<GrappleAimPreview> previewGrappleAim(
    WorldState const& world, GameMap const& map, PlayerState const& ego,
    std::optional<Vec3Point<ExactLength>> const& held_aim_target);

/// \brief The hit orb's radius at `distance_mm` from the cast origin:
///   max(k_grapple_aim_orb_min_radius_mm, distance_mm * k_grapple_aim_orb_angular_radius). Pure.
[[nodiscard]] double grappleAimOrbRadiusMm(double distance_mm);

// src/unbound/render/renderer_api.hpp
/// \brief The grapple aim help drawn this frame: the reach shell and, if the cast would hit
///   something, the hit orb.
struct GrappleAimOverlay {
    Vec3d origin_mm;
    double range_mm = 0.0;
    RenderColor shell_color;           ///< k_grapple_line_color at k_grapple_aim_shell_alpha
    struct Orb { Vec3d center_mm; double radius_mm = 0.0; RenderColor color; bool opaque = true; };
    std::optional<Orb> orb;
};

// src/unbound/app/preview_overlays.hpp -- additions
/// PreviewOverlayInputs / PreviewFrame gain: std::uint64_t viewer_id; std::uint8_t viewer_team
/// (k_spectator_team for a spectator); PreviewFrame::flags (non-null, copied by previewWorld).
/// PreviewOverlays gains grapple_aim and turret_beams.
///
/// buildPreviewOverlays \detail additions:
///   - grapple_aim: set iff ego_has_body and previewGrappleAim(*world, *map, ego,
///     held.aim_target) has a value.
///     origin/range from it; shell_color = k_grapple_line_color RGB at k_grapple_aim_shell_alpha.
///     orb: on k_attached at hit.anchor with radius grappleAimOrbRadiusMm(|anchor - origin|),
///     k_grapple_line_color, opaque; on k_ground at hit.anchor, same radius,
///     k_grapple_aim_ground_color, not opaque; on k_miss none.
///   - turret_beams: one per deployable with kind k_marker_turret and hitpoints > 0, in
///     world->deployables order, from markerEmitterPoint(d) to castLaserRay(world->agents, *map,
///     nullopt, emitter, markerAimDirection(d), Marker::range, k_marker_laser_solid_step_mm).end,
///     in markerBeamColor(d) at alpha 1. For every viewer.
///   - marker tubes, appended to `tubes` after tubes (1) and (2): for each such turret with
///     marked_agent set and markerMarkVisibleTo(d, viewer_team, viewer_id), whose marked agent is
///     in world->agents, that agent's predictTrajectory with inferHeldControls(agent) (same start
///     tick, constraint, solids, ticks and sampling as tube (2)), in markerBeamColor(d) RGB at
///     k_trajectory_tube_alpha. At most one tube per marked agent (first turret in order wins),
///     and none for the agent tube (2) already shows.
///
/// PreviewOverlayCache: a third part (turret_beams + marker tubes) rebuilt when the tick changes
/// or it has not been built yet; markerBuilds() counts its rebuilds. grapple_aim is computed on
/// every update call in which it is shown (never cached).

/// \brief Whether the marked agent's path is shown to a viewer: with turret.team_id != 0, iff
///   viewer_team == turret.team_id; with team 0 (a teamless mode), iff viewer_id ==
///   turret.owner. A spectator (k_spectator_team) never matches a numbered team. Pure.
[[nodiscard]] bool markerMarkVisibleTo(DeployableState const& turret, std::uint8_t viewer_team,
                                       std::uint64_t viewer_id);

/// \brief The marker's beam colour: teamColor(turret.team_id) for a numbered team, else
///   k_bot_effect_color; alpha 1. Pure.
[[nodiscard]] RenderColor markerBeamColor(DeployableState const& turret);

// unbound/common/weapon/marker.hpp
/// @brief The marker turret (see src physics/deployable_step.hpp stepMarker)
struct Marker { /* fields and sources as in the Numbers table */ };

// unbound/game/arm.hpp -- armCapacity doc, new text
/// \brief How many of `item` a `suit` carries when full: `suit::describe(suit).grenades` for
///   k_grenade, k_weapon and k_grapple; for a placed turret (k_protector_turret,
///   k_marker_turret) `grenades / grenade_slots_per_unit` of its extension, rounded down (marker
///   1/2/2, protector 0/0/1 for light/medium/heavy); 1 for k_flag.

// src/unbound/physics/laser_ray.hpp
/// \brief The first agent or solid along origin + t * dir, 0 < t <= range_mm.
struct LaserRayHit {
    Vec3<Length> end;
    std::optional<std::uint64_t> agent_id;
};
/// \pre `dir` is a unit vector; `range_mm > 0`; `solid_step_mm > 0`.
/// \detail castMarkerLaser's algorithm, verbatim, with two changes: `excluded_agent` (nullopt
///   excludes nobody) and `solid_step_mm` (castMarkerLaser passes k_marker_laser_solid_step_mm).
///   - Agent capsules are built as in the projectile hit test. A ray starting inside or on a
///     capsule does not hit it.
///   - Solids come from clearanceAlong(map, origin, dir, range_mm, solid_step_mm, solid_step_mm)
///     (terrain, regions, map structures; not deployables), at max(distance, solid_step_mm).
///   - The nearer wins; an agent wins a tie. With neither, end = origin + dir * range_mm.
///   Pure.
[[nodiscard]] LaserRayHit castLaserRay(std::span<PlayerState const> agents, GameMap const& map,
                                       std::optional<std::uint64_t> excluded_agent,
                                       Vec3<Length> const& origin, Vec3<double> const& dir,
                                       double range_mm, double solid_step_mm);

// src/unbound/physics/deployable.hpp
/// \brief The marker's laser emitter: the top-face centre, center + (0, 0, half_extents.z). Pure.
[[nodiscard]] Vec3<Length> markerEmitterPoint(DeployableState const& turret);
/// \brief The unit direction of the turret's barrel from aim_yaw (core/angle.hpp) and aim_pitch
///   (quantized, + up). Pure.
[[nodiscard]] Vec3<double> markerAimDirection(DeployableState const& turret);
/// \brief Count of live (hitpoints > 0) deployables of `kind` owned by `owner`, saturating at
///   255. liveMineCountForOwner(ds, o) == liveDeployableCountForOwner(ds, o, k_mine). Pure.
[[nodiscard]] std::uint8_t liveDeployableCountForOwner(std::span<DeployableState const> deployables,
                                                       std::uint64_t owner, DeployableKind kind);

// src/unbound/physics/deployable_step.hpp
/// \brief One yaw step toward `target_yaw` under a turn-rate and turn-acceleration limit: the
///   protector's tower rule, shared with the marker.
struct YawStep { std::uint16_t yaw; std::int32_t yaw_rate; };
/// \pre rate_max > 0; accel_max > 0; dt > 0.
/// \detail Exactly what stepProtector did inline before (the coder moves the code, not the
///   behaviour): the rate changes by at most accel_max·dt per tick, its magnitude never exceeds
///   rate_max, it takes the shorter way round, and it arrives without overshooting the target.
///   With `target_yaw` empty, the rate decays to 0 under the same accel limit. Pure.
[[nodiscard]] YawStep turnYawLimited(std::uint16_t yaw, std::int32_t yaw_rate,
                                     std::optional<std::uint16_t> target_yaw, double rate_max,
                                     double accel_max, NanosecondI64 dt);

/// \brief One marker tick: target choice, turn, and the mark.
/// \pre turret.kind == k_marker_turret; turret.hitpoints > 0; dt > 0.
/// \detail emitter = markerEmitterPoint(turret).
///   1. Candidates: agents with armor > 0, spawn_hold_remaining_ns == 0 and
///      hostileToDeployable(agent, turret), whose capsule centre (feet + height/2) is within
///      Marker::range of the emitter and in line of sight. Line of sight means castLaserRay(agents,
///      map, nullopt, emitter, unit(centre − emitter), Marker::range,
///      k_marker_laser_solid_step_mm).agent_id == that agent.
///   2. Target: the candidate with the smallest emitter-to-centre distance (ties → lower
///      agent_id).
///   3. Turn: turnYawLimited toward the target's bearing, or toward nothing when there is no
///      target, with Marker's turn limits. aim_pitch snaps to the target's elevation, clamped to
///      ±k_pitch_quarter_turn_units, and is unchanged without a target.
///   4. Mark: marked_agent = castLaserRay(agents, map, nullopt, emitter, markerAimDirection(next),
///      Marker::range, k_marker_laser_solid_step_mm).agent_id when that agent is hostile to the
///      turret, else nullopt. So a mark needs the beam to actually rest on an enemy: not while
///      still turning onto it, and not through a teammate standing in the way.
///   Every other field is copied. Pure.
[[nodiscard]] DeployableState stepMarker(DeployableState const& turret,
                                         std::vector<PlayerState> const& agents,
                                         GameMap const& map, NanosecondI64 dt);
```

## Acceptance criteria

1. Holding the throw key with the grapple arm draws the reach shell and, when the cast would attach, a grapple-coloured orb where a release this tick attaches: exactly for an ego that is not moving, within one tick of its own motion otherwise. This holds for every suit and for a wall, an agent, a dropped flag and a deployable as targets. On ground the orb is grey; on a miss there is no orb. Releasing removes both.
2. `armCapacity(suit, k_marker_turret)` is 1/2/2 and `armCapacity(suit, k_protector_turret)` is 0/0/1 for light/medium/heavy. A loadout with the marker validates on every suit, the protector only on the heavy.
3. The marker places like the protector (same key, spin-up, placement rule). A suit can have up to its capacity of live markers. A live marker does not refill; its slot refills 20 s after it is destroyed.
4. Placing a second protector still destroys the first. Placing a marker never destroys another marker.
5. A marker picks the closest hostile agent within 100 m that it can see. It ignores teammates, its owner (teamless mode), agents beyond 100 m, agents behind terrain or structures, dead agents and agents in spawn hold. It never turns faster than the protector's limits, and marks the target once its beam rests on it.
6. `marked_agent` is set exactly while the beam's first hit is a hostile agent, and is on the wire. A joined client on the turret's team sees the marked enemy's path tube; an enemy client sees the beam but no tube; a spectator sees beams only.
7. In a teamless mode only the owner sees the tube; everyone sees the beam.
8. The marker has 100 hitpoints and 500 shield, and takes damage like the protector.
9. The HUD arm row shows "Marker" with capacity pips, crossed out per live marker. The loadout screen, the browser loadout line and the `loadout_N_arm_item = marker` config token work.
10. `castMarkerLaser`'s existing tests pass unchanged; `stepProtector`'s existing tests pass unchanged.
11. `replay_test` / `scene_trace --verify-determinism` stay deterministic with a marker in the world. `k_snapshot_format_version` is one above main's at merge.
12. No new red edge in `scripts/dependency-graph.sh` output (`physics:sim` gains no new package edge; `app:preview_overlays → render:visuals` is allowed for `app`); `bazel test //...` green.

## Test contract

- `previewGrappleAim`: nullopt when the item is not the grapple or `charge_ns == 0`. For a charging agent standing still (grounded, zero velocity, so the release tick does not move it) facing each of a box fixture (`worldSolids` of a map box), a deployable, another agent, a dropped flag, open sky and the ground: `hit` equals what a `stepWorld` tick with that agent releasing the throw key (same `aim_target` in its controls) produces in `agent.grapple` (anchor, kind, target_id, and miss/ground outcome). That equivalence is the contract; assert it rather than coordinates. `origin == grappleLaunchBasis(...).origin` and `range == Grapple::range` (read the extension).
- `grappleAimOrbRadiusMm`: below and above the crossover, and at 0.
- `buildPreviewOverlays` grapple part: orb present, colour and opacity per outcome; absent when not charging or without a body.
- `castLaserRay`: `castMarkerLaser` equals `castLaserRay` with `excluded_agent = shooter` and the marker step on its existing test inputs; nullopt excludes nobody (an agent whose capsule the origin is outside of is hit); a solid step parameter other than 250 moves the solid end accordingly.
- `turnYawLimited`: the rate limit, the accel limit, wrap-around (shorter way), arrival without overshoot, decay with no target. `stepProtector` regression through its existing tests.
- `stepMarker`: one case per class in criterion 5, each on a flat fixture with a structure wall for line of sight. Also:
  - the nearest of two visible enemies wins, with a tie going to the lower id;
  - the target switches when a nearer enemy appears;
  - `marked_agent` is empty on the tick the target appears behind the barrel and set once yaw converges (step until converged, bounded by the time the turn limits imply);
  - a teammate between beam and enemy → no mark;
  - `aim_pitch` within the clamp.
  Distances as relations to `Marker::range` (inside, just outside), never 100 m literals.
- `armCapacity` / fit / `armReloadNs` / tokens: criterion 2 through `suit::describe(...).grenades / grenade_slots_per_unit` relations; `armItemFromToken("marker")` round-trip; `armPlaces(k_marker_turret, *)`.
- `liveDeployableCountForOwner`: per kind, other owners, dead ones excluded, saturation; the mine wrapper equality.
- `stepWorld` smoke (a physics test):
  - a light-suit agent with the marker places it (throw key), so `items_ready` drops to 0;
  - an enemy agent is 50 m away in the open, so within a bounded number of ticks the turret's `marked_agent` is that enemy;
  - after `pouch_reload` plus a margin the pouch is still empty while the marker lives;
  - destroy the marker (damage it past hitpoints + shield) and the pouch refills after `pouch_reload`.
- Serialization: a marker deployable with and without `marked_agent` round-trips; an out-of-range kind or arm-item byte throws; the `aim_yaw_rate` bound per kind.
- `markerMarkVisibleTo`: own team, other team, spectator, teamless owner, teamless other. `markerBeamColor`: team vs teamless.
- `buildPreviewOverlays` marker part: a beam per live marker; tube only for a visible mark; one tube for an agent marked twice; no marker tube for the agent the V laser already tubes; `PreviewOverlayCache::markerBuilds()` +1 per tick change and 0 within a tick.
- Scene script: `--arm-item marker` parses.
- Must not be tested: the Numbers table's engineering values as literals (radii, alphas, half extents), exact yaw values after N ticks beyond the documented limits, pixels.

## Playtest steps

1. Local, grapple loadout (`loadout_1_arm_item = grapple`), `rolling_hills_1600x1600`, first and third person. Hold F:
   - a faint pink tint appears over everything more than 40 m away;
   - aim at a rock or structure within reach: a pink orb sits on it; release: the hook grabs exactly there;
   - aim at the ground within reach: the orb is grey, and release retracts;
   - aim at the sky: no orb.
   Wrong: the orb and the grab point differ, or the tint covers near objects.
2. Loadout with `arm_item = marker` on each suit: the HUD shows 1 (light) / 2 (medium, heavy) pips. Place one: a mast appears, the pip is crossed out, and it does not refill while the mast stands.
3. `game_mode = tdm`, `bots = 3`, `bot_team = 2`, you on team 1. Place a marker overlooking open ground:
   - its beam swings onto the closest bot in view and follows it;
   - a translucent path tube in your team colour runs ahead of that bot;
   - move a hill between marker and bot: the beam drops the bot and picks the next visible one;
   - bots beyond 100 m are never marked.
4. Two clients, opposite teams: the enemy sees your marker's beam on them but no tube; your teammate sees the tube.
5. Shoot the marker: it dies to a disc volley on the shield plus 100 hitpoints. Its pip refills 20 s later.
Over-corrected: a beam that snaps instantly onto a target behind the mast, or marks through a hill.

## Sequencing

1. `physics/laser_ray.hpp` (`:sim`), `castMarkerLaser` delegating. Builds alone.
2. Grapple aim: `preview/grapple_aim.hpp`, `GrappleAimOverlay` + `FrameScene::grapple_aim`, `addGrappleAim` + renderer call, `PreviewFrame::flags` + `previewWorld`, `buildPreviewOverlays`/cache grapple part, `main.cpp` wiring (the scene viewer passes flags too). Builds alone; independent of steps 3–7.
3. Common and game data: rename `min_grenade_slots` → `grenade_slots_per_unit`; `Marker` extension, `WeaponType::k_marker` row, `PayloadType::k_deployable_marker`; `ArmItem::k_marker_turret`, `DeployableKind::k_marker_turret`, `arm.hpp`/`loadout.hpp` rules; every `switch` over these enums gets its case so the tree builds (a placeholder draw in the renderers is fine at this step).
4. Physics: `DeployableState::marked_agent`, half extents, `markerEmitterPoint`, `markerAimDirection`, `liveDeployableCountForOwner`, `placedDeployable`, `turnYawLimited` extraction, `stepMarker`, the `stepWorld` pass and placement, the refill-cap count.
5. Serialization and the version bump.
6. Config token list, loadout screen, `config_server.cpp` JS line, HUD arm row count, loadout stats.
7. Presentation: marker model 3D/2D; `FrameScene::marker_beams` vector (convert the V laser); preview-overlay marker part with `viewer_id`/`viewer_team`; `main.cpp` and scene viewer wiring (`--arm-item marker`).
Each step builds on its own.

- Run after PLAN-ego-view-polish is merged: both bump `k_snapshot_format_version`, and both edit `renderer3d_impl.cpp`'s entity block and `sync/serialization.cpp`.
- Parallel with PLAN-ctf-overtime (shared: `game_config_fields.cpp` rows).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`preview → physics:sim` exists; `physics:sim` gains `laser_ray` inside itself; `app:preview_overlays → render:visuals` is app-level).
- [x] Simulation invariants in GUIDELINES.md hold (`stepMarker` is pure, tick-driven and fixed-point in its state: quantized yaw/pitch and integer ids; the ray math is double like the protector's and the grapple cast's).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
