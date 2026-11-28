# PLAN-deployable-fall: placed mines and turrets fall, inherit the placer's speed and take landing damage

Status: ready
Pair: normal
Backlog source: the developer, in the planning session of 2026-11-28, replacing the instant landing of the merged deploy-drop fix: "you may place them at any height over ground, but they fall the usual way (inheriting your speed, but apply drag and gravity) and get damaged the usual way when they land, i.e., a mine dropped from high up might explode, a turret land already bruised." Origin: `docs/backlog/playtest-findings-11-25.md` ("mines (and I think also turrets) hover when placed in flight (should fall to the ground)").
Concept sources: none (`guidance/` has no deployable placement or fall row). The contact rule is `unbound/game/contact.hpp`'s, shared with agents.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A ground mine, protector turret or marker turret placed while the placer is airborne, or at a spot whose ground the placement cast misses (a cliff edge), starts at the placer's feet height with the placer's velocity. It flies under gravity and air drag until it lands on the floor below and takes contact damage the way an agent does. A mine that lands hard enough explodes, and a turret lands already damaged. Today such a deployable appears on the floor at once, with no flight and no damage (the instant landing of the merged deploy-drop fix).

## Decisions (developer, 2026-11-28)

1. **Mass.** Each deployable's mass is `hitpoints_max / 5` kg, the suits' 5 armor hp per kg. Mine 0.2 kg, protector 300 kg, marker 20 kg.
2. **Grounded placements stay as they are.** A grounded placer whose cast hits places on the ground as today, with no inherited speed and no fall.
3. **In flight.**
   - Turrets do nothing while falling (no tracking, firing or marking).
   - A mine is active in flight: its arming timer runs from placement, as today, and `stepMine` runs every tick while it falls. So an armed falling mine detonates on contact, or when its tracked agent's distance rises after an alert. The tracked distance can also rise because the mine itself falls away from the agent.

## Scope

- In:
  1. `deployPlacement` returns whether the placement falls; its height rule for airborne placers changes (below).
  2. New state on `DeployableLive`: `falling` and `fall_velocity`. The snapshot carries both (version bump).
  3. New `physics/deployable_fall.{hpp,cpp}`, containing:
     - `deployableMass`;
     - `stepDeployableFall`: gravity, quadratic air drag, sweep against map solids and other live deployables, stop at walls and ceilings, land on floors;
     - contact damage to hitpoints, bypassing the shield.
  4. `stepWorld`:
     - a placement that falls gets `falling = true` and the placer's velocity;
     - a fall pass runs before the turret passes;
     - the protector and marker passes skip falling turrets.
- Out (follow-ups, do not add):
  - Blasts, shockwaves or rounds pushing a falling deployable. Rounds still damage it as today.
  - A falling deployable pushing or damaging agents. It stays a solid box for agents and rounds at its start-of-tick centre, as every deployable is.
  - Bouncing, sliding or tipping after landing. It rests where it lands, upright, at its placement yaw.
  - Thrown hover mines (`mineFromProjectile`): unchanged, they hover by design.
  - Moving `DeployableSpawn::center` into `DeployableLive` (see "For the orchestrator").
  - A grapple hook or flag resting on a deployable does not follow it.
  - Client-side smoothing beyond what prediction gives (playtest step c checks it).

## Current state (code at `018b7dc`)

- `src/unbound/physics/deployable_step.cpp` `deployPlacement` (l. ~152-218):
  - Horizontal spot = feet + horizontal aim × reach (clamped).
  - Cast: `clearanceAlong` straight down from `feet_z + k_deploy_probe_up_mm` (1000) over `k_deploy_probe_range_mm` (4000), in steps of `k_deploy_probe_step_mm` (50).
  - Result:
    - hit, distance > 0: ground = start − distance;
    - hit, distance 0: feet height;
    - miss: the file-local `floorBelowMm(map, x, y, start_z)` (l. 39-49), the highest of `floorUnder` and the tops of map structures whose whole column span lies at or below `start_z`, falling back to feet height.
  - Centre = ground + half height. It does not read `grounded`.
- `src/unbound/physics/action_gate.cpp:261` `placementLaunchBasis` sets `basis.origin = deployPlacement(...)`. `judgeBasis` (l. 59-100) compares a client's placement origin against it within `k_action_origin_tolerance_mm`.
- `src/unbound/physics/world_step.cpp`:
  - l. 343-392, the arm-launch loop: a placement recomputes the basis through `placementLaunchBasis(agent, *aim_target, agent.live.look.view_yaw, map, kind)` when `decidingAimTarget` has a value, else keeps the action's basis. It checks `placementBlocked` and appends `placedDeployable(kind, agent, basis.yaw, basis.origin, id)`.
  - l. 459-472: protector pass. l. 489-495: marker pass.
  - l. 579-585: mine pass, `stepMine` on every live mine.
  - l. 590-610: bounds cull (x/y only, killer 0, suppressed).
  - l. 664-703: mine-chain pass. Any mine at hitpoints ≤ 0 that is not suppressed explodes at `spawn.center`.
  - l. 725-750: prune. The killer is the source of the last `DeployableDamageEvent` naming the deployable this tick, else 0.
  - `deployable_solids` and `SolidSet solids` are built once at l. 193-194 from start-of-tick deployables.
- `unbound/state/deployable.hpp`:
  - `DeployableSpawn::center`, documented as "never changed by a step".
  - `DeployableLive` has no position or velocity.
  - Shield absorbs first only in `applyDeployableDamage`.
- Agents: a surface contact deals `contactArmorHitpoints(contactHitpoints(...))` straight to armor (`physics_world.cpp:812`, `world_step.cpp:226-228`), bypassing the shield. `contactHitpoints(μ, e, w) = κ·μ·(1+e)·(w − 15 m/s)` for w > 15 m/s, with κ = `k_hitpoints_per_newton_second` = 1/16 (`unbound/game/damage.hpp:23`, `unbound/game/contact.hpp`).
- Drag: `airDragAccel(c, v) = −c·|v|·v` (`physics/entity.hpp:38`). `weapon::k_grenade_air_drag` = 1e-6 / mm (`unbound/common/weapon/projectiles.hpp:20`). The medium suit's `airDrag` is 1.5e-6 × 2 × 100/300 = 1e-6 / mm as well (`unbound/common/suit/suits.hpp:122-145`). `k_gravity` = 9810 mm/s² (`unbound/kinematics/tuning.hpp:27`).
- Wire: `putDeployable` / `getDeployable` (`src/unbound/sync/serialization.cpp:1077-1190`) write the whole deployable in every snapshot record. `putVel` / `getVel` exist (l. 373-380). `k_snapshot_format_version` = 83 (`sync/serialization.hpp:42`).
- Rendering reads `spawn.center` every frame (`render/renderer3d_impl.cpp:1625`, `render/entity_effects.cpp:1180`), so a moving centre draws without a render change. A damaged deployable's body reddens with `hitpoints / hitpoints_max` (`render/visuals.hpp:549`).
- Tests that pin the instant landing, to be replaced:
  - `src/unbound/physics/deploy_drop_smoke_test.cc`;
  - in `deployable_step_test.cc`, `DeployPlacementTest`'s beyond-the-cast cases (l. 413-540: `FlatGroundFarBelowTheCast...` to `NoLayerAndNoStructureKeepsTheFeetHeight`).

## Design

### Placement (`physics/deployable_step.{hpp,cpp}`)

`deployPlacement` returns `DeployPlacement{center, falls}`. The spot and the cast are unchanged. With `ground_z` the cast's ground and `feet_z` the placer's feet:

| Case | Centre z | falls |
|---|---|---|
| cast hit, distance 0 (start inside solid) | feet_z + half_z | false (today) |
| cast hit, distance > 0, placer `grounded` | ground_z + half_z | false (today) |
| cast hit, distance > 0, airborne, ground_z ≥ feet_z | ground_z + half_z | false |
| cast hit, distance > 0, airborne, ground_z < feet_z | feet_z + half_z | true |
| cast miss (any placer) | feet_z + half_z | true |

- `floorBelowMm` leaves `deployable_step.cpp`; its rule moves into `deployable_fall.cpp`, extended with other deployables (below).
- `placementLaunchBasis` takes `.center`; its signature and `judgeBasis` are unchanged.
- In `stepWorld`'s placement branch, after the `placementBlocked` check and the protector replacement:

  ```cpp
  DeployPlacement const placement = deployPlacement(agent, thrown_action->basis.aim_target,
                                                    thrown_action->basis.yaw, map, kind);
  DeployableState placed = placedDeployable(kind, agent, thrown_action->basis.yaw,
                                            thrown_action->basis.origin, next.next_deployable_id);
  if (placement.falls) { placed.live.falling = true; placed.live.fall_velocity = agent.live.body.velocity; }
  ```

  The centre stays `basis.origin`, exactly as today. `falls` is recomputed from the basis's own aim target and yaw. Those equal the recompute path's arguments (`placementLaunchBasis` stores `aim_target` and `yaw = view_yaw`), so on the decide path it is the same call, and on the apply path it follows the judged basis.
- `placedDeployable` is unchanged: `falling = false`, zero velocity.

### Fall (`physics/deployable_fall.{hpp,cpp}`, new, in `//src/unbound/physics:sim`)

**Constants** (in `deployable_fall.hpp`):
- `k_deployable_hitpoints_per_kg = 5.0` (every suit row's armor / mass).
- `k_deployable_air_drag = weapon::k_grenade_air_drag` (1e-6 / mm). It is also the medium suit's drag; terminal speed √(g/c) = 99.0 m/s.
- `k_deployable_fall_substep_mm = 50.0`, the placement cast's step (engineering).

**One tick, for a falling deployable with centre c, half height hz, velocity v (mm/s, double):**
1. `v1 = v + (−k_gravity·ẑ + airDragAccel(k_deployable_air_drag, v))·dt`; `Δ = v1·dt`.
2. Cut Δ into `n = max(1, ceil(|Δ| / k_deployable_fall_substep_mm))` equal parts d. For each part, in order:
   - **a. Horizontal.** If `d.x` or `d.y` ≠ 0 and the point `(c.x + d.x, c.y + d.y, c.z)` is blocked:
     - try x alone, then y alone, each from the current c;
     - each axis that is blocked is a wall contact with closing speed `|v1.axis|`, recorded once per tick;
     - that axis's `v1` component becomes 0 and the remaining parts move 0 along it.
   - **b. Floor.** `f` = the floor below the bottom `b = c.z − hz` at (c.x, c.y), the highest of:
     - `floorUnder(map, x, y, b)`;
     - the top of every map structure and every other-solid whose `structureColumnSpan` at (x, y) has `bottom ≤ b` and `top ≤ b`.
     If f exists and `b + d.z ≤ f`, the deployable lands:
     - c.z = f + hz;
     - landing contact with closing speed `max(0, −v1.z)`;
     - velocity zero, `falling = false`;
     - the remaining parts are dropped.
   - **c. Ceiling.** Otherwise, if `d.z > 0` and `(c.x, c.y, c.z + hz + d.z)` is blocked: a ceiling contact with closing speed `v1.z`, `v1.z` = 0, and the remaining parts move 0 in z.
   - **d. Move.** Otherwise `c.z += d.z`.
3. If no floor exists in any part (no layer and no solid under the column), the deployable is not moved below that part; it stops where it is: `falling = false`, velocity zero, no contact. Maps have a layer under the play area, so this only guards a hole.
4. **Blocked point:** `pointInSolidColumn(map, p)` or `structureContainsPoint(s, p)` for a map structure or an other-solid.
5. **Rounding:** the centre is rounded to whole mm (`llround` per axis). A still-falling velocity is stored as `v1` with zeroed axes, rounded per axis to whole mm/s.
6. **Damage:** demand = Σ `contactHitpoints(deployableMass(d), 0.0, w)` over this tick's contacts (restitution 0: it does not bounce). `removed = min(hitpoints, contactArmorHitpoints(demand))`, and `hitpoints −= removed`. The shield is not touched (as an agent's armor). `last_damage = now` when removed > 0.
7. No event is emitted. The prune names killer 0 for a turret destroyed by its landing, the environmental killer of the bounds cull.

**Numbers, from the rule** (κ = 1/16, m = hp_max / 5, e = 0):
- Damage at closing speed w is `llround(hp_max · (w − 15 m/s) / 80 m/s)`, which is the same share of `hitpoints_max` for every kind.
- A turret (protector or marker) loses all its hitpoints at w ≥ 95 m/s. That is just under the terminal 99 m/s, so in practice only with a fast-diving placer.
- A mine (hp 1) explodes when demand ≥ 0.5, i.e. w ≥ 55 m/s, about 185 m of fall from rest. These heights come from the continuous formula `h = ln(1/(1 − w²/v_t²)) / (2c)`, not from a probe; the tests use velocities, not heights.
- A 100 m fall from rest lands at about 42 m/s, about 34 % of a turret's hitpoints.

### `stepWorld` (`physics/world_step.cpp`)

**Fall pass**, right before the protector pass. In vector order, for every deployable with `hitpoints > 0 && live.falling`:
- other-solids = `deployableSolid(e)` of every other deployable with `hitpoints > 0`, at its current centre; earlier ones have already moved this tick;
- `d = stepDeployableFall(d, map, other_solids, next.tick, dt).next`.

A deployable placed this tick takes its first fall step the same tick.

**Downstream passes:**
- The protector and marker passes add `|| turret.live.falling` to their skip test.
- The mine pass is unchanged, so falling mines are stepped (Decision 3).
- A mine zeroed by its landing explodes in the mine-chain pass at its landed centre, owned by its placer, like any mine zeroed by damage.
- The bounds cull is unchanged, so a deployable that flies out of the play area is culled.

`world_state.hpp`'s `stepWorld` order doc gets one sentence after the placement sentence (l. ~140-150): "a placement whose `deployPlacement(...).falls` is true starts `falling` with the placer's velocity; the fall pass (`stepDeployableFall`, physics/deployable_fall.hpp) runs over every falling live deployable in vector order before the protector pass, and falling turrets skip the protector and marker passes."

### State and wire

- `unbound/state/deployable.hpp` `DeployableLive` gets, after `tracked_agent`:
  - `bool falling = false;` with the comment: "Whether the deployable is still in flight after its placement; see stepDeployableFall. A falling turret does not track, fire or mark; a falling mine is stepped by stepMine as on the ground."
  - `Vec3<ExactSpeed> fall_velocity{};` with the comment: "The flight velocity while `falling`, zero otherwise."
  - It needs `unbound/common/units.hpp`, already included.
- `DeployableSpawn` brief: "... never changed by a step, except `center`, which follows the flight while `live.falling` (stepDeployableFall)." The `center` field comment says the same.
- `DeployableState` `\detail`: add "`center` moves only while `live.falling`."
- The `stepMine` `\detail` phrase "(`k_mine_arm_delay_ns` after it lands)" becomes "(`k_mine_arm_delay_ns` after it is placed or settles; a falling mine counts down and is stepped in flight)".
- Wire: `putDeployable` appends `putBool(falling)` and then `putVel(fall_velocity)` after `tracked_agent`. `getDeployable` reads them back and throws:
  - `"deserialize: bad deployable falling"` for a byte other than 0/1;
  - `"deserialize: bad deployable fall_velocity"` for a non-zero velocity with `falling` false.
- `k_snapshot_format_version` 83 → 84. If another plan bumps it first, the next free number at merge.

### Public API sketch

```cpp
// src/unbound/physics/deployable_step.hpp

/// \brief Where a placement puts a deployable and whether it starts in flight.
struct DeployPlacement {
    Vec3Point<ExactLength> center;  ///< the placed centre (int mm)
    bool falls = false;             ///< true: the deployable starts falling (stepDeployableFall)
};

/// \brief Where the arm puts a placed deployable of `kind`, and whether it falls: along the
///   horizontal aim from the placer's capsule centre (`aim_target`, else `view_yaw` when the aim
///   has no horizontal part), at a reach clamped to [suit radius + half extent +
///   k_deploy_clearance_mm, k_deploy_reach_max_mm]; the centre sits half the kind's height above
///   the height chosen below.
/// \detail A downward clearanceAlong cast from k_deploy_probe_up_mm above the placer's feet (range
///   k_deploy_probe_range_mm, step k_deploy_probe_step_mm) finds the ground at the spot: its first
///   solid sample. Then, with feet_z the placer's feet height:
///   - start sample already solid (the spot is inside a wall or structure): feet_z, no fall;
///   - ground found and the placer `grounded`: the ground, no fall;
///   - ground found, placer airborne, ground at or above feet_z: the ground, no fall;
///   - ground found below feet_z with the placer airborne, or no ground within the cast (any
///     placer): feet_z, and `falls` is true.
///   Deployables are not ground here (map solids only). Pure; int-mm centre.
/// \todo ISSUE 26-10-01-06 No feedback for a refused deployable placement
/// \todo ISSUE 26-10-01-19 Marker/turret test and script nits
[[nodiscard]] DeployPlacement deployPlacement(PlayerState const& placer,
                                              Vec3Point<ExactLength> aim_target,
                                              std::uint16_t view_yaw, GameMap const& map,
                                              DeployableKind kind);

// src/unbound/physics/action_gate.hpp, placementLaunchBasis brief: "`origin` =
//   `deployPlacement(author, aim_target, view_yaw, map, kind).center` (the placed centre) ..."

// src/unbound/physics/deployable_fall.hpp (new)

/// \brief Armor hitpoints per kg of a deployable, as every suit row's armor / mass: a deployable's
///   mass is its hitpoints_max over this, so a landing costs it the same share of its hitpoints a
///   suit's landing at the same closing speed costs the suit.
inline constexpr double k_deployable_hitpoints_per_kg = 5.0;

/// \brief Air drag coefficient of a falling deployable: the grenade body's, which is also the
///   medium suit's (engineering; terminal speed sqrt(k_gravity / this), about 99 m/s).
inline constexpr PerMilliMeterF64 k_deployable_air_drag = weapon::k_grenade_air_drag;

/// \brief Longest straight piece a fall step moves before it tests the map again (engineering:
///   the placement cast's k_deploy_probe_step_mm).
inline constexpr double k_deployable_fall_substep_mm = 50.0;

/// \brief The mass of `d` for its contact damage: `d.spawn.hitpoints_max /
///   k_deployable_hitpoints_per_kg` kg.
/// \pre `d.spawn.hitpoints_max >= 1` (a DeployableState invariant). Pure.
[[nodiscard]] KilogramF64 deployableMass(DeployableState const& d);

/// \brief One fall step's result: the deployable and the hitpoints its contacts removed.
struct DeployableFallTick {
    DeployableState next;
    std::int32_t contact_hitpoints = 0;  ///< hitpoints removed this tick, >= 0
};

/// \brief One tick of flight for a falling deployable: gravity, air drag, walls, ceilings, and
///   the landing on the floor below, with the contact damage of every surface it meets.
/// \pre `dt > 0`; `map` passes validateLayerOrder; `other_solids` holds the boxes of the other
///   live deployables (never `d`'s own).
/// \detail A deployable with `!d.live.falling` is returned unchanged, 0 removed. Otherwise, with
///   centre c, bottom b = c.z - half_extents.z and velocity v (mm/s):
///   1. v1 = v + (-k_gravity on z + airDragAccel(k_deployable_air_drag, v)) * dt; the move is
///      v1 * dt, cut into n = max(1, ceil(|move| / k_deployable_fall_substep_mm)) equal parts d,
///      applied in order.
///   2. Per part, horizontal: when (c.x + d.x, c.y + d.y, c.z) is blocked, x alone and then y
///      alone are tried from c; an axis that stays blocked is a wall contact at closing speed
///      |v1 on that axis| (once per axis per tick), that component of v1 becomes 0 and no later
///      part moves along it.
///   3. Per part, floor: f = the highest of floorUnder(map, c.x, c.y, b) and the top of every map
///      structure or `other_solids` box whose column span at (c.x, c.y) lies wholly at or below
///      b. When f exists and b + d.z <= f, it lands: c.z = f + half_extents.z, a landing contact
///      at closing speed max(0, -v1.z), `falling` false, `fall_velocity` zero, no later part.
///      With no f at all it stops where it is: `falling` false, velocity zero, no contact.
///   4. Per part, otherwise: when d.z > 0 and (c.x, c.y, c.z + half_extents.z + d.z) is blocked, a
///      ceiling contact at closing speed v1.z, v1.z becomes 0 and no later part moves in z; else
///      c.z += d.z.
///   Blocked: pointInSolidColumn, or inside a map structure or an `other_solids` box
///   (structureContainsPoint). The centre is rounded to whole mm per axis; while still falling,
///   `fall_velocity` is v1 (with the zeroed axes) rounded per axis to whole mm/s (llround).
///   Damage: demand = the sum over this tick's contacts of contactHitpoints(deployableMass(d),
///   0, closing speed); removed = min(hitpoints, contactArmorHitpoints(demand)) comes off
///   `hitpoints` directly (the shield is untouched); `last_damage = now` when removed > 0. So a
///   contact at or below k_contact_safe_speed costs nothing, and at a given closing speed every
///   kind loses the same share of hitpoints_max (up to rounding). Every field not named here is
///   copied. Emits nothing. Pure.
[[nodiscard]] DeployableFallTick stepDeployableFall(DeployableState const& d, GameMap const& map,
                                                    std::span<StructurePrimitive const> other_solids,
                                                    TickPoint now, NanosecondI64 dt);

// unbound/state/deployable.hpp, DeployableLive (new, after tracked_agent):
/// Whether the deployable is still in flight after its placement; see stepDeployableFall
/// (physics/deployable_fall.hpp). A falling turret does not track, fire or mark; a falling mine is
/// stepped by stepMine as on the ground.
bool falling = false;
/// The flight velocity while `falling`, zero otherwise.
Vec3<ExactSpeed> fall_velocity{};

// src/unbound/sync/serialization.hpp: k_snapshot_format_version = 84; the putSnapshot /
// getSnapshot docs list for a deployable record "... tracked_agent, u8 falling (0/1), vel
// fall_velocity"; decode throws for falling > 1 or a non-zero fall_velocity with falling 0.
```

### Blast radius

| Header | Target | rdeps (of ~1650) |
|---|---|---|
| `unbound/state/deployable.hpp` | `//unbound/state:deployable` | 580 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 191 |
| `src/unbound/physics/deployable_step.hpp`, `action_gate.hpp` (doc), `world_state.hpp` (doc), new `deployable_fall.hpp` | `//src/unbound/physics:sim` | 302 |

The state header is step 1 alone: two defaulted fields and comments, API-stable. Changed files:
- state header;
- `serialization.{hpp,cpp}`;
- `deployable_fall.{hpp,cpp}` (new);
- `deployable_step.{hpp,cpp}`;
- `action_gate.{hpp,cpp}`;
- `world_step.cpp`, `world_state.hpp`;
- `physics/BUILD.bazel`;
- `kernel_identity_test.cc`.

That is 13 files, about 3 modules (state, sync, physics), about 100 coder turns. It is at the size limit because several of the edits are one-liners. The state and wire part could be split off, but it would leave a field no one sets, so it stays in this plan as steps 1-2.

### Derived data

- Snapshot format 83 → 84. The replay header stores the snapshot version, so recordings are invalidated (no replay-format bump).
- Kernel identity: the version byte is hashed (STATUS l. 26), so `k_kernel_identity_hash` and `k_ski_lock_identity_hash` change. Step 2 rewrites both. STATUS's version block is the orchestrator's.
- Tests pinning the instant landing (listed in "Current state") are the tester's to replace. The coder deletes `deploy_drop_smoke_test.cc` and its BUILD block in step 4, so the tree stays green; the tester writes the replacement.
- Baked maps, hold tables, layouts: none.

## Acceptance criteria

1. A protector, marker and mine placed with the placer airborne (feet more than 4 m above flat ground) start with `falling` true, `fall_velocity` equal to the placer's velocity and the centre at feet height + half height. Each comes to rest on the ground (`falling` false, centre z = ground + half height) after enough ticks.
2. A grounded placer whose cast hits gets the same centre as before this plan and `falling` false (every kind except `k_box`).
3. A placer standing at a cliff edge with the spot beyond it (cast miss) gets a falling deployable.
4. A falling deployable that lands with a closing speed at or below 15 m/s loses no hitpoints. Faster, it loses `contactArmorHitpoints(contactHitpoints(deployableMass, 0, w))` and its shield is unchanged.
5. A falling mine whose landing closing speed is well above 55 m/s is destroyed and explodes that tick at its landed centre (an `ExplosionEvent` owned by its placer). Well below, it survives.
6. A falling turret neither fires (no protector `FireEvent`) nor marks (`marked_agent` and `tracked_agent` empty) until it has landed.
7. A falling mine whose arming timer has run out detonates on contact with an agent in flight.
8. A deployable placed with horizontal speed toward a wall stops at the wall (its centre never ends inside map solid or a structure) and keeps falling to the floor.
9. The snapshot round-trips `falling` and `fall_velocity`, and decode rejects falling = 2 and a velocity without `falling`.
10. `k_snapshot_format_version` is 84 (or the next free), the kernel hashes are rewritten in the same commit, and the merge gates pass.

## Test contract

- **`deployPlacement`:**
  - Classes: the five table rows. For each, centre z and `falls`, named through the rule (ground + half height, or feet + half height).
  - Every kind except `k_box`.
  - Boundary: an airborne placer whose ground sits exactly at feet_z gives the ground and no fall; ground 1 mm below feet_z falls.
  - `grounded` placer with the cast hit: identical to the pre-plan centre.
- **`deployableMass`:** equals `hitpoints_max / k_deployable_hitpoints_per_kg` for each kind's placed state. Ratios between kinds follow their `hitpoints_max`; don't test literal kilograms.
- **`stepDeployableFall`** (flat map, a slope, a box structure, a region slab with a cave, other-solids):
  - not falling: unchanged, 0 removed;
  - free fall from rest high up: z decreases, velocity z becomes more negative every tick, and the speed never exceeds `sqrt(k_gravity / k_deployable_air_drag)`;
  - horizontal velocity decays (drag), sign unchanged while in flight;
  - landing on flat ground: centre z = ground + half height exactly, `falling` false, velocity zero, never below the floor in any tick;
  - landing within one tick from a bottom 1 mm above the floor, with set velocities:
    - closing speed under 15 m/s: 0 removed;
    - above: removed equals `contactArmorHitpoints(contactHitpoints(deployableMass(d), 0, w))`, where w is the landing closing speed recomputed from the rule (v + g·dt plus drag for one tick). Assert through a value 1 m/s inside and outside the 15 m/s boundary, not equality to a literal;
  - mine: a landing at 50 m/s survives, at 60 m/s hitpoints 0. The boundary is 55 m/s, so test each side with margin for the one-tick velocity change;
  - shield unchanged; `last_damage` set only when removed > 0;
  - lands on a structure top below it, on an other-solid's top, on a cave floor under a slab (not the slab top), and on the terrain under a structure that overhangs the column;
  - a structure wall: oblique flight slides along it (the other axis keeps moving), head-on stops that axis; the wall contact damages at the axis speed;
  - rising (positive v.z) under a ceiling: stops in z, ceiling contact, then falls;
  - no floor at all: stops, `falling` false, 0 removed;
  - a start whose bottom is below the floor top (inside a hill): lands on the top the same tick.
- **Serialization:** round-trip of a falling and a resting deployable; decode errors for falling byte 2 and for a non-zero `fall_velocity` with `falling` false.
- **`stepWorld`:**
  - airborne protector placement: `falling` and velocity as the placer's on the placement tick; no protector `FireEvent` while falling with a hostile large round in range; fires after landing;
  - marker likewise for `tracked_agent`;
  - a mine dropped with a downward speed far above 55 m/s close above the ground: one `ExplosionEvent` from it, the mine pruned;
  - a falling turret pruned by its landing yields `DeployableDestroyedEvent{killer 0}`;
  - a falling mine leaving the play bounds is culled without a blast (existing rule).
- **Smoke** (replaces `deploy_drop_smoke_test.cc`): through `stepWorld` on `flatGroundMap`, an agent with feet about 20 m above the ground and some horizontal speed places a ground mine. The mine lands ahead of the spot (displaced along the placer's horizontal velocity), alive. After `k_mine_arm_delay_ns` from placement, a walking agent entering the capture radius sets it off.
- Do not test:
  - the values 5, 1e-6 and 50 (use the constants);
  - substep counts;
  - fall heights (185 m, 100 m) or literal damage numbers;
  - the axis order beyond the observable slide.

## Playtest steps

P-MOD-85 (`./play` local, then `./play --host` with one client for step c):
- a. Light suit with land mines. Jet straight up 30 m or more and place a mine.
  - Correct: it drops, visibly accelerating, and lands on the ground below.
  - Wrong: it hangs in the air, or appears on the ground at once.
  - Then jet much higher (a long climb, or off the top of a tall map) and drop one: it may explode on landing.
- b. Heavy with a protector. Ski fast and jump off a ridge; place it mid-air.
  - Correct: it flies forward along your path while falling, lands, and its body shows red damage; it starts tracking only after landing.
  - Repeat with the marker turret: no beam until it has landed.
- c. On the hosted client, watch the host place a mine in flight.
  - Correct: the client sees a smooth fall.
  - Wrong: it jumps in steps of the snapshot rate.
- d. Place a mine while flying toward a cliff wall. It stops at the wall and drops down along it, never inside the rock.

## Sequencing

1. `unbound/state/deployable.hpp`: the two `DeployableLive` fields and the spawn, centre and `\detail` comments. Green alone (defaulted fields).
2. `sync/serialization.{hpp,cpp}`: wire fields, decode checks, version 84. Kernel identity hashes rewritten from the failing test's output (`physics/kernel_identity_test.cc`).
3. `physics/deployable_fall.{hpp,cpp}` and their `srcs`/`hdrs` in `//src/unbound/physics:sim` (the deps `world:floor_under`, `world:structure_section`, `world:structure_contains` and `world:volume_sample` are already there). Builds and is not called yet.
4. `physics/deployable_step.{hpp,cpp}` (`DeployPlacement`, the new rule, `floorBelowMm` removed), `action_gate.{hpp,cpp}` (`.center`), `world_step.cpp` (falling placement, fall pass, turret skips), `world_state.hpp` doc, and `stepMine`'s doc phrase. Delete `deploy_drop_smoke_test.cc` and its BUILD block, and update the existing `DeployPlacementTest` call sites to `.center` so the tree compiles. Rewrite the kernel hashes again if their test fails.

Steps 1-2 touch shared headers; don't run beside another plan that edits `unbound/state/deployable.hpp`, `sync/serialization.*` or `physics/world_step.cpp`.

## For the orchestrator

- This replaces the instant landing that PLAN-deploy-drop landed. P-MOD-84 is superseded by P-MOD-85 when this lands.
- `docs/status/` (deployables, in `combat.md` or wherever placement is described): placed deployables fall with the placer's velocity, take landing damage, and turrets are inert while falling. Snapshot 84 and the new hashes go in STATUS's version block.
- Follow-up for Benjamin, not filed as an issue here: `DeployableSpawn::center` now moves while a deployable falls, which bends the spawn/live split. Moving `center` into `DeployableLive` is a mechanical rename across about 50 files (14 sources, 35 tests) and needs a plan of its own.
- P-MOD-85 is the next free MOD id at `018b7dc`.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete; `\pre` on `stepDeployableFall` and `deployableMass`.
- [x] Numbers: mass from 5 hp/kg (suit table), drag 1e-6 / mm (`k_grenade_air_drag` = medium suit), g 9810 mm/s², κ 1/16, safe speed 15 m/s; mine 55 m/s and turret 95 m/s recomputed from `contactHitpoints` with e = 0.
- [x] Current-state claims cited from code at `018b7dc`.
- [ ] Probe: none run. The fall heights quoted (about 185 m, about 42 m/s at 100 m) are from the continuous drag formula. The tests use velocities, and the playtest heights are approximate.
- [x] P-MOD-85 free; ISSUE ids named exist.
- [x] No new dependency edge (every `world:` dep is already on `physics:sim`).
- [x] Blast radius filled in; the state header is step 1 alone; 13 files, at the limit, kept together on purpose (see Blast radius).
- [x] `stepWorld` stays pure and deterministic: double arithmetic over map data, rounded to int mm and mm/s state.
- [x] Criteria and test contract cover every In line.
- [x] Open questions empty.
