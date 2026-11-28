# PLAN-deployable-center-live: a deployable's centre moves from DeployableSpawn to DeployableLive

Status: ready (start only after PLAN-deployable-fall has merged)
Pair: low
Backlog source: the developer, planning session of 2026-11-28: "do the cheap renaming cleanup as low follow up plan". It follows `PLAN-deployable-fall`, which makes a falling deployable's `spawn.center` change per tick and amends the `DeployableSpawn` doc to "never changed by a step, except `center`".
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

`DeployableSpawn` again holds only what never changes after placement. The centre, which moves while a deployable falls, becomes `DeployableLive::center`. This is a pure rename of the access path: no behaviour, wire byte, kernel hash or test expectation changes. A later choice between this layout and a falling-as-projectile design is open for after the playtest (see "For the orchestrator").

## Scope

- In:
  - Move the field `Vec3Point<ExactLength> center` from `DeployableSpawn` to `DeployableLive`, as its first member.
  - Rewrite every `.spawn.center` access on a deployable to `.live.center`.
  - Restore the spawn/live docs to their unamended wording.
- Out:
  - Any behaviour change.
  - Wire layout or order: `putDeployable` / `getDeployable` keep writing the centre at the same byte position.
  - The snapshot version.
  - Renaming other fields.
  - The projectile alternative.

## Current state (code at `9fd3a5f`, before PLAN-deployable-fall lands)

- `unbound/state/deployable.hpp:20`: `DeployableSpawn::center`. `DeployableLive` (l. ~46) has no position.
- `spawn.center` appears 168 times in 50 files:
  - Sources (14): `physics/deployable_step.{hpp,cpp}`, `physics/world_step.cpp`, `render/entity_effects.{hpp,cpp}`, `render/renderer3d_impl.cpp`, `rules/slice_wars.cpp`, `session/mine_sound_edges.hpp`, `sync/serialization.cpp`, `testing/net_test_util.hpp`, `tutorial/course.cpp`, `tools/scene_viewer/scene_runner.cpp`, `tools/scene_viewer/scene_viewer.cpp`, `unbound/kinematics/deployable.hpp`.
  - Tests: the other 36 `_test.cc` files that `grep -rln 'spawn\.center' src unbound tools` lists.
  - PLAN-deployable-fall adds `physics/deployable_fall.{hpp,cpp}` and its tests, and deletes `physics/deploy_drop_smoke_test.cc`. Re-run the grep at the start; that list is the scope.
- No aggregate or positional initialisation of `DeployableSpawn`, `DeployableLive` or `DeployableState` exists (grep `DeployableSpawn{`, `DeployableLive{`, `DeployableState{` finds none apart from `{}`), so moving the field cannot silently shift another one.
- `RubberPatch::center` (`unbound/state/rubber_patch.hpp:16`) and structure or primitive `center` fields are different types and are not touched. Only the `spawn.center` spelling is renamed, never a bare `center`.
- No knowledge doc (`docs/status/`, MAP, GUIDELINES) names `spawn.center`.

## Design

- `unbound/state/deployable.hpp`:
  - `DeployableSpawn` loses `center`. Its brief: "What a deployable is from its placement on: identity, owner, team, solid, maxima, kind and payload; never changed by a step." This drops PLAN-deployable-fall's "except `center`" clause.
  - `DeployableLive` gains, as its first member: `/// The centre (int mm, affine); moves only while falling (stepDeployableFall, physics/deployable_fall.hpp). Vec3Point<ExactLength> center;`
  - The brief of `DeployableLive` becomes "What the step advances for a deployable every tick: centre while falling, hitpoints, shield and the per-kind mine and turret state."
  - The `DeployableState` `\detail` says "`live.center` is an exact-mm affine point" in place of "`center` is ...".
- Every `X.spawn.center` becomes `X.live.center`, 168 occurrences plus the fall plan's, including the 4 comment mentions. Doxygen that names `spawn.center` in prose follows the same rename.
- `sync/serialization.cpp`: `putPoint(b, d.live.center)` and `d.live.center = getPoint(r)`, at the same positions (after `team_id`), so the bytes are identical.
- No includes or BUILD deps change: every user already includes `unbound/state/deployable.hpp`.

### Public API sketch

```cpp
// unbound/state/deployable.hpp
/// \brief What a deployable is from its placement on: identity, owner, team, solid, maxima, kind
///   and payload; never changed by a step.
struct DeployableSpawn { /* id, owner, team_id, half_extents, yaw, hitpoints_max, shield_max,
                            kind, payload, mine_hovers -- center removed */ };

/// \brief What the step advances for a deployable every tick: centre while falling, hitpoints,
///   shield and the per-kind mine and turret state.
struct DeployableLive {
    /// The centre (int mm, affine); moves only while `falling` (stepDeployableFall,
    /// physics/deployable_fall.hpp).
    Vec3Point<ExactLength> center;
    // ... the existing members, unchanged, including falling and fall_velocity
};
```

### Blast radius

| Header | Target | rdeps (of ~1650) |
|---|---|---|
| `unbound/state/deployable.hpp` | `//unbound/state:deployable` | 580 |

About 52 files after the fall plan, spread over about 16 modules (most of them test files only), about 30 coder turns. This is over the plan size limit on purpose, with the developer's consent:
- the change is one textual substitution the compiler checks completely (a missed site fails to build);
- it cannot be split and keep `main` green, short of a transitional accessor that is more code than the rename.

### Derived data

None. Snapshot bytes are unchanged, so `k_snapshot_format_version` and the kernel identity hashes stay as PLAN-deployable-fall left them. Replays, baked maps and layouts: none.

## Acceptance criteria

1. `grep -rn 'spawn\.center' src unbound tools` finds nothing.
2. `DeployableSpawn` has no `center` member, `DeployableLive::center` exists as its first member, and the briefs read as in the sketch.
3. `k_snapshot_format_version` and `k_kernel_identity_hash` / `k_ski_lock_identity_hash` are unchanged in the diff, and `physics/kernel_identity_test.cc` passes without edits to its expected values.
4. The diff changes no test expectation; test edits are access paths only.
5. The merge gates pass.

## Test contract

No new tests. The tester confirms that the existing serialization round-trip and the snapshot record tests (`sync/serialization_test.cc`, `sync/snapshot_records_test.cc`) pass unchanged in expectation, and that the kernel identity test pins byte identity. Do not add tests for the field location.

## Playtest steps

None (no behaviour change).

## Sequencing

1. One commit: the header, then every rename site (sources and tests). It is not green part-way; the sed-style rewrite plus a full `bazel build //...` happen in one step.

Runs only after PLAN-deployable-fall has merged, and not beside any plan that edits a file in the grep list.

## For the orchestrator

- Hold until PLAN-deployable-fall is on `main`.
- After the fall plan's playtest (P-MOD-85), the developer decides whether to keep this layout or rework the fall as a projectile that becomes a deployable on landing. The planner's estimate for the projectile rework: about 6 new weapon types and 3 new projectile bodies in `//unbound/common:weapon` (1215 rdeps), the flag-throw special cases in 12 source files repeated for the new types, a turret model drawn as a projectile in both renderers, and a new contact rule if mines stay active in flight. That would be a three-plan series. Nothing to file now.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete; no preconditions.
- [x] Numbers: 168 occurrences in 50 files at `9fd3a5f`; the coder re-greps after the fall plan.
- [x] Current-state claims cited from grep at `9fd3a5f`.
- [x] No geometry; derived data none (byte-identical wire, hashes unchanged).
- [x] No playtest; no issue ids.
- [x] No new dependency edge.
- [x] Blast radius filled in; over the file limit deliberately (mechanical, compiler-checked, cannot be split green).
- [x] `stepWorld` behaviour unchanged.
- [x] Criteria cover every In line.
- [x] Open questions empty.
