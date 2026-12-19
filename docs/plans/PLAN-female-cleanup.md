# PLAN-female-cleanup: close the feature/female branch (cleanup)

Status: ready
Pair: low
Backlog source: runway `PLAN-RUNWAY-female.md`, "Leftovers for the cleanup plan" (orchestrator, at branch head 1fab02075), and the issue files the branch opened (26-12-17-12, 26-12-17-13, 26-12-18-03, 26-12-18-04). `docs/ORCHESTRATION.md` "Branch end", step 3.
Concept sources: none.
Branch: `feature/female`; the last piece before the merge into `main`.

## Goal

Fix the one must-fix item and the small code nits the reviews left. Turn the test nits into tester work. Route everything else to issue files or to the developer, so that the branch closes clean.

## Scope

**In (coder):**
1. `--ui-capture` live captures build the suit skins blocking, as `--capture` does (must-fix).
2. The `[render] suit meshes ready` clock starts at the start of construction.
3. `suit_mesh_upload.cpp` includes `thruster_clearance.hpp` and depends on its target.
4. `spine_foot_test` gets `size = "large"`.

**In (tester):** see the test contract.

**Out, staying as open issue files:** these need design work and do not fit a cleanup.
- 26-12-17-12 (the mannequin copies the seat helpers);
- 26-12-17-13 (debris draws are not observable);
- 26-12-18-03 (the MERC pelvis plate's lip);
- 26-12-18-04 (the torn lattice at the seat seam).

**Out, no action:**
- The FB-9b "Gender" label to the right of its radio pair. This matches the colour pickers' layout in the same dialog.
- The blocking build briefly holds a second copy of the faction meshes, but only in tools and captures, for the constructor's duration.
- The red intermediate commit `0e0c4385d` is history.

## Current state (read at 1fab02075)

- **`src/unbound/app/main.cpp`:**
  - `:801` sets `bool const capture_mode = capture_options.has_value();`, which covers `--capture` replays only.
  - `:461-474` validates `early_net.ui_capture_dir` (`--ui-capture DIR`, which needs `--ui-script`). `early_net` is a local of `main` from `:438` and is in scope for the renderer lambdas.
  - `:1009` (`make_renderer`) and `:1027` (`make_mapless_renderer`) choose `create3dRendererBuildingSuits` when `want_3d && !capture_mode`. So a `--ui-capture` run builds the skins in the background, and its first seconds of video show mannequins.
- **`src/unbound/render/renderer3d_impl.cpp`:**
  - The constructor (`:231-248`) sets `m_suit_build_start` at `:242`, after `buildStartSuitMeshUpload` and `loadSuitMeshes`.
  - `swapInBuiltSuitMeshes` (`:444-457`) prints the time since `m_suit_build_start`, and its Doxygen says "seconds since construction". The about 0.42 s start upload (probe `startup-2`) is missing from the printed number.
- **`src/unbound/render/suit_mesh_upload.cpp:70,121`:** uses `ThrusterClearance` without `#include "src/unbound/animation/thruster_clearance.hpp"`. The target `:suit_mesh_upload` (`render/BUILD.bazel:3387`) lacks `//src/unbound/animation:thruster_clearance`, the target holding that header (`bazel query`). It compiles only transitively.
- **`spine_foot_test` (`render/BUILD.bazel:2691`):** has no `size`, so medium with a 300 s timeout. It timed out once at load 16-21 and passed alone.
- **Test nits:**
  - `src/unbound/render/suit_mesh_upload_test.cc` uses `std::optional` (`:80`) without `<optional>`.
  - `src/unbound/animation/arm_bust_smoke_test.cc:62-64` asserts that `heldArmPoseViolations` reports no right-arm `k_bust`. That function never reports `k_bust`; `heldArmReport` does. So the assertion holds by construction.
  - `arm_bust_test.cc:368` `HeldArmBustDepthTranslationTest` translates by (1200, −700, 300) mm. It does not by itself pin the step-count rule `ceil(|b − a| / 5 mm − 1e-6) + 1` (`arm_bust.hpp:25-31`).
  - `serve/config_server_test.cc:3519` checks that the `setup-gender` select has both options, but not that male is the preselected one. `serve/config_server.hpp:453-455` promises "male selected".

## Design

1. **`main.cpp`:** directly after `:801`, add
   ```cpp
   // A recorded run (--capture or --ui-capture) builds every suit skin before its first frame,
   // so no captured frame shows the mannequin stand-in.
   bool const blocking_suit_build = capture_mode || early_net.ui_capture_dir.has_value();
   ```
   In both lambdas, replace `want_3d && !capture_mode` with `want_3d && !blocking_suit_build`. Nothing else in `main.cpp` changes. `capture_mode` keeps every other use, since vsync, input and the like stay `--capture`-only.
2. **`renderer3d_impl.cpp`:** the constructor stores `m_suit_build_start = std::chrono::steady_clock::now();` as its first body statement, unconditionally. It stays unused on the blocking path. The `if (background)` block keeps only the `m_suit_builder.emplace(...)`. Doxygen of `swapInBuiltSuitMeshes`: "(seconds since the constructor began, the start upload included; ...)".
3. **`suit_mesh_upload.cpp`:** add the include in the first-party block. In `render/BUILD.bazel` `:suit_mesh_upload` deps, add `"//src/unbound/animation:thruster_clearance"` in sorted order.
4. **`render/BUILD.bazel`, `spine_foot_test`:** add `size = "large"`.

No public API changes. The Doxygen of `renderer3d_background.hpp` (`create3dRendererBuildingSuits`) already says "measured from the constructor", so only the code changes.

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `app/main.cpp` | `//src/unbound/app:main` | binaries and two-process tests |
| `render/renderer3d_impl.cpp` | `//src/unbound/render:backend_3d` | 17 |
| `render/suit_mesh_upload.cpp`, `render/BUILD.bazel` | `//src/unbound/render:suit_mesh_upload` | `:backend_3d` and its tests |

Four files for the coder, in two modules; about 15 coder turns.

### Derived data

None.

## Acceptance criteria

- `grep -n "blocking_suit_build" src/unbound/app/main.cpp` shows the definition and exactly two uses, in `make_renderer` and `make_mapless_renderer`, and `grep -n "want_3d && !capture_mode" src/unbound/app/main.cpp` finds nothing.
- In `renderer3d_impl.cpp`, `m_suit_build_start` is assigned once, as the constructor's first body statement.
- `suit_mesh_upload.cpp` includes `src/unbound/animation/thruster_clearance.hpp`, and `:suit_mesh_upload` depends on `//src/unbound/animation:thruster_clearance`.
- `spine_foot_test` has `size = "large"`.
- `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `tools/run_tests.sh` pass.

## Test contract (tester)

1. **`suit_mesh_upload_test.cc`:** add `#include <optional>`.
2. **`arm_bust_smoke_test.cc`:** delete the `heldArmPoseViolations` loop and its `k_bust` assertion (`:62-64`), and the half sentence about it in the file comment (`:5`). Keep the depth assertion: every settled right arm lies within `k_held_bust_overlap_mm`. Drop the includes and deps the deletion leaves unused.
3. **`arm_bust_test.cc`, new test of the step-count rule in `heldArmBustDepthMm`'s Doxygen** (`arm_bust.hpp:25-31`):
   - Build two arms on one torso pose: the same shoulder and the same unit upper-arm direction, with upper-arm lengths `L` and `L + 1e-7 mm`, where `L` is a multiple of 5 mm (use the suit's rest upper-arm length, which is one).
   - Place the elbow and wrist so the upper arm crosses a breast with an interior maximum (depth > 0, not at either end). Check this with `heldArmBustDepthMm` on the arm.
   - Expect the two depths to agree within 1e-4 mm. The sample sets differ by only 1e-7 mm per point, while a sample count of `n + 1` instead of `n` would move the samples by up to 2.5 mm.
   - Do the same for the forearm, with its rest length.
4. **`config_server_test.cc`:** in `PageCarriesTheGenderSelectWithMaleAndFemaleOptions`, or in a new test beside it, assert that the `<option ...>` tag carrying `value="male"` contains the attribute `selected` and the one carrying `value="female"` does not (`config_server.hpp:453-455`: "male selected").
5. No test for the coder items 1 to 4.
   - The `main.cpp` choice runs only with a window.
   - The clock affects only a log line, and the timing must not be tested.

   Item 1 is a review check (acceptance criteria), plus the playtest line below.

## Playtest steps

None new. The held step `P-SHELL-12` stays as written.

Not a playtest step, for the orchestrator after the merge into the branch: run one `--ui-capture` advent script locally, and confirm that its stdout has no `[render] suit meshes ready` line and its first captured frame shows skinned suits.

## Sequencing

1. `main.cpp`: `blocking_suit_build` and the two uses.
2. `renderer3d_impl.cpp`: the clock.
3. `suit_mesh_upload.cpp` include and BUILD dep; `spine_foot_test` size.

Each step builds on its own.

## For the orchestrator at merge

**File as issue files.** First `grep` `docs/issues` for an existing file covering each one: `chaingun`, `imploder`, `gloss`, `highlight` and `rest pose` already match several files. Add a bullet to a matching file rather than open a new one.
- DEEP: lit lips draw white, not orange (pre-existing). The smooth female plates make the shared glossy material prominent, while `docs/background/deep.md` asks for matte.
- FB-8b critic, pre-existing:
  - a blown-out white chest highlight on the heavy;
  - the imploder stock against the visor at pitch 30;
  - a floating pale slab near the left wrist.
- FB-10 critic, pre-existing: the small chaingun's grip shows a thin grey wire rectangle like a debug frame; the chaingun barrels overlap the helmet in the front view.
- The scene viewer has no key for "no arm item" or "rest pose" (the bots' sword rest pose hides the waist on light and heavy). This is for the next scene-viewer plan.
- FB-11: the faction meshes are rebuilt on every 2D↔3D swap (no process-wide cache), and the heavy DEEP and MERC and light MERC suit builds are slow. These are the plan's named follow-ups.

**Taste notes, for the developer at the merge word.** The planner recommends accepting them as they are, in line with the FB-6 and FB-7 final-look decisions:
- FB-5: the MERC flank wall's concave scallop, and the heavy band reading as a bumper bar from the quarter;
- FB-6: the DEEP tassets reading as two diverging blades, the male's too;
- FB-7: each CORE breast dome reading as a thick lens in profile and as a disc at 2.5 m.

If the developer rejects one, it becomes a backlog draft for a later look pass, not part of this branch.

**Runway:** "Leftovers for the cleanup plan" is done.

## Ready checklist (planner)

- [x] Every code claim cited from 1fab02075 (main.cpp, renderer3d_impl.cpp, suit_mesh_upload.cpp, BUILD, tests).
- [x] No public API change; no sim, wire or snapshot change.
- [x] Every runway leftover is placed: coder, tester, issue file, the developer, or no action, with the reason.
- [x] The branch's open issues each have a decision: they stay open.
- [x] Acceptance criteria are readable from the diff or the gates.
- [x] Pair low: four coder files, every decision written down.
- [x] Open questions empty.
