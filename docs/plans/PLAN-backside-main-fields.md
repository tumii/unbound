# PLAN-backside-main-fields: the widened main fields of fire, fired from slid positions

Status: ready (Amendments 1 and 2, for the same coder on branch worktree-agent-abe140dc4463a5a33; probe mf-1)
Order: the next backside plan. After it come the render, shoulder/waist-field and foot-art sub-plans of `PLAN-backside-thruster-fields`, and `PLAN-backside-handover` last.
Pair: high (recommended: one rule threaded through every exhaust check of `animation`; a cell table, the pack carve and the runtime firing rule must agree; the draft asked for `high`)
Backlog source: docs/backlog/final-backside-redesign.md (series step 8 of 9): "it is paramount that all thrusters fire at their directions (...) if there is a blocker, there are two solutions: (...) e.g., main to downward forward due to legs: legs shall be animated to point forward (out of scope, but flagged) (...) e.g., main to downward forward due to glutaeus: animate fireing position outwards; same for main thruster cluster hitting "itself"".
Concept sources: `guidance/unbound - movement.csv` (the 26 jet directions: "'direction' is the linear combination of x,y and z-axis, meaning you can jet/dash in 26 different directions"). No deviation or under-playtest file touches thruster fields. Presentation only: no simulation code reads a field of fire.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Precondition met: `PLAN-backside-main-slide-table` has landed at 812062b (`//unbound/modelling:thruster_slide`, `isMainThruster` in `thruster_placement.hpp`), and `PLAN-backside-shoulder-waist-roots` has landed at 8c5a885. Runs on `main` at or after 34af317.

Second of three plans that split `PLAN-backside-thruster-fields`'s mains part. The third, the render plan, draws the slide.

## Goal

Every main thruster fires in the directions the developer decided: every downward direction, every backward one, and straight out. Where its rest position is blocked, it fires from the measured slid position. The fields, the clearance tables, the exhaust columns that carve the pack, the strict field check and the runtime firing rule all read one slide rule, so they agree.

Until the render plan lands, the drawn orbs stay at rest. A flame in a new direction is then drawn from the rest orb and may cross a stowed gun or the pelvis for that interim.

## Decided

With the developer (planning sessions for main-roots and thruster-fields):
- Fields of every main role (`k_main_lower`, `k_main_upper`, `k_main_lower_outer`, `k_main_rear`) alike: every direction with `up = -1`, every direction with `forward = -1`, and `(+1, 0, 0)`. That is 16 allowed.
- Except three pairs, forbidden because they would need 107–202 mm slides:
  - medium `k_main_upper` (-1, 1, -1);
  - heavy `k_main_rear` (-1, 1, -1) and (0, 1, -1).
- Legs do not block a main's down-forward exhaust. Moving the legs forward is out of scope; the orchestrator files an issue.
- Blocked jets fire from a slid position, just far enough to clear:
  - down-forward jets slide straight out;
  - every other jet slides back along the trunk (back-up, and the inward or level jets blocked by the cluster's own orbs).
  - The table and its interpolation are `PLAN-backside-main-slide-table`'s.
- The slide is presentation: it never moves a simulated thing.
- The flame lights when the drawn axis arrives, as today; the slide rides the axis (render plan), so no extra wait.

## Scope

- In:
  1. `thrusterForbiddenMask`: the main rules above with the three exceptions.
  2. The leg rule in `animation/thruster_exhaust`.
  3. Every exhaust column of `animation` starts at the slid centre:
     - `exhaustClearsBody` and `exhaustClearsPack`;
     - both suit `buildThrusterClearance` overloads;
     - `suitExhaustRays`;
     - `thrusterPodAllows`;
     - `thrusterFieldViolations`;
     - `suitThrusterStowViolations` and `armSocketFlameHits`;
     - the pack body's cut rays (`packBodyOutsideMm`).
  4. `render/thruster_root.hpp`'s trunk clauses quantify over allowed jets with zero slide (Doxygen only). Drawn trunks still end at the rest centre, and the render plan widens the clauses again.
- Out (follow-ups):
  - Drawing the slide, trunk and stilt clauses at slid centres, the slid ball against MERC's pack (measured 0.4 mm clear on the heavy upper): the render plan, drafted in `PLAN-backside-thruster-fields`.
  - Shoulder and waist fields; the foot-look items; the heavy's row readability; the cluster tilt: `PLAN-backside-thruster-fields`.
  - Animating the legs forward: an issue (the orchestrator files it on landing).
  - ISSUE 26-11-16-13 (glutes inside a rest column) is not closed. The new columns clear the glutes (they were a blocker in the measurement), but the issue concerns an existing cell column of the light.

## Current state

Cited from the code at 34af317 and probes tf-1..tf-6.
Since ab41770, nothing under `src/unbound/animation/` has changed. Under `unbound/modelling/`, only the slide table (`thruster_slide.hpp`) and `isMainThruster` were added (`git diff --stat`). So every probe premise below holds as measured.

- `unbound/modelling/suit/thruster_field.hpp` `thrusterForbiddenMask(suit, role)` (target `//unbound/modelling:thruster_field`, 80 rdeps). Mains today, out of 26 directions:
  - `k_main_lower` and `k_main_lower_outer`: forbidden iff `u == 1 || f == 1 || (f == 0 && u == 0 && (o == -1 || !outermost))`, so 10 allowed when outermost, 9 otherwise;
  - `k_main_rear`: 9 allowed;
  - `k_main_upper`: `u == 1 || f == 1 || o == -1`, 7 allowed.
  - Shoulder, waist and heel rules are unchanged by this plan.
- `src/unbound/animation/thruster_exhaust.hpp`:
  - `isThrusterObstacle(kind)` (arms never block) and `isThrusterObstacle(kind, role)` (also boots for heel roles), both constexpr;
  - `flameObstaclePart(parts, center, radius, exhaust, length)` and its `role` overload; the `.cpp` passes a kind predicate to `firstObstacle`.
- `src/unbound/animation/thruster_firing.cpp`:
  - `exhaustClearsBody` and `exhaustClearsPack` use `pointOf(pod.center)`;
  - `suitClearance` builds the span table (`buildThrusterClearance(parts, pods, length)`) and then resets cells the pack blocks; both suit overloads call it (rest, and `thrusterTuckedBody(...).parts/.pods`);
  - `suitExhaustRays` builds rays at `center + d depth R`;
  - `thrusterPodAllows` tests `flameClearsOrb(pod.center_mm, ..., pods[j].center_mm, ...)`;
  - `thrusterFieldViolations` tests at `pointOf(pods[i].center)`.
- `src/unbound/animation/thruster_layout_check.cpp`: `suitThrusterStowViolations` (around line 201) and `armSocketFlameHits` (around line 249) build `outlet = center + d depth r`.
- `src/unbound/animation/pack_shell.cpp`:
  - `rayOf(center, radius, direction)`;
  - `buildRays` (allowed jets of every chest orb);
  - `OrbCuts{center, column_mm, rays, lists}`, whose rays all lie on lines through `center`;
  - `indexCuts`, and `carveOrb`, whose tier test `distance sin(tier) >= reach` relies on that;
  - `blockedOpenRays`: cell rays the body leaves clear and the pack blocks, body test through the role-less `flameObstaclePart`;
  - cavities at the rest centres.
- `src/unbound/render/thruster_root.hpp:108-109` (in `thrusterRoots`' Doxygen): "At rest, for every pod but a heel pod and every jet direction `e` allowed by `thrusterForbiddenMask` and for `k_thruster_idle_axis`:". The trunk clauses follow it: ahead, body depth, ridge, helmet, arm pad cones and root balls, tube arms, stows, other orbs, pairs, bends.
- Tests reading allowed jets:
  - `thruster_root_test.cc:233,303,328`;
  - `entity_effects_test.cc:1091,1163`;
  - every render test of `suitExhaustRays` (`suit_mesh_test`, `mount_mesh_test`, `pack_ridge_test`).
- `animation/thruster_housing.hpp` `thrusterHousing`'s `cup_axis` is the unit sum of the forbidden jets. It follows the new masks without a code change: still non-zero for every role.

## Design

All code in `src/unbound/animation/` and `unbound/modelling/suit/thruster_field.hpp`, plus Doxygen in `src/unbound/render/thruster_root.hpp`.
- BUILD: add `//unbound/modelling:thruster_slide` to the deps of `thruster_firing`, `thruster_layout_check` and `pack_shell`.
- `thruster_exhaust` uses `isMainThruster` from `//unbound/modelling:thruster_layout`, already a dep.
- No new module edge (`animation -> modelling` is allowed).

Notation, used below and in the Doxygen. For pod `i` of `suitThrusters(suit)` with centre `c_i`, role `ρ_i`, side `σ_i`, and a direction `e` in its bone's axes:
- `s_i(e) = thrusterSlideMm(suit, ρ_i, σ_i, e)`;
- for jet `k`, `s_i(k) = thrusterJetSlideMm(suit, ρ_i, σ_i, k)`, which equals `s_i` of that jet's direction.

At rest the chest bone's axes are the body frame's, so `c_i + s_i(e)` is a body-frame point. Heel pods have no slide row: `s = 0`.

### Measured (probes)

`generated/probe/tf-1..tf-6/`, cumulative patches, BASE f53b7b4 (tf-1..3) and ab22b22 (tf-4..6).

Sanity, every round:
- `suitThrusterFieldViolations` and `suitThrusterStowViolations` empty through the production functions;
- today's allowed jets blocked by nothing through the probe's own check;
- each round reproduced the previous round's rows.

With the slide table and these fields (tf-5):
- **Strict configuration** (`PASS4`): every firing main at its jet slide, every other pod at its slide for the same direction, which is zero where forbidden. No body (legs passing on down-forward jets), glute, stow, orb or straight-trunk blocker on any world direction of any suit.
- **Drawn configuration** (`PASS3`): dark mains on their calm-axis slide. Clean too.
- Ball margins (slid orb to other orbs, body, glutes, stows): at least 21.0 (light), 17.5 (medium) and 19.0 mm (heavy).
- New columns cut the animation pack body by at most 8.7 mm (heavy (±1,1,-1)), the spine ridge and MERC's drawn pack by none, and pass every main root by at least 77 mm (tf-2).

tf-6:
- The interpolation reproduces the table at every jet.
- Slid columns meet no arm socket: 0 hits, least margin 377 mm.
- Straight down and 2°/4° forward on every right main clear the body; slides there are 0, except the medium upper's 0.52 and 1.05 mm.

### 1. The masks (`thruster_field.hpp`)

For the four main roles, jet `(o, f, u)` is forbidden iff `!(u == -1 || f == -1 || (o == 1 && f == 0 && u == 0))`, or `(suit, role, (o, f, u))` is one of the three exceptions. The `outermost` distinction disappears for mains; shoulder, waist and heel rules are untouched. Keep the exceptions as a small `constexpr` array in the header, documented.

### 2. The leg rule (`thruster_exhaust`)

- Add `isThrusterObstacle(kind, role, exhaust)` (sketch below).
- The `role` overload of `flameObstaclePart` uses it in place of `isThrusterObstacle(kind, role)`. `exhaust` is the column's direction in the parts' frame.
- The role-less overload is unchanged.
- Leg kinds: `k_thigh`, `k_knee_joint`, `k_shin`, `k_ankle_joint`, `k_foot`. The hip joint and the pelvis still block.

### 3. The slid columns (`thruster_firing`, `thruster_layout_check`)

- `exhaustClearsBody(suit, i, e, len)` and `exhaustClearsPack(suit, i, e, len)` test the column from `c_i + s_i(e)`.
- Both suit `buildThrusterClearance` overloads compute, per pod `i` and cell `c` with representative `e_c`, bit `c` from the column at `c_i + s_i(e_c)`:
  - the role overload of `flameObstaclePart` over the rest parts (or the tuck step's parts);
  - then `exhaustClearsSolid` over the pack body from the same centre.
  - Pods come from `suitThrusters` or `thrusterTuckedBody(...).pods`; the slide uses role and side.
  - The span overload `buildThrusterClearance(parts, pods, length)` stays slide-free.
  - Replace `suitClearance`'s call of it with a loop that passes the slid centre.
- `suitExhaustRays`: each ray of pod `i` along `d` (a jet or a cell representative) has `origin = c_i + s_i(d) + d k_pod_outlet_depth_share R_i`. The mirrored second twin's rays are mirrored as now. That is the set the rule gives it, because the slides mirror.
- `thrusterPodAllows(suit, clearance, pods, i, v, length)`:
  - with `b_j = (dot(right_j, v), dot(forward_j, v), dot(up_j, v))` and `F_j(x) = right_j x.x + forward_j x.y + up_j x.z`, the orb test is `flameClearsOrb(center_i + F_i(s_i(b_i)), r_i, v, length, center_j + F_j(s_j(b_j)), r_j)` for every `j != i`;
  - the forbidden test and the cell lookup (`thrusterClearanceCell(b_i)`) are unchanged.
  - So every orb stands where the same wanted exhaust puts it, as in the strict field.
- `thrusterFieldViolations(suit, parts, pods, length)`, for pod `i` and allowed jet `k` with `d = thrusterJetDirection(k, side_i)`:
  - the body test is `flameObstaclePart(parts, c_i + s_i(k), r_i, d, length, role_i)`;
  - the orb test is `flameClearsOrb(c_i + s_i(k), r_i, d, length, c_j + s_j(d), r_j)`.
  - Slides come from `suit`'s table by role and side, also for candidate pods.
- `suitThrusterStowViolations` and `armSocketFlameHits`: `outlet = c_i + s_i(k) + d k_pod_outlet_depth_share r`.

### 4. The pack carve (`pack_shell.cpp`)

- `buildRays`, the per-orb cut rays in `buildModel` and `blockedOpenRays` call `rayOf(c + s(e), radius, e)` with `s` the pod's slide for that direction.
- `blockedOpenRays` tests the body with the `role` overload of `flameObstaclePart` from `c + s(e)`, over the rest parts and every tuck step's parts. The pack test (`exhaustClearsSolid`) runs from the same centre.
- Cavities stay at the rest centres.
- `OrbCuts` gains `double slide_max_mm`: the largest `|s|` over its rays' slides, 0 when none slides.
- `carveOrb`'s tier test becomes `distance sin(k_cut_tier_deg[t]) >= reach + orb.slide_max_mm`. The test that every ray is at least `|w|` away behind the centre also lowers by `slide_max_mm`.
  - Exactness: a ray through `c + s` is at least the corresponding line-through-`c` distance less `|s|` from any point, because moving a line by `s` changes a point's distance by at most `|s|`.
  - Update the struct's and `carveOrb`'s comments: rays lie on lines through `center` shifted by at most `slide_max_mm`.

### 5. Render Doxygen (`thruster_root.hpp`)

Lines 108-109 (from "At rest" to the colon) become: "At rest, for every pod but a heel pod, every jet direction `e` allowed by `thrusterForbiddenMask` whose slide `thrusterJetSlideMm(suit, role, side, k)` is zero, and `k_thruster_idle_axis`:".

The clauses after it are unchanged. Nothing else in render changes.

### Public API sketch

`unbound/modelling/suit/thruster_field.hpp`:

```cpp
/// \brief The three main (suit, role, jet) pairs outside the field even though the main rule
///   allows them (developer decision: measured slides of 107 to 202 mm against the hip joint and
///   the cluster's outer lower orb): medium `k_main_upper` (-1, 1, -1), heavy `k_main_rear`
///   (-1, 1, -1) and (0, 1, -1), jets in the right-twin frame `(out, forward, up)`.
struct MainFieldException { suit::SuitType suit; ThrusterRole role; JetDirection jet; };
inline constexpr std::array<MainFieldException, 3> k_main_field_exceptions{{ /* as above */ }};

/// \brief Bit `k` set iff `k_jet_directions[k] = (o, f, u)` is outside the field of fire of `role`
///   on `suit`.
///   - The main roles (`isMainThruster`): `!(u == -1 || f == -1 || (o == 1 && f == 0 && u ==
///     0))`, or (`suit`, `role`, `(o, f, u)`) in `k_main_field_exceptions`. So 16 allowed: every
///     downward direction, every backward one and straight out; 15 for the medium's
///     `k_main_upper`, 14 for the heavy's `k_main_rear`.
///   - `k_shoulder`, `k_waist` and the heel roles: as now.
///   Bits 26..31 are zero. Pure, constexpr.
/// \pre `suit` valid. For a role outside `thrusterRoles(suit)` the result is the role's rule.
[[nodiscard]] constexpr U32 thrusterForbiddenMask(suit::SuitType suit, ThrusterRole role);
```

`src/unbound/animation/thruster_exhaust.hpp`:

```cpp
/// \brief Whether a part of `kind` blocks the exhaust of an orb of `role` along `exhaust` (the
///   parts' frame): `isThrusterObstacle(kind, role)`, except that for a main role
///   (`isMainThruster`) a leg part (`k_thigh`, `k_knee_joint`, `k_shin`, `k_ankle_joint`,
///   `k_foot`) does not block an exhaust with `exhaust.y > 0` and `exhaust.z < 0` (forward and
///   down: the legs are not a blocker for the mains' down-forward jets; the hip joint and the
///   pelvis still block). Scale-invariant in `exhaust`. Pure, constexpr.
[[nodiscard]] constexpr bool isThrusterObstacle(BodyPartKind kind, ThrusterRole role,
                                                Vec3<double> const& exhaust);

/// \brief As `flameObstaclePart(parts, center, radius, exhaust, length)`, with a part an
///   obstacle iff `isThrusterObstacle(part.kind, role, exhaust)`. So for a heel role no
///   `k_foot` index is ever returned, and for a main role along a forward-and-down exhaust no
///   leg index is; for a shoulder or waist role the two overloads return the same.
std::optional<std::size_t> flameObstaclePart(..., ThrusterRole role);   // signature unchanged
```

`src/unbound/animation/thruster_firing.hpp`. Changed sentences only; the rest of each block stays:
- `exhaustClearsBody`: "... the exhaust of pod `index` ... from its slid centre `c + thrusterSlideMm(suit, role, side, exhaust)` (the chest bone's axes are the body frame at rest) ... clears the drawn body (arm parts excluded, the boots for a heel orb, the legs for a main's forward-and-down exhaust: the role overload of `flameObstaclePart`)". Keep the straight-down and 2°/4° sentence (tf-6: clear).
- `exhaustClearsPack`: "... samples from the slid centre `c + thrusterSlideMm(...)` ... True for every allowed jet direction of every chest orb (the pack body is cut clear of them from the slid centres)".
- `buildThrusterClearance(suit, length)`: "bit `c` of `clear[i]` set iff the column of pod `i` along `e_c = thrusterClearanceCellRepresentative(c)` from `c_i + thrusterSlideMm(suit, role_i, side_i, e_c)` clears the body (`flameObstaclePart`'s role overload over `suitBody(suit)`) and the pack body (as `exhaustClearsPack`)". The relation to the span overload holds for every cell whose slide is zero. Keep the mirror sentence, the jet-closure sentence and the build-once sentence.
- `buildThrusterClearance(suit, tuck_step, length)`: the same with the tuck step's parts and pods. The straight-down cell of every main stays clear at every step (its slide is zero).
- `suitExhaustRays`: "`origin = c_i + thrusterSlideMm(suit, role_i, side_i, d) + d k_pod_outlet_depth_share R_i`".
- `thrusterPodAllows`: "... and `flameClearsOrb(center_i + F_i(s_i), r, v, length, center_j + F_j(s_j), r_j)` for every `j != index`, where `s_j = thrusterSlideMm(suit, role_j, side_j, b_j)`, `b_j` the components of `v` in pod `j`'s axes and `F_j` maps bone components back to world: every orb stands where the wanted exhaust `v` slides it".
- `thrusterFieldViolations`: "for every pod `i` and every jet direction `k` whose bit is clear ..., with `d = thrusterJetDirection(k, side_i)`, `c'_i = c_i + thrusterJetSlideMm(suit, role_i, side_i, k)` and `c'_j = c_j + thrusterSlideMm(suit, role_j, side_j, d)`: `{i, k, k_body_part, j}` for `j = flameObstaclePart(parts, c'_i, r_i, d, length, role_i)` ... and `{i, k, k_orb, j}` for every `j != i` with `!flameClearsOrb(c'_i, r_i, d, length, c'_j, r_j)`".
- `suitThrusterFieldViolations`: "Empty on every suit at `k_thruster_flame_length`" stays.

`src/unbound/animation/thruster_layout_check.hpp`:
- `suitThrusterStowViolations` and `armSocketFlameHits`: "points `p_m = c_i + thrusterJetSlideMm(suit, role_i, side_i, k) + d (k_pod_outlet_depth_share r + a_m)`". Their "empty" and "zero" statements stay.

`src/unbound/animation/pack_shell.hpp` `packBodyOutsideMm`:
- "the cut rays are, for every chest orb `i` (both sides), the rays `(i, k)` of its allowed jets from `c_i + s_i(k)`, and ... the ray from `c_i + s_i(e) + e k_pod_outlet_depth_share R_i` along `e` for every grid cell ... along which the orb clears the body from `c_i + s_i(e)` (the role overload of `flameObstaclePart`, `animation/thruster_exhaust.hpp`) ..., `s_i(e) = thrusterSlideMm(suit, role_i, side_i, e)`".
- The consequences stay, the cavities at the rest centres.

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `thruster_field.hpp` | `//unbound/modelling:thruster_field` | 80 of 1623 |
| `thruster_exhaust.hpp` | `//src/unbound/animation:thruster_exhaust` | 75 |
| `thruster_firing.hpp` | `//src/unbound/animation:thruster_firing` | 70 |
| `pack_shell.hpp` | `//src/unbound/animation:pack_shell` | 72 |
| `thruster_layout_check.hpp` | `//src/unbound/animation:thruster_layout_check` | 65 |
| `thruster_root.hpp` (Doxygen) | `//src/unbound/render:thruster_root` | 27 |

No header most of the tree includes.
- Coder files: `thruster_field.hpp`, `thruster_exhaust.hpp`/`.cpp`, `thruster_firing.hpp`/`.cpp`, `thruster_layout_check.hpp`/`.cpp`, `pack_shell.hpp`/`.cpp`, `src/unbound/animation/BUILD.bazel`, `src/unbound/render/thruster_root.hpp`. That is 11 files.
- Modules: `animation`, plus one `modelling` header and one `render` Doxygen block.
- Tests (the tester's), at least: `thruster_field_test`, `thruster_exhaust_test`, `thruster_firing_test`, `thruster_layout_check_test`, `pack_shell_test`, `thruster_root_test`, `entity_effects_test`.
- About 110–150 coder turns.

### Derived data

All built at start-up; no disk data, kernel hash or snapshot changes.
- Changed:
  - the clearance tables;
  - the exhaust rays;
  - the pack body's carve, and with it MERC's panel and the CORE/DEEP chest skin, the spine ridge carve, mount meshes and pack wings (all read `suitExhaustRays` or `packBodyOutsideMm`);
  - the orb housings' cup axes (`thrusterHousing`).
- Measured, all non-negative:
  - columns against the spine ridge and MERC's drawn pack: ≥ 22.5 mm clear;
  - main roots: ≥ 77 mm from every new column;
  - arm sockets: ≥ 377 mm from every new column.
- Not re-measured with this plan's code: the shoulder arms' column clip (`spineShoulderArm`'s `s_clear`, from `PLAN-backside-shoulder-waist-roots`). The new columns rise far behind the ridge's top corners (back-up columns pass the top-corner height more than 400 mm behind the back), so `s_clear` should not move. `pack_ridge_test`'s arm clauses catch a change.

## Amendment 1 (same coder, same branch, after the first round at f8fec46)

Binding. Where it differs from the sections above, it overrides them.

### Findings of the first round

- **Trunk:** `thruster_root_test` `NoMainTrunkOfAnyAllowedJetPassesThroughAnotherOrb` fails on the heavy `k_main_rear` (both twins) along the newly allowed zero-slide jet `(1,-1,1)`. Trunk sample 5 lies 63.52 mm from the same side's `k_main_lower` centre, and the clause needs 65 (stalk 25 + orb 40).
- **Exhaust clearance:** `suit_mesh_test` fails its exhaust-clearance clauses (`exhaustCarveMm(suitExhaustRays(suit), v) <= 0` and the bounded variants).
  - Probe mf-1 split the failures (`generated/probe/mf-1/`, BASE f8fec46; sanity: the shin/foot armour depth reproduced the coder's 24–26 mm).
  - Leg parts: every main-ray hit on a leg part's vertex (thigh, knee, shin, foot; armour, base, shell) comes from a ray with `direction.y > 0 && direction.z < 0`. That is the leg rule's own case.
  - Hip tassets: the medium's and heavy's main rays pass up to 25.2 mm through them (the full column radius). These are the forward-and-down family, including cell rays and slid rays of 2–8 mm. Nothing else in pelvis armour is hit, and the light has no tasset hit.
  - Arms and the backpack are hit too, but no clause covers them.

### Decisions (developer)

**A1. Keep heavy `k_main_rear` (1,-1,1); the trunk clause excepts it.**
- No fourth field exception. The render plan, which redraws trunks for slid and new jets, owns the overlap.
- In `thrusterRoots`' Doxygen (`src/unbound/render/thruster_root.hpp`), the clause "on a main pod's trunk every sample's centre lies at least `k_thruster_stalk_radius_mm` plus the other pod's radius from every other pod's centre (no trunk through another orb)" gains, before its semicolon: ", except the heavy's `k_main_rear` trunk along jet `(1, -1, 1)`, whose samples may come up to 2 mm closer to the same side's `k_main_lower` centre (as found: 1.48 mm)".
- No code change.

**A2. The legs and the hip tassets are not checked against the mains' forward-and-down columns. Contracts only; nothing is carved.**
- In `src/unbound/render/suit_mesh.hpp`, every clause that bounds `exhaustCarveMm(suitExhaustRays(suit), v)` for a vertex `v` of the suit mesh evaluates it over the checked rays of `v` only, instead of over all of `suitExhaustRays(suit)`. That covers every style, every layer (base, armour, shell, skin muscle), and at least the clauses near lines 284, 479, 616 and 706. Name these rays once, in the struct- or function-level Doxygen of `buildSuitMeshes`:

  > The checked rays of a vertex `v` of part kind `K`: the rays `r` of `suitExhaustRays(suit)` with pod role `ρ = suitThrusters(suit)[r.pod].role` for which `isThrusterObstacle(K, ρ, r.direction)` (animation/thruster_exhaust.hpp) holds, and, when `v` is a hip tasset vertex, `ρ` is not a main role (`isMainThruster`). So a main's forward-and-down column may pass the legs, and any main column may pass the tassets: the legs and the tassets they carry are not a blocker for the mains (as the fields of fire are built).

- Each clause then reads "every … vertex lies outside every checked column (`exhaustCarveMm(checked rays of v, v) <= 0`)". The existing exceptions and bounds stay unchanged: the tasset's `k_tasset_column_overlap_mm` (now against non-main rays, i.e. the heavy's waist) and the seat form's `k_seat_column_overlap_mm`.
- `isThrusterObstacle(K, ρ, e)` is false for the arm kinds too, but no clause covers arm vertices, so nothing else loosens.
- The predicate is the one the animation leg rule uses. Do not write a second one in render.
- `//src/unbound/render:suit_mesh` needs no new dependency for Doxygen. The test target's deps are the tester's.
- If any `suit_mesh_test` expectation that checks `exhaustCarveMm` still fails under the checked rays, the coder stops and reports it in the hand-off: suit, part kind, layer, pod role, ray direction, depth. In particular, the coder's "faceted plate, one sample per suit" may be on a part this rule does not cover. Do not narrow further without the planner.

**A3. The coder's two deviations are accepted.**
- `pack_wings.cpp` `carvePod` is widened by `slide_max_mm`, for the same reason as `carveOrb`: the columns no longer lie on lines through the orb centre. If `pack_wings.hpp`'s Doxygen states that shortcut, it now says the tier or column test is widened by the slide, as `pack_shell.hpp` does. This adds `pack_wings.cpp` (and `.hpp` if touched) to the file list, 12–13 files.
- `suitClearance` tests the pack from the slid centre, as Design §3's rule for every column.

### Coder steps (on the branch, in order)

1. `thruster_root.hpp`: the A1 sentence. Builds.
2. `suit_mesh.hpp`: the checked-rays definition and every exhaust clause reading it (A2). Builds (Doxygen only).
3. `pack_wings.hpp` Doxygen if it states the through-centre shortcut (A3). Builds.
4. Run the gate scripts; hand off with the list of `suit_mesh_test` and `thruster_root_test` expectations that still fail under A1/A2, if any (tests are the tester's).

### Tester items

- `thruster_root_test` `NoMainTrunkOfAnyAllowedJetPassesThroughAnotherOrb`: the heavy `k_main_rear` along `(1,-1,1)` against the same side's `k_main_lower` is held to `k_thruster_stalk_radius_mm + R − 2 mm`, and every other (pod, jet, orb) to the full bound.
- `suit_mesh_test` exhaust clauses: evaluate `exhaustCarveMm` over the checked rays of each vertex, as the A2 definition states.
  - A hip tasset vertex is the index range the existing tests already use (`pelvis_chevrons * k_torso_chevron_vertices` onward in pelvis armour).
  - Add one direct test of the definition: on the medium, some main ray and some hip tasset vertex have `exhaustCarveMm > 0` for that single ray. This pins that the exemption is used, as a relation, not a depth.
- Not tested: the 1.48 mm or the probe depths as literals.

### Landing (orchestrator)

- The leg issue of "On landing" reads: "Legs and hip tassets do not move for the mains' down-forward jets; flames pass them" (area animation, render-3d).
- The heavy `k_main_rear` trunk exception goes into the render sub-plan of `PLAN-backside-thruster-fields` (the planner adds it there), so no separate issue is needed.

## Amendment 2 (same coder, same branch, after Amendment 1 at 2085aea)

Binding. It overrides the sections above where they differ.

### Finding

- Under A2's checked rays, one `suit_mesh_test` case stays red: `EverySuit/GrownMuscleTest.EveryMuscleVertexKeepsItsClearancesAtRest/1` (medium).
- Six `k_pelvis` skin-muscle vertices of the seat form lie 11.41–11.99 mm inside one column, against the bound `k_seat_column_overlap_mm = 11`.
- The column is a cell ray of the opposite side's `k_main_upper`, near its newly allowed inward-down jet: direction `(∓0.946, 0.291, −0.146)`, slide about 7 mm.
- The pelvis blocks every role, so A2 rightly does not exempt it. Probe mf-1 saw the same row (12.16 mm on a base vertex).
- This is the case ISSUE 26-11-16-13 already covers: by developer decision, the mains fire through the seat form until the firing positions are redone, within `k_seat_column_overlap_mm`. The light's opposite inner main sets the old bound the same way.

### Decisions

**B1. Raise the seat bound to cover the medium.**
- `src/unbound/render/seat_form.hpp`: `k_seat_column_overlap_mm` becomes `13.0`, a 1 mm margin above the deepest measured value (11.99, the medium), as 11 was 1.5 mm above the light's 9.5.
- Its Doxygen reads: "How deep (mm) a pelvis base or muscle vertex of the seat form may lie inside a firable rest exhaust column (the checked rays of `buildSuitMeshes`, render/suit_mesh.hpp; `exhaustCarveMm`, animation/thruster_housing.hpp): an accepted overlap, a margin above the deepest measured: 9.5 mm on the light (every faction, in the column of the opposite inner main) and 12.0 mm on the medium (in a cell column of the opposite upper main beside its inward-down jet); the heavy stays outside every column."
  - This replaces the stale "the medium and the heavy stay outside every column".
  - The `\todo ISSUE 26-11-16-13` line stays.
- The constant is read only by Doxygen and `suit_mesh_test` (`grep -rn k_seat_column_overlap_mm src`), so no production behaviour changes.
- In `suit_mesh.hpp` (near lines 294 and 720), any sentence giving the light alone as the measured case ("measured on the light only") now says "measured on the light and the medium".

**B2. Drop the stale arm column figures.**
- In `suit_mesh.hpp`'s arm clearance clause (near line 594), delete the parenthesis with 25.2 and 22.7 mm and the clause "and the pauldron and shoulder shell lie up to 6.4 mm (light), 8.1 mm (medium) and 21.7 mm (heavy) inside a firable column".
- The sentence then reads: "its column clearance is measured, not promised: the rest columns run through the arms' own core parts, the pauldron and the shoulder shell (the arms move, so they are not a blocker)".
- No test logs or binds these figures, and the arms are no obstacle (`isThrusterObstacle`), so nobody re-measures them.

### Coder steps

1. `seat_form.hpp`: B1's constant and Doxygen. `suit_mesh.hpp`: B1's "light and medium" wording and B2. Builds.
2. Run `bazel test //src/unbound/render:suit_mesh_test` and the gate scripts, then hand off.
   - Expected: no exhaust-clause failure left.
   - If one remains, stop and report it, as A2 says.

### Tester items

- None new. The muscle and base seat clauses read the constant by name.

### Landing (orchestrator)

- ISSUE 26-11-16-13: the table's medium row now reads "12.0 mm inside (default style), the opposite upper main's cell column", and the bound is 13 mm.

## Acceptance criteria

1. `thrusterForbiddenMask` follows the sketch. `k_main_field_exceptions` holds the three pairs. Every row of `k_main_jet_slides` is a jet its role allows on its suit.
2. `isThrusterObstacle(kind, role, exhaust)` exists, and the role overload of `flameObstaclePart` uses it.
3. No exhaust column in `thruster_firing.cpp`, `thruster_layout_check.cpp` or `pack_shell.cpp` starts at a pod's rest centre except through a zero slide. Each reads `thrusterSlideMm` or `thrusterJetSlideMm` as the Design states.
4. `carveOrb` widens its tier test by `slide_max_mm`.
5. The Doxygen of every changed function reads as the sketch. The "At rest" sentence in `thrusterRoots`' Doxygen (`thruster_root.hpp`) is narrowed as Design §5.
6. `suitThrusterFieldViolations` and `suitThrusterStowViolations` are empty on every suit. `armSocketFlameHits` is 0 on every shipped root. These are the existing tests, still green.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`thrusterForbiddenMask`, every suit and main role of `thrusterRoles(suit)`:
- allowed iff `u == -1 || f == -1 || (1, 0, 0)` and the pair is not an exception;
- the allowed count is 16 less the role's exceptions on that suit (relation, not a literal per suit);
- every slide row's jet is allowed; no exception has a slide row;
- shoulder, waist and heel masks are unchanged (compare with the rule text).
- Must not test which exceptions exist beyond the three listed pairs.

`isThrusterObstacle(kind, role, exhaust)`. Classes:
- arm kinds never block;
- for a main role, leg kinds along `(0, 1, -1)`, `(0.2, 0.5, -1)` and `(-1, 1, -1)` (forward and down) do not block;
- leg kinds along `(0, 0, -1)`, `(0, 1, 0)`, `(0, -1, -1)` and `(0, 1e-9, 1)` do block;
- `k_hip_joint` and `k_pelvis` block along every exhaust;
- for a shoulder or waist role, every non-arm kind blocks along every exhaust;
- for a heel role, the boot rule is unchanged.
- Boundary: `exhaust.y == 0` or `exhaust.z == 0` blocks (strict inequalities).

`flameObstaclePart` (role overload): on a main of the light, along `(0, 1, -1)` normalised from the rest centre, no leg index is returned (a thigh lies in the way on the role-less overload: tf-1 lists `thigh` for that jet).

Slid columns, every suit, every pod and allowed jet `k`:
- `suitExhaustRays`: every ray's `origin - (c_i + thrusterSlideMm(..., d))` equals `d k_pod_outlet_depth_share R_i` (within 1e-9);
- the second twin's rays mirror the first's;
- at least one ray per main with a slide row has a non-zero slide.
- `exhaustClearsPack(suit, i, d, k_thruster_flame_length)` is true for every allowed jet of every chest orb.
- `thrusterFieldViolations` uses the slid centres: build a span of `suitThrusters(suit)` and check that the heavy `k_main_upper` jet (-1, -1, -1) has no `k_orb` violation. At its rest centre `flameClearsOrb` against the outer lower orb is false (tf-2 lists `orb:main_lower_outerR` at rest); assert that too, through `flameClearsOrb` directly.
- `thrusterPodAllows` at the rest pose (`thrusterCheckScene` "rest") for the heavy `k_main_upper` and its jet (-1, -1, -1) in world axes: true.
- `suitThrusterStowViolations` empty and `armSocketFlameHits` zero, as now.
- `buildThrusterClearance(suit, length)`: for every main and every allowed jet, the jet's cell bit is set; for every tuck step, the main's straight-down cell is set.

`packBodyOutsideMm`:
- On every cut ray of a main's allowed jet from its slid origin, the value is at least the ray's column radius: sample the jet's rays from `suitExhaustRays` and compare their points with the column radius.
- Every point within `R + k_pack_orb_gap_mm` of a chest orb's rest centre is outside.
- The widened tier test keeps exactness, observed through the contract: for every main's slid jet ray of `suitExhaustRays`, `exhaustClearsPack` along that jet is true. Points on the ray at 0, 100, 500 and 3000 mm past the outlet have `packBodyOutsideMm >=` the ray's column radius less `k_pack_carve_extra_mm`, within 1e-6.

`render::thrusterRoots` (`thruster_root_test`):
- for every suit and main role, the right twin's root `point` equals `k_main_slide_anchors`' row;
- the trunk clauses iterate allowed jets with zero slide (as the narrowed Doxygen says) and idle.

Must not test:
- the slide distances or anchor literals (compare with the tables);
- exact clearance bit patterns beyond the jets and the straight-down cells;
- carve values beyond the stated bounds.

Smoke: on every suit, `thrusterCheckFiring(suit, buildThrusterClearance(suit, k_thruster_flame_length), thrusterCheckScene(suit, the "rest" pose of thrusterCheckPoses()), k, k_thruster_flame_length)` with `k` the index of jet (0, -1, 1) (back and up): every main fires along it. The same holds for jet (0, 1, -1) (down-forward) on every main but the heavy's `k_main_rear`, which the exceptions forbid there.

## Playtest steps

None in this plan. The drawn orbs do not slide until the render plan, which carries the step. Until then, jetting back-up or down-forward shows flames from the rest orbs (known interim).

## Sequencing

1. `thruster_exhaust.{hpp,cpp}`: `isThrusterObstacle(kind, role, exhaust)`; the role overload uses it. Builds.
2. `src/unbound/animation/BUILD.bazel` deps; `thruster_firing.{hpp,cpp}`: the slid centres in every function of Design §3. Builds. With today's masks every allowed jet's slide is zero, so the strict field stays empty.
3. `thruster_layout_check.{hpp,cpp}`: the slid outlets. Builds.
4. `pack_shell.{hpp,cpp}`: the slid cut rays, `slide_max_mm`, the widened tier test, the role overload in `blockedOpenRays`. Builds.
5. `thruster_field.hpp`: the main rules and `k_main_field_exceptions`. Builds. Tests reading the old masks fail until the tester's round.
6. `src/unbound/render/thruster_root.hpp`: the narrowed clause sentence. Builds.
7. Run `./play` once on each suit with a back-up and a down-forward jet to see flames, then hand off.

No coder step touches tests or merges. Never in parallel with another plan that edits `pack_shell`, `thruster_firing` or `thruster_root.hpp`.

On landing, the orchestrator:
- files an issue: "Legs do not move forward for the mains' down-forward jets; flames pass the legs" (area animation, render-3d);
- updates `docs/status/presentation.md`'s thruster sentence: mains fire every downward and backward direction and straight out, from slid positions where blocked, except three pairs.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed function in the API sketch has `\brief`, `\pre` where real.
- [x] Every number has a source (tf-1..tf-6), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan (ab41770).
- [x] Geometric premises carry probe results; sanity passed every round; derived data listed.
- [x] No playtest step (deferred to the render plan with reason); no scene shot times; no "with tests" in coder steps.
- [x] No new module edge; no cycle.
- [x] Blast radius filled in; 11 files; `animation` plus one modelling header and one render Doxygen block.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
