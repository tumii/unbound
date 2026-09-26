# PLAN-flag-hit-volume-and-mass: a 10 kg flag that is nudged, not catapulted, and can be hit

Status: ready
High pair: no
Backlog source: docs/backlog/NEXT--0--misc-findings-housekeeping.md
Concept sources: csvs/unbound - gunplay.csv row "(vft) take the flag from me,you can throw the flag like a grenade, making (e)-sport passes possible"; csvs/unbound - weapons - public summary.csv row "grappling hook ... only clamps to 'hard' materials (this includes players and flags)"; developer decisions PLAN-flag-physics-2 (2026-09-19, impulse scale 0.1) and 2026-09-26 (this plan).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

The backlog lines this plan answers, quoted:

> * flag has too much air-resistance/drag, shall be reduced by 20% <- that was pre-refactor
> => now is a projectile and flies much too far, esp. unearthing leads to catapulting it rather than nudging it. reduce mass to 10kg again for better throw and overall "realism" of sim values.
> => we might need the "10%" rule after all for the impulse transmitted
> => finally, hit zone seems too small, may be increased to a cylinder where the whole model fits into, or better a two-part collision shape: flag above as rectangle and pole additionally below as cylinder!

(The draft's "stuck mid-air" and "disc ricochet" lines are PLAN-projectile-pair-contacts, which must be merged first.)

## Precondition: runs after PLAN-client-actions and PLAN-projectile-pair-contacts

**Step 0:** on that `main`, re-read `physics/projectile.hpp` (the rewritten pair `\detail`, `triggersOnProjectileContact`), `physics/flag.hpp`, `physics/flag_step.hpp`, `physics/explosion.hpp` and `physics/world_step.cpp`, and map every name below. Record the mapping in the first commit message if any moved.

## Goal

The flag goes back to its pre-refactor feel: a 10 kg body that receives a tenth of the impulse a projectile of its mass would. A blast beside a dropped flag nudges it a few metres instead of launching it across the map, and a thrown flag carries further (the throw does the same work on a lighter body). Players can actually hit the flag: its hit volume becomes the drawn pole plus the drawn patch. Previously it was a 40 mm sphere at the pole's foot.

## Scope

- In:
  1. The `k_flag` projectile body's mass becomes 10 kg. Air drag stays unchanged (developer 2026-09-26: the "−20 % drag" line predates the refactor and is superseded by "flies much too far").
  2. `k_flag_impulse_scale = 0.1` scales every velocity change a flag receives from a projectile or a blast: the blast push on a flying flag round, the summed unearthing push on a planted flag, and the pair-pass velocity change of a flying flag round.
  3. The two-part flag hit volume (pole cylinder and patch box) and a swept-sphere test against it.
  4. A flying flag round meets other rounds through that volume in the pair pass.
  5. A planted (`k_dropped`) flag's volume is a static obstacle for flying rounds: triggering rounds end on it, bouncing rounds bounce off it. It is never moved by a direct hit (only blasts unearth it).
- Out (non-goals):
  - Home (`k_home`) and carried flags get no hit volume. The flag's terrain and wall collision body stays the pole sphere (the cloth-into-wall clip, ISSUES "Flag-as-projectile leftovers" (a), stays open).
  - No speed cap (the pre-refactor 20 m/s `k_flag_hit_max_delta_mm_s` stays deleted: no caps without the developer's word).
  - The grapple pull, the conc and in-place drops and the throw keep their own speeds (no scale). Protectors still ignore flags (run log D10).
  - Flag-vs-flag contact: two flag rounds never interact.

## Current state

- `unbound/common/weapon/projectiles.hpp`: `k_flag` row, `radius = 40 mm` (static_asserted equal to `physics/flag.hpp` `k_flag_pole_radius_mm`), `mass = 20 kg`, `restitution = 0`, `air_drag = 2e-5 / mm`.
- `src/unbound/physics/flag.hpp`: pole height `k_flag_pole_height_mm` (3 m), patch `k_flag_patch_mm` (1 m), `k_flag_patch_half_thickness_mm` (20 mm), `k_flag_com_height_mm`, unearth thresholds, `flagThrowSpeed()` (∝ `sqrt(grenade mass / flag mass)`), `flagCarryVelocityCorrection` (share `m / (suit + m)`). Both derived functions follow the mass automatically.
- `src/unbound/physics/flag_pose.hpp`: `flagPoseAt(base)` is upright with `tbar_axis = (1, 0, 0)`. `patch_center` sits `k_flag_patch_mm / 2` below `pole_top`, on the pole axis. A free or planted flag is always drawn with this pose.
- `src/unbound/physics/flag_step.hpp`: `launchFlagProjectile` (round centre = pole base + `(0, 0, r)`; its `\detail` says "with no scale and no cap"), `unearthPlantedFlags` (unscaled push summed at the centre of mass), `advanceFlags`.
- `src/unbound/physics/explosion.hpp` `applyExplosionForce`: pushes every `k_free` round without a countdown by `impulse / mass`, unscaled.
- Pre-refactor constants, for reference (git `e1e1de1^1:src/unbound/physics/flag.hpp`): `k_flag_mass_kg = 10`, `k_flag_explosion_impulse_scale = 0.1`, `k_flag_direct_hit_scale = 0.1`.
- `src/unbound/physics/collision.hpp`: `sweptSphereCapsuleOverlap` (moving capsule endpoints), `capsuleBoxOverlap`, `chooseSweepSubstepCount`, `resolveBodyCollision`, `sweptSphereAabb`.

## Design

Files: `unbound/common/weapon/projectiles.hpp` (mass), `physics/flag.hpp` (`k_flag_impulse_scale`), new `physics/flag_hit_volume.{hpp,cpp}` in `:sim` (it needs `collision.hpp`; add to the `:sim` target and give it `//unbound/common` deps as the neighbours have), `physics/projectile.{hpp,cpp}`, `physics/explosion.cpp`, `physics/flag_step.{hpp,cpp}`, `physics/world_step.cpp`. No new package edge. No wire or format change (mass and scale are not on the wire).

### Numbers

| Name | Value | Source |
|---|---|---|
| `k_flag` mass | 10 kg | backlog "reduce mass to 10kg again"; pre-refactor `k_flag_mass_kg` |
| `k_flag_impulse_scale` | 0.1 | backlog "the 10% rule"; pre-refactor `k_flag_explosion_impulse_scale` and `k_flag_direct_hit_scale` (PLAN-flag-physics-2, developer 2026-09-19) |
| pole | radius `k_flag_pole_radius_mm`, from pole base up `k_flag_pole_height_mm` | existing flag geometry |
| patch | box centred at `flagPoseAt(base).patch_center`, half extents `(k_flag_patch_mm / 2, k_flag_patch_half_thickness_mm, k_flag_patch_mm / 2)`, yaw 0 | existing flag geometry (what both renderers draw) |

### Scale placement

- `applyExplosionForce`: a pushed round whose body is `k_flag` gets `k_flag_impulse_scale ×` the velocity change the formula gives it.
- `unearthPlantedFlags`: the per-blast term is multiplied by `k_flag_impulse_scale` before summing. The thresholds are compared against the scaled sum and are unchanged.
- Pair pass (flying flag round `F` with another round `O`): compute the outcome exactly as PLAN-projectile-pair-contacts specifies, with `F`'s body mass. Then `F`'s new velocity is `v_F + k_flag_impulse_scale × (v_F_computed − v_F)`. `O`'s outcome is not scaled.

### Hit volume

`flagHitVolume(pole_base)` builds the pole capsule (bottom = base, top = base + `(0, 0, k_flag_pole_height_mm)`, radius `k_flag_pole_radius_mm`) and the patch `StructurePrimitive` (`k_box`, values above). `sweptSphereFlagHit` sweeps a sphere against the volume while the pole base moves linearly from `base_start` to `base_end`. The pole part is `sweptSphereCapsuleOverlap` with the moving endpoints. The patch part substeps exactly as `sweptSphereCapsuleOverlap` does (`chooseSweepSubstepCount` on the relative displacement): at each `t` it tests `capsuleBoxOverlap` with a degenerate capsule (bottom == top == the sphere centre at `t`) against the patch at the interpolated base. The earlier `hit_t` wins, and the pole wins a tie. The normal points from the flag toward the sphere.

### Pair pass with a flying flag round

In `resolveProjectileCollisions`, a flag round (body `k_flag`) gets a broad-phase box that encloses its hit volume at both its prev and current pole base (pole base = round centre − `(0, 0, r)`). For a pair of exactly one flag round and one other round, the narrow phase is `sweptSphereFlagHit(other.prev, other.pos, other.radius, flag base prev, flag base now)` instead of sphere-sphere. The outcome rules are PLAN-projectile-pair-contacts' (the flag always continues, since `k_landing` does not trigger), with the scale above. A pair containing a flag round gets **no end-of-tick separation push**: a bouncing partner separates through its own velocity, and neither round is ever rewound. Flag-flag pairs are skipped.

### Planted flags as static obstacles

`resolveProjectileCollisions` gains a trailing parameter `std::span<FlagState const> flags = {}`. `stepWorld` passes `next.flags`. After the pair pass, every round that is `k_free`, not `should_despawn`, not loose, and not a flag round is tested against every flag with `phase == k_dropped` (`sweptSphereFlagHit` with `base_start == base_end == flag.position`). Take the earliest hit over all such flags:

- If the round `triggersOnProjectileContact`: it moves to its `hit_t` position and despawns.
- Otherwise it moves to its `hit_t` position, and its velocity reflects off the contact normal with its own body restitution (`v − (1 + e)(v·n) n`). At restitution 0 only the into-normal component is removed. This is the one place a continuing round is placed at the contact point: the obstacle is static and the reflected velocity points away, so it cannot freeze.
- The flag is never modified by this pass (a planted flag ignores direct hits; blasts unearth it through `unearthPlantedFlags`).

### Public API sketch

```cpp
// physics/flag.hpp
/// \brief Fraction of the velocity change a projectile or a blast would give a free body of the
///   flag's mass that the flag actually receives (developer 2026-09-26, "the 10% rule"; the
///   pre-refactor scales of PLAN-flag-physics-2). Read by `applyExplosionForce` (flying flag),
///   `unearthPlantedFlags` (planted flag) and `resolveProjectileCollisions` (pair pass).
inline constexpr double k_flag_impulse_scale = 0.1;

// physics/flag_hit_volume.hpp  (:sim)
/// \brief The volume projectiles hit on a free or planted flag standing at pole base `base`:
///   the pole as a capsule and the patch as a box, matching `flagPoseAt(base)`.
struct FlagHitVolume {
    Vec3<Length> pole_bottom;      ///< `base`
    Vec3<Length> pole_top;         ///< `base + (0, 0, k_flag_pole_height_mm)`
    Length pole_radius;            ///< `k_flag_pole_radius_mm`
    StructurePrimitive patch;      ///< `k_box`, centre `flagPoseAt(base).patch_center`, half
                                   ///< extents (patch/2, k_flag_patch_half_thickness_mm, patch/2), yaw 0
};
/// \brief `base`'s flag hit volume (see FlagHitVolume). Pure.
[[nodiscard]] FlagHitVolume flagHitVolume(Vec3<Length> const& base);

/// \brief The first contact of a sphere sweeping `sphere_start -> sphere_end` with a flag whose
///   pole base moves linearly `base_start -> base_end` over the same tick.
struct FlagContact {
    double hit_t = 0.0;        ///< in [0, 1] along both motions; 0 when overlapping at the start
    Vec3<double> normal;       ///< unit, from the flag toward the sphere
};
/// \pre `radius > 0`.
/// \detail Pole: `sweptSphereCapsuleOverlap` against the moving pole capsule. Patch: substepped
///   like that function (`chooseSweepSubstepCount` on the relative displacement), each sample a
///   degenerate-capsule `capsuleBoxOverlap` against the patch at the interpolated base. Returns
///   the earlier contact (the pole on a tie), nullopt when neither part is touched. A sphere
///   passing beside the pole below the patch, or beside the patch farther than `radius` from
///   its faces, does not hit. Pure.
[[nodiscard]] std::optional<FlagContact> sweptSphereFlagHit(
    Vec3<Length> const& sphere_start, Vec3<Length> const& sphere_end, Length radius,
    Vec3<Length> const& base_start, Vec3<Length> const& base_end);

// physics/projectile.hpp: resolveProjectileCollisions gains a trailing parameter
void resolveProjectileCollisions(std::vector<PlayerState>* agents, TickPoint now,
                                 std::vector<ProjectileState>* projectiles,
                                 std::vector<DamageEvent>* damage_out = nullptr,
                                 bool friendly_fire = false,
                                 std::vector<AttachEvent>* attach_out = nullptr,
                                 std::span<FlagState const> flags = {});
```

Doxygen changes the tester relies on (write them into the headers):
- `resolveProjectileCollisions` `\detail`, flag paragraph (replacing today's `k_landing` pair sentence): "A flag round (body `k_flag`) meets another round through `sweptSphereFlagHit` (its pole base = centre − (0, 0, r)), not sphere-sphere; the outcome follows the pair rule above, and the flag round's own velocity change is multiplied by `k_flag_impulse_scale`; no end-of-tick separation push for a pair with a flag round; two flag rounds never interact. After the pair pass, every `k_free`, non-despawning, non-loose, non-flag round is swept against every `flags` element with `phase == k_dropped` (static, base `flag.position`): at the earliest contact a round with `triggersOnProjectileContact` moves to its contact position and despawns; any other moves to its contact position with its velocity reflected about the contact normal at its body's restitution. `flags` is never modified; other phases have no volume."
- `applyExplosionForce` `\detail`: "a pushed round whose body is `k_flag` receives `k_flag_impulse_scale` times the formula's velocity change."
- `unearthPlantedFlags` `\brief`: the per-blast term gains the factor `k_flag_impulse_scale` (thresholds compare against the scaled sum).
- `launchFlagProjectile` `\detail`: "with no scale and no cap" becomes "scaled by `k_flag_impulse_scale`, no cap; a planted flag is an obstacle (see `resolveProjectileCollisions`)".

## Acceptance criteria

1. The `k_flag` body mass is 10 kg; `flagThrowSpeed()` and `flagCarryVelocityCorrection` follow it without code changes to their formulas.
2. For every blast weapon (every row with a `weapon::Explosion`), a flying flag round's blast velocity change equals `k_flag_impulse_scale` times the unscaled formula; a planted flag unearths iff the scaled sum meets both thresholds.
3. A flying flag round's pair-pass velocity change is `k_flag_impulse_scale` times the unscaled outcome, and its partner's outcome is unscaled.
4. `flagHitVolume` and `sweptSphereFlagHit` behave per their Doxygen.
5. A disc aimed at a planted flag's patch (well above the pole's foot) explodes at the patch; a bouncing grenade bounces off a planted flag; a bullet ends on it; the planted flag's state is unchanged by all three.
6. A flying flag round is hit by a round passing through its patch height.
7. `bazel test //...` green after every step; dependency check unchanged.

## Test contract

Rules: relations only; name `k_flag_impulse_scale`, the geometry constants in `flag.hpp` by name, the `weapon::Explosion` fields by name. Do not test the mass literal or restitution values, and do not pin exact post-bounce velocities beyond the stated reflection formula.

- `flagHitVolume(base)`: `pole_bottom == base`; `pole_top - pole_bottom == (0, 0, k_flag_pole_height_mm)`; `pole_radius == k_flag_pole_radius_mm`; patch centre x/y equal the base's; patch top (`centre.z + half_z`) equals `pole_top.z`; half extents equal `(k_flag_patch_mm/2, k_flag_patch_half_thickness_mm, k_flag_patch_mm/2)`; kind `k_box`, yaw 0. Check at two different bases (translation invariance).
- `sweptSphereFlagHit`, static flag (`base_start == base_end`):
  - a sphere moving along +y through the patch centre height at the patch's x centre → hit, normal `(0, -1, 0)` for a sphere coming from -y;
  - a sphere moving along +x through the pole below the patch → hit, normal roughly `-x`;
  - a sphere passing below the patch at x beyond `pole_radius + radius` from the axis → no hit;
  - a sphere passing beside the patch at y beyond `k_flag_patch_half_thickness_mm + radius`, or at x beyond `k_flag_patch_mm/2 + radius` → no hit;
  - a sphere crossing both the patch region and the pole → the smaller `hit_t` is returned;
  - a sphere already overlapping at the start → `hit_t == 0`.
  - Moving flag with a stationary sphere placed on its path at patch height → hit (relative motion).
- `applyExplosionForce`: a flying flag round (from `launchFlagProjectile`) and a blast at a known offset inside the radius; the flag round's Δv equals `k_flag_impulse_scale × peak_impulse × push/100 × (1 − d/radius) / flag mass` along the direction from the blast (mass from `weapon::describe(ProjectileType::k_flag)`). Parameterise over every weapon row with an Explosion.
- `unearthPlantedFlags`: a planted flag and one blast positioned so the **unscaled** sum meets both thresholds but the scaled sum does not → flag stays `k_dropped`; a blast close enough that the scaled sum meets both → `k_flying` with velocity equal to the scaled sum (rounded to mm/s).
- `resolveProjectileCollisions`:
  - flying flag + bullet hitting its patch: the bullet despawns; the flag's Δv equals `k_flag_impulse_scale ×` the flag's change from `resolveBodyCollision` (restitution 0) on copies with the same normal (compute the normal from `sweptSphereFlagHit`);
  - flying flag + disc through the patch: the disc despawns at its contact position;
  - flying flag + bouncy grenade in its bounce window: neither despawns; neither position equals its `prev_position` unless it entered so;
  - planted flag (`flags` contains a `k_dropped` flag) + disc through the patch: the disc despawns at its contact position; `flags` unchanged;
  - planted flag + bouncy grenade in window: not despawned, placed at the contact point, velocity equals the reflection formula with the grenade body's restitution;
  - planted flag + bullet: the bullet despawns;
  - flag in `k_home` or `k_carried` phase in `flags`: a disc crossing where its volume would be is unaffected by it;
  - two flag rounds overlapping: nothing changes.
- Smoke (through `stepWorld`): a planted flag on flat ground and a disc fired horizontally at patch-centre height from 20 m. Within the ticks until contact, an `ExplosionEvent` of the disc lies within the flag volume's AABB grown by the disc's radius; on the following tick the flag is `k_dropped` or `k_flying`, and if flying its speed is at most the scaled push of that blast at the centre of mass.
- Do not test: unearth threshold values, air drag, throw distance, the mass literal.

## Playtest steps

1. Local CTF on `rolling_hills`, flag dropped in the field (kill a carrier bot). Fire one disc at the ground a metre beside it. Correct: the flag hops a few metres and plants again. Wrong (still too strong): it sails tens of metres. Over-corrected: a disc landing right beside it does not move it at all.
2. Mortar next to a dropped flag: a bigger hop, still well under the old catapult.
3. Throw the flag standing: noticeably further than now (roughly √2 faster), about the pre-refactor distance.
4. Shoot a disc straight at the flag's cloth, standing and while it flies. Correct: it explodes on the cloth. Also the pole: hittable, but only with care.
5. Chaingun a flying flag: it drifts slightly, no big shove.
6. Carry the flag in each suit: the carry drag is lighter than today (half the added mass).

## Sequencing

1. Mass to 10 kg and add `k_flag_impulse_scale` (unused yet). Fix tests that pinned 20 kg-derived numbers by relation (report them). Builds alone.
2. Scale in `applyExplosionForce` and `unearthPlantedFlags` with their Doxygen and tests.
3. `flag_hit_volume.{hpp,cpp}` with BUILD entry and tests (no callers yet).
4. Pair pass: flag-round broad and narrow phase and the scale; update the `resolveProjectileCollisions` and `launchFlagProjectile` Doxygen.
5. The `flags` parameter, the planted-flag obstacle pass, and the `stepWorld` call site; smoke test.

Serial after PLAN-projectile-pair-contacts. Not parallel with PLAN-projectile-map-edge (`projectile.cpp`). Parallel-safe with the HUD, client-session, loadout and view-policy plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
