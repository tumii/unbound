# PLAN-thin-weapon-rail: the rail under robot-carried guns at half its width

Status: in-progress (parked on branch worktree-agent-afdff2c66e9032015: the 20 mm rail drops a light hold sample under k_hold_gun_min, so hold_search_test fails; regenerate the hold table or relax the floor, developer to decide)
Pair: low
Backlog source: docs/backlog/tidbits.md ("rail below shoulder weapons to thick, shall be half the width")
Concept sources: none (presentation geometry; no CSV row). No deviation touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Every gun a robot arm carries (the heavy's large shoulder guns, the arm-slot guns, the railgun and grapple) rides one shared rail under its grip box. At 80 mm it reads as a heavy beam under the gun.
Halve its width to 40 mm. The claws' jaws follow the rail; the saddle keeps today's silhouette.

## Scope

- In:
  - `k_weapon_rail_half_section.right` 40 mm -> 20 mm;
  - `railClaw`'s saddle width rule, so the saddle stays wider than the gripper hub;
  - docs and the tests that pin the changed relations.
- Out:
  - rail thickness (`up` stays 10 mm);
  - rail length;
  - jaw sizes;
  - any hold, muzzle or sim geometry;
  - the melee rail on the left forearm (`k_melee_rail_section`, a different rail).

## Current state

- `unbound/modelling/weapon/weapon_geometry.hpp` line 862: `k_weapon_rail_half_section{.right = 40 mm, .forward = 0, .up = 10 mm}`. Its doc reads "full width (80 mm) is about 60 % of the large envelope's 130 mm half width". `weaponRail` (line 885) uses it for every rail gun on `k_arm`/`k_large` carriers. The rail is not part of `weaponParts`.
- `unbound/modelling/suit/rail_claw.hpp` `railClaw(r, q)`:
  - `jaw_half = (r/6, r*2/5, q.up + r*2/5)`; `saddle_half.right = q.right + 2*jaw_half.right`; jaws at `±(q.right + jaw_half.right)`.
  - `detail::railClawClampsTheRail` and `rail_claw_test.cc` lines 38-39 require `saddle_half.right > q.right` and `> handGripper(r).hub_radius`.
  - With `r = k_utility_arm_segment_radius` = 35 mm, the hub radius is 42 mm (`gripper.hpp`: `r*6/5`). With `q.right = 20` the current rule gives a saddle half width of 30 mm, below 42, so the claws' consequence would fail. Hence the saddle rule change below.
- Consumers: `render/arm_mesh.cpp` (claw mesh), `animation/arm_rig.hpp`, `animation/gripper_pose.hpp`, and tests `arm_mesh_test`, `gripper_pose_test`, `rail_claw_test`, `weapon_geometry_test` (line 1078 compares with the constant). No sim code reads the rail (`physics/hold_fire_smoke_test.cc` only checks that one of trigger box or rail is engaged).

## Design

- `k_weapon_rail_half_section.right = 20 * mm`. Doc: "half width `right` 20 mm and half thickness `up` 10 mm (`forward` unused, 0). Engineering: the same rail sits under every gun a robot arm carries, so one claw set fits all; its full width (40 mm) is about 30 % of the large envelope's 130 mm half width; a thin slide."
- `railClaw`: `saddle_half.right = max(q.right + 2 * jaw_half.right, handGripper(segment_radius).hub_radius + jaw_half.right)`. Every other formula stays.
  - With r = 35 and q.right = 20: jaw_half.right = 5, saddle half width = max(30, 47) = 47 mm (today 50 mm), jaws at ±25 mm on the rail sides.
  - All the existing consequences keep holding: jaws on the rail side faces, jaw span, saddle top on the rail bottom, hub contact, jaws within the saddle's length, saddle wider than rail and than the gripper hub.
  - `rail_claw.hpp` must include `gripper.hpp` if it does not already (same package, `//unbound/modelling`, no new package edge).
- Update `railClaw`'s `\brief` formula and the `\detail` sentence "the two widths depend on the values" to "the saddle is at least the gripper hub's radius plus a jaw wider than the arm's centre line, and wider than the rail, by construction".
- No new dependency edge. Presentation only: the kernel hash must not change (run `kernel_identity_test`; stop if it fails).

### Public API sketch

```cpp
/// \brief The rail cross-section every rail-carried gun shares (`weaponRail`): half width
///   `right` 20 mm and half thickness `up` 10 mm (`forward` unused, 0). ...
inline constexpr FrameOffsetMm k_weapon_rail_half_section{.right = 20 * mm, .forward = 0 * mm,
                                                          .up = 10 * mm};

/// \brief The claw set for an arm of `segment_radius` (`r`) on a rail of half section `q`:
///   `jaw_half = (r/6, r*2/5, q.up + r*2/5)`; `saddle_half = (max(q.right + 2*jaw_half.right,
///   handGripper(r).hub_radius + jaw_half.right), 2*r, r*2/5)`; offsets as before.
/// \pre `segment_radius > 0`; `q.right > 0`, `q.up > 0`.
/// \detail Consequences, which hold for every `r` and `q`: every jaw's inner face lies on a rail
///   side face; the jaws span from the saddle's bottom face to the rail's top face; the saddle's
///   top face is the rail's bottom face; the hub sphere touches the rail's bottom face; the jaws
///   lie within the saddle's length and width; the saddle is wider than the rail and than
///   `handGripper(r)`'s hub. Pure, constexpr.
[[nodiscard]] constexpr RailClawGeometry railClaw(MilliMeterI32 segment_radius,
                                                  FrameOffsetMm const& q);
```

## Acceptance criteria

- `weaponRail(t, c)->half_extents.right == 20 mm` for every rail gun on `k_arm` and `k_large`. `up` and `forward` are unchanged.
- `detail::railClawClampsTheRail(k_utility_arm_segment_radius, k_weapon_rail_half_section)` holds, and both `static_assert`s in `rail_claw.hpp` compile.
- `railClaw(r, q)` satisfies every consequence for a sweep of `r` in {20, 35, 50} mm and `q.right` in {10, 20, 40} mm.
- `kernel_identity_test` is unchanged. `bazel build //...`, `tools/run_tests.sh` and the merge gates pass.

## Test contract

- `railClaw`:
  - the consequence relations over the sweep above (equalities exact, widths strict);
  - for each sweep point, `|jaw_offset.right| + jaw_half.right <= saddle_half.right` (jaws inside the saddle);
  - `saddle_half.right >= handGripper(r).hub_radius + jaw_half.right`.
- `weaponRail`: half width equals `k_weapon_rail_half_section.right` (existing test; keep it relational).
- Do not test: the literal 20 mm or 47 mm, mesh vertex counts.
- Smoke: `kernel_identity_test` unchanged.

## Playtest steps

- P-ARM: `tools/scene_viewer/scenes/` heavy large-carrier pictures (any scene that shows the heavy with a large gun on the shoulder rail, e.g. the arm-rig or heavy-silhouette scenes), 1280x720 side and three-quarter.
  - Correct: a slim rail under the gun, about a third of the gun's width, the claws' jaws hugging it, the saddle under it.
  - Wrong: jaws floating away from the rail sides, or the rail as wide as before.
  - Over-corrected: a hairline rail invisible at 5 m.

## Sequencing

1. `railClaw` saddle rule and doc (with the old rail width the saddle still becomes max(50, 47) = 50: no visible change). Build and tests green.
2. `k_weapon_rail_half_section.right = 20 mm` and its doc; update tests that pin the old relations. Green.
3. Scene check.

Disjoint from every other plan in this batch; runs in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (20 mm: developer "half the width"; saddle rule: keeps the stated consequence).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only; kernel hash checked).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
