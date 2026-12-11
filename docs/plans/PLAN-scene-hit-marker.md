# PLAN-scene-hit-marker: the scene viewer stages the hit marker (confirmed, blocked, predicted)

Status: ready
Pair: low (one enum, one flag, four FrameScene assignments, one scene script; no sim, wire or threading change; the result is a staging flag, the look itself is not changed)
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-6, group "hit marker, including the blocked marker".
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The hit marker is drawn only in live play, so its three looks need a human with a second client:
- the red X of a confirmed hit;
- the buckler-blue X of a blocked hit;
- the thin white X of a predicted hit.

P-HUD-37 says "unphotographed: the scene viewer cannot draw the hit marker". This plan adds `--hit-marker` to the scene viewer and one scene script that photographs each look in 3D and 2D at 1280x720 and 1920x1080. The art critic can then judge the looks on every scene batch. Only the networked flow stays a human step, and the loopback harness converts that later.

## Scope

- In:
  - `--hit-marker confirmed|blocked|predicted|both` in `tools/scene_viewer/scene_script.{hpp,cpp}`;
  - its four `FrameScene` assignments in `tools/scene_viewer/scene_viewer.cpp`;
  - the scene script `tools/scene_viewer/scenes/hud_c_hit_marker.sh`.
- Out:
  - Any change to how the marker is drawn (`render/hud_common`), when it shows (`hitMarkersShown`) or its colours.
  - The hit marker on a 2D mouse cursor away from the centre.
  - The other PA-6 groups (match summary, map-change panel, FFA score column, role tags, spot pings, ImGui popups, tutorial phase staging, energy override). Each gets its own plan.

## Current state

- `FrameScene` (src/unbound/render/renderer_api.hpp:551–558) has three fields:
  - `show_predicted_hit_marker` (the thin white X, `render::drawPredictedHitMarker`, drawn under the confirmed one);
  - `show_hit_marker` (the confirmed X);
  - `hit_marker_blocked` (`render::hitMarkerColor(true)`, the buckler's colour, read only while `show_hit_marker`).
- `main.cpp:2370–2373` sets these fields from `hitMarkersShown(view->hit, now)` while playing. The scene viewer never sets them (`grep hit_marker tools/scene_viewer` finds nothing).
- Placement:
  - The 3D backend draws both markers at the screen centre, except in `ViewMode::k_side`, where it uses `mouse_x / scale`, `mouse_y / scale` (renderer3d_impl.cpp:766–773).
  - The 2D backend always draws at `mouse_x / scale`, `mouse_y / scale` (renderer2d_impl.cpp:286–289).
  - The scene viewer sets `view_mode = k_side` for `--backend 2d` (scene_viewer.cpp:671) and never sets `mouse_x`/`mouse_y` (default 0), so a 2D marker would land in the top-left corner.
- The viewer's staged HUD flags follow one pattern: a `SceneScript` field (scene_script.hpp, e.g. `bool scoreboard`, line 670), a parse branch in `parseSceneArgs` (scene_script.cpp:627), and an assignment in the frame loop (scene_viewer.cpp:830 `if (script.scoreboard) {...}`).
- `SceneScript::width`/`height` (scene_script.hpp:422) hold `--size` in pixels.
- Scene scripts of this kind: `tools/scene_viewer/scenes/hud_build_stamp.sh` (shot function, both sizes). `hud_c` is a free name.
- `//tools/scene_viewer:scene_script` has 47 rdeps, all tools and test targets (the scene viewer, scene_trace, scene_replay, bench, the loopback harness); no game target.

## Design

### `scene_script.hpp`

A new leaf enum next to `SceneBackend`, and a field in `SceneScript` next to `scoreboard`:

```cpp
/// \brief Which hit marker `--hit-marker` stages over every shot.
/// \detail `k_confirmed`: the confirmed X in its normal colour. `k_blocked`: the confirmed X in the
///   blocked colour (the buckler's). `k_predicted`: the thin white predicted X alone. `k_both`:
///   the predicted X under the confirmed X in its normal colour, as a joined client sees a
///   prediction the host confirmed.
enum class SceneHitMarker { k_confirmed, k_blocked, k_predicted, k_both };

    /// `--hit-marker confirmed|blocked|predicted|both`: the hit marker drawn over every shot (see
    ///   SceneHitMarker); absent = none. Any other value is the parse error
    ///   `"unknown --hit-marker '<v>'"`; a later occurrence replaces an earlier one.
    std::optional<SceneHitMarker> hit_marker;
```

`parseSceneArgs`'s `\detail` flag list gains `--hit-marker`. A missing value gives the existing `"'--hit-marker' needs a value"` rule.

### `scene_viewer.cpp`

In the frame loop, next to the scoreboard block:

```cpp
if (script.hit_marker.has_value()) {
    scene.show_hit_marker = *script.hit_marker != SceneHitMarker::k_predicted;
    scene.show_predicted_hit_marker = *script.hit_marker == SceneHitMarker::k_predicted ||
                                      *script.hit_marker == SceneHitMarker::k_both;
    scene.hit_marker_blocked = *script.hit_marker == SceneHitMarker::k_blocked;
    scene.mouse_x = static_cast<float>(script.width) * 0.5F;
    scene.mouse_y = static_cast<float>(script.height) * 0.5F;
}
```

The mouse goes to the frame centre only with `--hit-marker`. The 2D backend (and 3D side view) then draws the marker where the 3D view does. In 2D the crosshair also moves to the centre, where the game draws it under a centred mouse. Without the flag nothing changes for any existing scene.

### Scene script `tools/scene_viewer/scenes/hud_c_hit_marker.sh`

Shape of `hud_build_stamp.sh` (cd to the repo root, `out="${1:-/tmp/unbound_sv/hud_c_hit_marker}"`, a `shot` function):

```
# The hit marker over the crosshair, each look at 1280x720 and 1920x1080, in 3D (first person) and
# 2D, on `ubd_tutorial` with the shipped HUD: confirmed (red X), blocked (the X in the buckler's
# blue), predicted (the thin white X alone) and both (the thin white X under the red one).
# Correct: each X centred on the crosshair, the same size in both sizes relative to the screen;
# blocked clearly blue and told apart from red at a glance; predicted thinner and white; in both
# the white X visible under the red one. Wrong: an X away from the crosshair or in a corner, a
# blocked X that reads red or purple, a predicted X as thick as the confirmed one.
# Over-corrected: a marker large enough to hide the target behind the crosshair.
# Run `bazel build //tools/scene_viewer` first; this only runs the already-built binary.
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"

out="${1:-/tmp/unbound_sv/hud_c_hit_marker}"
V=bazel-bin/tools/scene_viewer/scene_viewer
mkdir -p "$out"
for size in 1280x720 1920x1080; do
    for kind in confirmed blocked predicted both; do
        "$V" --out "$out/3d_${kind}_${size}" --map ubd_tutorial --hud configs/default.hud.cfg \
            --camera first --size "$size" --hit-marker "$kind" --at 100
        "$V" --out "$out/2d_${kind}_${size}" --map ubd_tutorial --hud configs/default.hud.cfg \
            --backend 2d --size "$size" --hit-marker "$kind" --at 100
    done
done
```

Executable like the other scenes. 16 shots.

### Blast radius

- `tools/scene_viewer/scene_script.hpp` (`:scene_script`, 47 rdeps, all tools and tests; no game target); a new enum and an optional field, no signature change.
- `scene_viewer.cpp` is the binary only.
- Size: 4 files, 1 module (tools/scene_viewer), about 15–25 coder turns.

### Derived data

None.

## Acceptance criteria

1. `parseSceneArgs` accepts `--hit-marker` with each of the four values and sets `hit_marker` to the matching `SceneHitMarker`. It rejects any other value with `unknown --hit-marker '<v>'`. Without the flag `hit_marker` is empty. The last occurrence wins.
2. `scene_viewer.cpp` sets the five `FrameScene` fields exactly as the Design block, and only when `hit_marker` is set.
3. `hud_c_hit_marker.sh` exists as given, is executable, and writes 16 shots when run on a machine with a GPU. The orchestrator runs it for the art critic.
4. `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

`parseSceneArgs` (in `scene_script_test.cc`, the tester's):
- `--hit-marker confirmed|blocked|predicted|both` each give the matching enum value; every other `SceneScript` field keeps its default.
- No `--hit-marker`: `hit_marker` is empty.
- `--hit-marker Blocked`, `--hit-marker ""` and `--hit-marker red` give `unknown --hit-marker '<v>'` with the value as typed.
- `--hit-marker` as the last argument gives `'--hit-marker' needs a value`.
- `--hit-marker blocked --hit-marker predicted` gives `k_predicted`.

Smoke: the art critic's judgement of `hud_c_hit_marker.sh`'s batch. Not a unit test.

Do not test: the drawn colours or sizes (render's own tests and the critic), the FrameScene assignment in `scene_viewer.cpp` (a binary without a test seam).

## Playtest steps

None added.
- **P-HUD-37:** delete "; unphotographed: the scene viewer cannot draw the hit marker" from its setup. Add after its last bullet: "The marker's look: `tools/scene_viewer/scenes/hud_c_hit_marker.sh` (art critic)." The networked flow stays human until the loopback-harness conversion pass.
- **P-WPN-27**, "Two-stage hit marker" bullet: stays. Its look is now also in `hud_c_hit_marker.sh`; its timing and counting are networked.

## Sequencing

1. Enum and field in `scene_script.hpp`, parse branch in `scene_script.cpp`. Builds alone.
2. The `scene_viewer.cpp` block.
3. The scene script.

Disjoint from PLAN-loopback-harness's files. That plan depends on `:scene_script` and rebuilds after step 1, but nothing in its use changes. Disjoint from PLAN-pa12-mov-a2: both touch only `tools/scene_viewer`, but that plan edits `BUILD.bazel` and `scenes/trace_*`, and this one neither.

## Out of scope / follow-ups

- The next PA-6 plans, in this order:
  - map-change panel and FFA score/flag column (ISSUE 26-09-15-12 (e));
  - match summary and highlight screens;
  - role tags and spot pings;
  - ImGui popups and the loadout combo (ISSUE 26-09-15-12 (c));
  - tutorial phase staging and an energy override for full lean (P-MOV-28).
- The stale "cannot" notes the triage found.

## Open questions

None.

## Ready checklist (planner)

- [x] The one public addition (enum, field) carries its Doxygen with the error text.
- [x] No numbers beyond the frame centre (width / 2, height / 2).
- [x] Current-state claims cited (renderer_api.hpp, renderer3d_impl.cpp, renderer2d_impl.cpp, scene_viewer.cpp, main.cpp).
- [x] No geometric premise needing a probe: the placement follows the renderers' code read for this plan. The critic judges the shots.
- [x] Playtest edits name the exact sentence; no new step.
- [x] No dependency edge; blast radius stated.
- [x] Open questions empty.
