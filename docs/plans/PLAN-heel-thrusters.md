# PLAN-heel-thrusters: foot thrusters become heel orbs set into the boot

Status: ready
Pair: normal
Backlog source: none (the developer's request in the planning session, quoted below)
Concept sources: guidance/unbound - armors - public summary.csv rows "general: build into armor, no big backpack jetpack; main parts in legs and left/right back of the upper body, smaller thrusters distributed elsewhere" and "commonalities: ... all armors share the some visual features. these are: thrusters, 'skiing'-boots and the multi-functional 3rd arm(-array)"; guidance/unbound - numbers - armors.csv row "#thrusters,2,4,8"; guidance/deviation-thruster-orb-pairs.md (each CSV thruster is a mirrored pair of orbs; unchanged: the medium keeps 4 pairs, the heavy 8).
Owner of the plan: planner + developer.

The developer's request, verbatim: "change the foot thrusters of all medium/heavy armors; The medium foot thruster shall be embedded into the heel back/bottom/outwards corner, enabling all firing direction with a backwards or upwards component; it may also fire in all outwards directions; I.e. a round thruster is embedded in the corner, no still, pan, tube etc. Just a thruster orb for all fractions that turns in place. For the heavy, the second foot thruster is in the back/bottom/inwards corner (heavy boots should be large enough to fit both. It's fireing directions are all downwards and backwards directions."
Decisions taken with the developer in the planning session:
- "upwards" in the outer orb's field means downwards: the outer heel orb fires along every direction with a backward, downward or outward part (19 of 26).
- Every direction of both fields must fire. Where the boot is in the way, the boot is carved. That is the follow-up plan `PLAN-carved-heel-boots`; this plan does not touch the boot mesh.
- The heavy's heel orbs sit 25 mm behind and 10 mm outside the heel corner. At the plain corner its own ankle ball and shin block 17 of their 34 directions, and those parts may not be cut.

## Goal

The medium and heavy foot thrusters become plain orbs set into the heel's back-bottom corners, on every faction. Each orb rides the boot and turns in place, with no trunk, stalk, antenna or tentacle. The outer heel orb fires back, down and out. The heavy's second, inner heel orb fires down and back. This replaces the shin-mounted foot pods on trunks with the boot-integrated thrusters the armour concept asks for ("build into armor").

## Scope

- In: two renamed roles, `k_heel_outer` (medium, heavy) and `k_heel_inner` (heavy). They replace `k_foot_rear` and `k_foot_outer` in the same enum positions.
- In: the new placement rule and fields of fire. Heel orbs ride the foot bone.
- In: the boots no longer count as flame obstacles for heel orbs. The leg-climb rule is removed.
- In: the heel orb's stalk anchor and root move to the core foot box centre, and no trunk is cast.
- In: every faction draws a heel orb as the bare orb mesh.
- In: the comment text of the feet scene script.
- Out: carving the boot around the orbs and flames. That is `PLAN-carved-heel-boots`, the next plan. Until it lands, part of each heel orb lies inside the boot mesh, and some flames start inside the boot. That is accepted for one merge.
- Out: the light suit (it has no foot thruster), and any other role's rule or field.
- Out: thruster counts and the deviation file (unchanged).

## Current state

- `unbound/modelling/suit/thruster.hpp`: `enum class ThrusterRole : U8 { k_main_lower, k_main_upper, k_main_lower_outer, k_main_rear, k_shoulder, k_waist, k_foot_rear, k_foot_outer }`.
  - `k_foot_rear` is the medium's lone ankle orb and the heavy pair's rear orb; `k_foot_outer` is the pair's front orb.
  - This header is in `//unbound/modelling:suit`.
- `unbound/modelling/suit/thruster_placement.hpp`:
  - `thrusterBone` returns the shin bones for both foot roles.
  - `thrusterRoles` gives medium {lower, upper, shoulder, foot_rear} and heavy all eight in enum order.
  - `derivedThrusterLayout`'s foot rules: unpaired `(hip_half_width + k_foot_diagonal_offset, -k_foot_diagonal_offset, ankle_up)`, which puts today's medium right orb at (203, -105, 115). The paired rule uses `k_foot_pair_outset`, `k_foot_pair_lead` and `k_foot_pair_pitch` on the boot's outer side.
- `unbound/modelling/suit/thruster_field.hpp` `thrusterForbiddenMask`: the `k_foot_rear` rule depends on `paired` (13 or 10 allowed directions); `k_foot_outer` allows 10.
  - A jet direction here is the exhaust direction in the pod's frame: `out` points away from the body's mid-plane, then `forward`, `up`.
- `src/unbound/animation/thruster_exhaust.hpp`:
  - `isThrusterObstacle(BodyPartKind)` excludes the four arm kinds.
  - `flameObstaclePart(parts, center, radius, exhaust, length)` returns the first obstacle part a column meets.
- `src/unbound/animation/thruster_firing.cpp`:
  - `climbsPastLeg` clears a foot orb's table bits that point up, forward and inward.
  - `suitClearance`, `thrusterFieldViolations` and `exhaustClearsBody` call `flameObstaclePart` over every non-arm part.
  - `suitThrusterFieldViolations` is asserted empty on every suit by test A2 (`tests/render_sim/thruster_orbs_step_world_test.cc` `EveryAllowedJetDirectionIsStrictlyClearOnEverySuit`). The stow check (A3) and coverage (A6) are in the same file.
- `src/unbound/animation/thruster_mount.cpp` `thrusterStalks`: a foot stalk's `to` is `(σ hip_half_width, 0, centre.up)` (the shin axis). `thruster_housing.cpp` uses `stalk.to` as the housing anchor.
- `src/unbound/animation/thruster_tuck.{hpp,cpp}`: the foot-role pods move with that side's `k_foot` parts.
- `src/unbound/render/thruster_root.{hpp,cpp}` `thrusterRoots`: foot roles cast from `c + (0, 0, k_root_foot_rise_mm)` onto the shin, `bone` the shin.
- `src/unbound/render/entity_effects.cpp` `addThrusters` (around line 570) draws per `ThrusterStyle`:
  - `k_orb`: root sphere, an optional knee, a stilt frustum, then the orb mesh `meshes.pod_mesh`.
  - `k_tentacle_stalk` and `k_antenna_stalk`: a stalk and a bell; these draw no orb.
- `thrusterPodPoses` (entity_effects.hpp around line 373) places the orbs on `thrusterBone`. Its doc says "each ankle orb's likewise in its `k_shin` part's frame", and `darkPodAxis` uses `u = unit(center - root)`.
- Boots (`render/suit_mesh.cpp` `partMesh` `k_foot`) are lofts in the core foot box grown by `bootGrowth` (medium 20 mm, heavy 30 mm; probe `heel-orbs-1`).
  - No contract today checks the boot base against orbs.
  - Test `NoShinOrFootArmourVertexLiesInAnExhaustColumnOrOrbCavity` (`suit_mesh_test.cc` line 1575) checks only boot armour (shell plates, rows at foot-profile along 0.35 and more), against every orb and `suitExhaustRays`.
- Issues touched:
  - `docs/issues/low-26-10-10-02-thruster-placement-test-gaps.md` item (c), the unreachable outer-foot branch, becomes moot.
  - `docs/issues/nit-26-11-16-20-deep-boot-shot-leftovers.md` item (b), the heavy outer foot orb against the boot side, becomes moot.
  - `docs/issues/low-26-11-16-01-thruster-trunk-transition.md`: the foot-trunk halves of items (b) and (e) become moot.
  - The orchestrator trims these items. The coder deletes no issue file.

## Design

### Roles and fields (modelling, `//unbound/modelling:suit`)

- Rename `k_foot_rear` to `k_heel_outer` and `k_foot_outer` to `k_heel_inner`, keeping their enum positions (6 and 7).
  - Medium roles: {`k_main_lower`, `k_main_upper`, `k_shoulder`, `k_heel_outer`}.
  - Heavy roles: all eight in enum order.
- Fields, both independent of the suit, with `(o, f, u)` the jet direction in the pod's frame:
  - `k_heel_outer` is forbidden iff `f >= 0 && u >= 0 && o <= 0`, so 19 directions are allowed: every one with a backward, downward or outward part.
  - `k_heel_inner` is forbidden iff `f >= 0 && u >= 0`, so 15 directions are allowed: every one with a downward or backward part.
  - The `paired` term is removed.
- Placement: `R = k_thruster_pod_radius`. `(s, o, h) = heelThrusterOffset(type)` is a setback, an outset and a lift.
  - `k_heel_outer` = `(hip_half_width + foot_half.right + o, foot_forward - foot_half.forward - s, inflation + h)`.
  - `k_heel_inner` = `(hip_half_width - foot_half.right - o, same forward, same up)`.
  - So `(hip ± foot_half.right, foot_forward - foot_half.forward, inflation)` is the core foot box's rear-bottom corner on that side, with `inflation` the core sole height.
  - Offsets (engineering, from probe `heel-orbs-2`): medium `(0, 0, 10)`, heavy `(25, 10, 0)`.
  - Resulting right twins:

    | Suit | Orb | Centre (mm) |
    |---|---|---|
    | medium | outer | (151, -55, 50) |
    | heavy | outer | (188, -80, 60) |
    | heavy | inner | (52, -80, 60) |

    The two heavy inner orbs are 104 mm apart centre to centre, a 24 mm gap.
  - Delete `k_foot_diagonal_offset`, `k_foot_pair_outset`, `k_foot_pair_lead` and `k_foot_pair_pitch`.
- `thrusterBone`: the heel roles ride `k_left_foot` or `k_right_foot` (by side), so an orb stays in its boot through the gait and the flight tuck. Feet stay level on foot (`BodyMotion::feet_level`).
- New `isHeelThruster(role)`: the single predicate animation and render use for "this orb is set into a boot".

### Obstacles and firing (animation)

- `thruster_exhaust.hpp`: add `isThrusterObstacle(BodyPartKind, ThrusterRole)` and a `flameObstaclePart` overload taking the pod's role. A heel orb's column ignores both `k_foot` parts: the boots are carved for it by the follow-up plan. The shin, ankle joint and every other non-arm part still count.
- `thruster_firing.cpp`: `suitClearance` (through `buildThrusterClearance(parts, pods, length)`), `thrusterFieldViolations` and `exhaustClearsBody` pass each pod's role.
  - Delete `climbsPastLeg` and its clause in `buildThrusterClearance`'s and `suitExhaustRays`' docs.
  - Neither heel field opens a cell that points up, forward and inward: such a direction has `f >= 0` and `u >= 0`, and for the outer orb `o = -1`. So the rule has nothing left to clear on an open cell.
- `thruster_tuck`: rename only. Heel pods still move with that side's feet, which is the existing rule.
- `thruster_mount.cpp` `thrusterStalks`: a heel pod's `to` is the core foot box centre `(σ hip_half_width, foot_forward, inflation + foot_half.up)`. It lies inside the drawn foot, so `thrusterHousing`'s anchor stays inside the body.

### Drawing (render)

- `thrusterRoots`, for heel pods:
  - `bone = thrusterBone(pod)` (the foot), `point` = the same foot box centre as the stalk's `to`, `knee = nullopt`, `tangent = unit(c - point)`. No cast.
  - The trunk properties ("every sample past the first ...", "no sample lies deeper ...") cover non-heel pods only.
  - Delete `k_root_foot_rise_mm`.
- `entity_effects.cpp` `addThrusters`: when `isHeelThruster(spec.role)`, every `ThrusterStyle` draws only `meshes.pod_mesh` at the pod, as the `k_orb` branch does. There is no root sphere, knee, stilt, stalk, bell or antenna.
  - Firing, flames, slew and the dark-pod axis are unchanged. `u = unit(center - root)` now points from the boot's centre out through the heel corner.
- `thrusterPodPoses` doc: replace the clause "each ankle orb's likewise in its `k_shin` part's frame" with "each heel orb's likewise in its `k_foot` part's frame".
- `tools/scene_viewer/scenes/armor_feet_a_views.sh`: rewrite the Correct and Wrong comment lines to the new look:
  - Correct: every faction's heel orbs are bare orbs set into the heel's back-bottom corners (the heavy's two side by side), with no trunk.
  - Wrong: a trunk or stalk on a heel orb, or an orb floating clear of the heel.
  - The commands do not change.

### Numbers

| Number | Value | Source |
|---|---|---|
| `heelThrusterOffset` | medium (0, 0, 10), heavy (25, 10, 0) mm | probe `heel-orbs-2` (below) |
| Pod radius | 40 mm | unchanged |
| Flame length | 3000 mm | unchanged |
| Field counts | 19 (outer), 15 (inner) | the rules above, from the developer's request |

Probe `heel-orbs-2` (`generated/probe/heel-orbs-2/`, BASE 4d774ed, cumulative over `heel-orbs-1`):
- Sanity lines passed: today's strict field is empty on medium and heavy, today's medium foot orb is at (203, -105, 115), and round 1 reproduced.
- Every placement on the grid was measured: setback 0..40, outset -10..30, lift 0..10 mm. Each was run against the parts without the feet and against every orb, with the new fields at 3000 mm. It also measured what share of the orb's surface lies inside the drawn boot.
- Medium (0, 0, 10): 0 part blocks, 0 orb blocks, and no other orb's field meets a heel orb. 30 % of the orb's surface lies inside the boot, and the carve reaches foot-profile along 0.26.
- Heavy at the plain corner: 17 blocks, by the ankle joint (kind 17) and the shin (kind 16).
- Heavy (25, 10, 0): 0 blocks. 19 % of the orb's surface lies inside the boot, and the carve reaches along 0.18.
- Heavy outsets of 20 mm and more put the two inner orbs' flames on each other.

### Public API sketch

```cpp
// unbound/modelling/suit/thruster.hpp
/// \brief What a thruster orb is; it sets the orb's field of fire (`thrusterForbiddenMask`), its
///   carrying bone (`thrusterBone`) and its placement rule (`derivedThrusterLayout`). ...(main,
///   shoulder, waist roles as today)... `k_heel_outer`: set into the boot at the heel's rear,
///   bottom, outer corner (medium, heavy); `k_heel_inner`: at the heel's rear, bottom, inner corner
///   (heavy). Heel orbs have no trunk and turn in place.
enum class ThrusterRole : U8 {
    k_main_lower, k_main_upper, k_main_lower_outer, k_main_rear, k_shoulder, k_waist,
    k_heel_outer, k_heel_inner
};

// unbound/modelling/suit/thruster_placement.hpp
/// \brief Whether `role` is an orb set into a boot: true exactly for `k_heel_outer` and
///   `k_heel_inner`. Pure, constexpr.
[[nodiscard]] constexpr bool isHeelThruster(ThrusterRole role);

/// \brief The bone that carries `g`: `k_left_foot`/`k_right_foot` (by `g.side`) for the heel roles
///   (`isHeelThruster`), `k_chest` otherwise.
[[nodiscard]] constexpr Bone thrusterBone(ThrusterGeometry const& g);

/// \brief A heel orb's move from the core foot box's rear-bottom corner (mm): `setback` toward
///   `-forward`, `outset` away from the foot's axis (`+right` for the outer orb, `-right` for the
///   inner one, right twins), `lift` up.
struct HeelThrusterOffset {
    MilliMeterI32 setback;
    MilliMeterI32 outset;
    MilliMeterI32 lift;
    constexpr bool operator==(HeelThrusterOffset const&) const = default;
};

/// \brief The heel orbs' offset on suit `type`: medium `{0, 0, 10}` mm, heavy `{25, 10, 0}` mm
///   (engineering: the least move from the corner that keeps every allowed direction clear of
///   the ankle, shin and other orbs at rest); light `{0, 0, 0}` (no heel orb). Pure, constexpr.
/// \pre `type` valid.
[[nodiscard]] constexpr HeelThrusterOffset heelThrusterOffset(suit::SuitType type);

/// \brief The roles of `type`'s orb pairs in table order, and how many: light {`k_main_lower`,
///   `k_shoulder`}; medium {`k_main_lower`, `k_main_upper`, `k_shoulder`, `k_heel_outer`}; heavy all
///   eight in enum order. The count is `describe(type).thruster_count`.
[[nodiscard]] constexpr std::pair<std::array<ThrusterRole, k_max_thruster_pairs>, std::size_t>
thrusterRoles(suit::SuitType type);

/// \brief (as today for the mains, waist and shoulder) ...
///   - heel roles, with `(s, o, h) = heelThrusterOffset(type)`, `X = p.foot_half.right`, `Y =
///     p.foot_forward - p.foot_half.forward`: `k_heel_outer = (p.hip_half_width + X + o, Y - s,
///     p.inflation + h)`; `k_heel_inner = (p.hip_half_width - X - o, Y - s, p.inflation + h)`: the
///     core foot box's rear-bottom corner on the orb's side moved by the offset. Every heel
///     `right` is positive on the rows.
///   (The multiple-of-5 sentence names the heel orbs' `right` as `hip_half_width ± (foot_half.right
///   + outset)` and their `up` as `inflation + lift`.)
[[nodiscard]] constexpr ThrusterLayout derivedThrusterLayout(suit::SuitType type,
                                                             BodyProportions const& p);

// unbound/modelling/suit/thruster_field.hpp
/// \brief Bit `k` set iff `k_jet_directions[k] = (o, f, u)` is outside the field of fire of `role`
///   on `suit`. (main, shoulder, waist roles as today) ... `k_heel_outer`: `f >= 0 && u >= 0 &&
///   o <= 0` (19 allowed: every direction with a backward, downward or outward part);
///   `k_heel_inner`: `f >= 0 && u >= 0` (15 allowed: every direction with a downward or backward
///   part). The heel rules do not depend on `suit`. Bits 26..31 are zero. Pure.
[[nodiscard]] constexpr U32 thrusterForbiddenMask(suit::SuitType suit, ThrusterRole role);

// src/unbound/animation/thruster_exhaust.hpp
/// \brief Whether a part of `kind` blocks the flame of an orb of `role`: `isThrusterObstacle(kind)`
///   and not (`isHeelThruster(role)` and `kind == k_foot`): a heel orb's flame passes the boots,
///   which are carved for it; the shin, ankle joint and every other non-arm part still block.
[[nodiscard]] constexpr bool isThrusterObstacle(BodyPartKind kind, ThrusterRole role);

/// \brief As `flameObstaclePart(parts, center, radius, exhaust, length)`, with a part an
///   obstacle iff `isThrusterObstacle(part.kind, role)`. So for a non-heel `role` the two
///   overloads return the same; for a heel role no `k_foot` index is ever returned.
/// \pre as the role-less overload.
[[nodiscard]] std::optional<std::size_t> flameObstaclePart(std::span<BodyPart const> parts,
                                                           Vec3<double> const& center,
                                                           MilliMeterI32 radius,
                                                           Vec3<double> const& exhaust,
                                                           MilliMeterF64 length, ThrusterRole role);

// src/unbound/animation/thruster_firing.hpp: doc changes only
// - exhaustClearsBody, buildThrusterClearance (span overload), thrusterFieldViolations: the part
//   test is the role overload of flameObstaclePart with the pod's role.
// - buildThrusterClearance (suit overloads), suitExhaustRays: the "climbs inward past the leg"
//   clause is deleted.

// src/unbound/animation/thruster_mount.hpp
/// \brief ... the heel roles: `to = (σ hip_half_width, foot_forward, inflation + foot_half.up)`
///   (the core foot box's centre on the orb's side, inside the drawn foot) ...
[[nodiscard]] std::vector<ThrusterStalk> thrusterStalks(suit::SuitType suit);

// src/unbound/render/thruster_root.hpp
/// \brief ... rules:
///   - heel pods (`isHeelThruster(role)`): no cast; `bone = thrusterBone(pod)` (the pod's foot),
///     `point` the core foot box's centre on the pod's side `(σ hip_half_width, foot_forward,
///     inflation + foot_half.up)`, `knee` nullopt, `tangent = unit(c - point)`. No trunk is drawn
///     for a heel pod; the trunk clauses below hold for every other pod.
[[nodiscard]] std::span<ThrusterRoot const> thrusterRoots(suit::SuitType suit);
```

### Blast radius

| Target | Changed headers | Dependents |
|---|---|---|
| `//unbound/modelling:suit` | `thruster.hpp`, `thruster_placement.hpp`, `thruster_field.hpp` | 573 of 1520 |
| `//src/unbound/animation:thruster_exhaust` | | 70 |
| `//src/unbound/animation:thruster_mount` | | 69 |
| `//src/unbound/animation:thruster_tuck` | | 68 |
| `//src/unbound/animation:thruster_firing` | | 65 |
| `//src/unbound/render:thruster_root` | | 25 |
| `//src/unbound/render:entity_effects` | | 23 |

- The layout is constexpr in `//unbound/modelling:suit`, so the rule change and the rename each rebuild most of the tree once. Both edits sit in that header set and are API-stable apart from the two enumerator names.
- Step 1 (the rename) is mechanical and touches 17 files, most of them tests. Steps 2–4 touch about 12 source files in modelling, animation and render. That is three modules, but no edit crosses a module boundary beyond the predicate `isHeelThruster`.
- Rough cost: 60–90 coder turns.

### Derived data

- Thruster clearance tables (`buildThrusterClearance`, built at start-up, 9 tuck steps): rebuilt from the new layout. Nothing is baked.
- `suitExhaustRays`: changes for the medium and heavy. It feeds the pack shell, spine ridge, housings and armour clearance tests.
  - The heel columns start below 120 mm and run back, down or out at 45° or more from the vertical when they rise. So they pass behind or beside the pack, stows and arm sockets (A3, the pack tests).
  - The boot shell plates sit at along 0.35 and more. The carve reaches at most 0.26 (probe), so `NoShinOrFootArmourVertexLiesInAnExhaustColumnOrOrbCavity` keeps holding.
  - The remaining margin is not measured.
- Heavy hit capsule: the orbs' `right + R` stays well under today's heavy foot pair (290 + 40 mm), and the static asserts `right + R <= radius` hold.
- No kernel hash, snapshot version, wire field, map or hold table changes. No simulation code reads thrusters.
- `docs/STATUS.md` / `docs/status/presentation.md` ("shoulder and foot roots keep the limb rule") is updated by the orchestrator.

## Acceptance criteria

1. `grep -rn 'k_foot_rear\|k_foot_outer' src unbound tests tools` prints nothing.
2. `thrusterRoles`: medium ends with `k_heel_outer`; the heavy lists all eight in enum order; the light has no heel role. Counts are unchanged (static asserts).
3. `thrusterForbiddenMask(s, k_heel_outer)` allows 19 directions and `(s, k_heel_inner)` 15, for every suit `s`. A heel field allows `(o, f, u)` iff the documented predicate is false.
4. Every heel twin's centre equals the documented corner-plus-offset rule for its suit. The right twin's `right > 0` on every row.
5. `thrusterBone` of a heel orb is its side's foot bone.
6. `suitThrusterFieldViolations(s, k_thruster_flame_length)` is empty on all three suits (test A2 unchanged). `suitThrusterStowViolations` is empty too (A3), and A6 coverage passes.
7. `flameObstaclePart(..., role)` never returns a `k_foot` index for a heel role, and equals the role-less overload for every other role.
8. `climbsPastLeg` is gone (`grep -n climbsPastLeg src` prints nothing).
9. `thrusterRoots(s)` gives every heel pod `knee == nullopt` and `bone` its foot bone, with `point` at the foot box centre. The trunk clauses' tests pass on the other pods.
10. In `entity_effects.cpp`, the heel-pod branch draws only the orb mesh for every `ThrusterStyle`. The reviewer checks the diff.
11. `tools/run_tests.sh` passes, and `bazel build //...` and the three merge-gate scripts are clean.
12. The comment lines of `armor_feet_a_views.sh` describe trunkless heel orbs.

## Test contract

- `isHeelThruster`: true for the two heel roles and false for the six others (every enumerator).
- `thrusterBone`: for each heel role and each side, the matching foot bone; chest bones for the others are unchanged.
- `heelThrusterOffset`: for medium and heavy, each component is non-negative. Do not pin the values: they are tuning; the rule test reads them through the function.
- `thrusterRoles`: the role lists above per suit, and the count equals `describe(type).thruster_count`.
- `thrusterForbiddenMask`: for each heel role, each of the 26 directions against the predicate. The counts are 19 and 15. The result is the same on every suit, bits 26..31 are zero, and the mirror rule is unaffected.
- `derivedThrusterLayout` / `suitThrusters`:
  - Each heel twin of medium and heavy equals `hip_half_width ± (foot_half.right + outset)`, `foot_forward - foot_half.forward - setback`, `inflation + lift`, with the right twin `+`/`-` as documented.
  - The left twin mirrors the right.
  - The heavy's inner orb lies closer to the mid-plane than its outer orb.
  - Relation only: name no centre literal.
- `isThrusterObstacle(kind, role)`: every `BodyPartKind` × {a heel role, a main role}. It differs from the one-argument form exactly at (`k_foot`, heel).
- `flameObstaclePart(..., role)`, with a synthetic body of one `k_foot` box and one shin capsule:
  - A heel role's column through the box only returns nullopt.
  - The same column with a main role returns the box.
  - A column through the shin returns the shin for both.
  - Empty parts return nullopt.
- `thrusterStalks`: a heel stalk's `to` lies inside the drawn foot part (`bodyPartOutsideMm < 0`).
- `thrusterRoots`: the heel pods' bone, knee and point relation, and the tangent pointing from the point to the centre (unit, dot with `c - point` > 0).
- Smoke: `thrusterPodPoses` for a medium and a heavy agent standing and walking (two `BodyMotion` samples). Each heel orb's centre, expressed in its posed `k_foot` part's frame, does not move between the samples (within 1e-6 mm).
- Do not test the probe's embedding shares, the offset values, or which orbs fire for a given exhaust beyond A6.

## Playtest steps

- `P-REN-118` heel orbs, all factions:
  - Build, then run `tools/scene_viewer/scenes/armor_feet_a_views.sh <out> --ego-team <n>` for each faction: team 0 MERC, 1 CORE, 2 DEEP (as `faction_d_thrusters.sh`). The script's shots are 1280x720.
  - Then `./play --host` as medium and as heavy: walk, jet up, jet back and dash in each direction, looking from the chase camera.
  - Correct: on every faction the heel orbs are bare round orbs at the heel's back-bottom corners, about a third of the medium's and a fifth of the heavy's sunk in the boot. The heavy has two per boot side by side. They follow the boot while walking, and they turn in place and flame back, down or out.
  - Wrong: a trunk, stalk, tentacle or bell on a heel orb; an orb left behind by the boot while walking; an orb fully hidden in the boot.
  - Expected until `PLAN-carved-heel-boots` lands: the boot surface cuts through the orb, and a forward-down or sideways-low flame starts inside the boot.

## Sequencing

1. Rename `k_foot_rear` to `k_heel_outer` and `k_foot_outer` to `k_heel_inner` everywhere: `sed` over the 17 files of acceptance 1, plus `roleName` strings in tests. Change no behaviour. Build and run `tools/run_tests.sh`. This is its own commit because it rebuilds 573 targets.
2. Modelling:
   - Add `isHeelThruster` and `HeelThrusterOffset`/`heelThrusterOffset`.
   - Switch the heel rule in `derivedThrusterLayout`, delete the four foot constants, and change `thrusterBone`.
   - Change the heel masks in `thrusterForbiddenMask`.
   - Update the docs as sketched.
   - The tree builds. Existing tests that pin the old foot geometry (`suit_geometry_test.cc`, `thruster_field_test.cc`, `thruster_root_test.cc`, `thruster_mount_test.cc`) now fail where they pin the old rule: change those assertions to the new documented rule, without adding coverage.
3. Animation:
   - Add the role overloads in `thruster_exhaust`, use them in `thruster_firing.cpp`, and delete `climbsPastLeg`.
   - Set the heel `to` in `thrusterStalks`.
   - Update the docs.
   - A2, A3 and A6 pass after this step.
4. Render:
   - Add the heel rule in `thrusterRoots` and delete `k_root_foot_rise_mm`.
   - Add the heel branch in `addThrusters`.
   - Update the `thrusterPodPoses` doc and the scene script comments.
   - Run `tools/run_tests.sh`.

None of the steps can run in parallel with another plan that edits `unbound/modelling/suit/thruster*.hpp` or the animation `thruster_*` files. `PLAN-carved-heel-boots` starts after this plan merges.

## Out of scope / follow-ups

- Next plan, `PLAN-carved-heel-boots`: carve each medium and heavy boot mesh around its heel orbs' cavities and every firable column, for every faction.
- Architecture: the whole thruster layout is constexpr in `//unbound/modelling:suit`, which 573 of 1520 targets depend on. Any layout tweak rebuilds a third of the tree. Moving the per-role rules into a leaf target of their own (with `suitThrusters` a lookup) would contain future thruster work. That is a candidate backlog item for the developer.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; the centres were recomputed from the rule and match the probe lines.
- [x] Current-state claims cited from code read for this plan.
- [x] Geometry premise carries probes `heel-orbs-1`/`heel-orbs-2` (BASE 4d774ed, sanity passed); derived data listed.
- [x] P-REN-118 is free; no scene shot times added; no "with tests" in coder steps.
- [x] No new dependency edge (modelling predicate used by existing animation and render deps).
- [x] Blast radius filled; the rename is a step of its own.
- [x] Simulation untouched (presentation only).
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
