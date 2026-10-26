# PLAN-tutorial-finale: through the tunnel, up the crater, take the CORE flag home

Status: ready (after PLAN-tutorial-finale-map and PLAN-tutorial-loadout-screen)
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md:
- "Flag and finale: enemy flagstand is, as described, in the NW corner; own flagstand is right next to the staring position, just north of it, so it is not part of the initial slice";
- the target list: "shooting part: ... target will be north-tunnel entrance once every bot was destroyed once; then, target is bottom of volcano, becomes last respawn; target enemy flag; target capture flag -> done";
- the map layout: "NW corner holds the largest mountain/volcano ... in the very edge of the map, there is a flag stand with the CORE flag. The volcano crater is ... orange glowing hole".

Concept sources: guidance/unbound - gametypes.csv (ctf: grab the enemy flag, capture at the own stand while the own flag is home); guidance/unbound - core features.csv (the flag as the game's objective). Series: plan 10b of 11, the last.
Owner of the plan: planner + developer.

## Goal

The tutorial ends on the game's objective:
- the tutor sends the player into the tunnel, up the glowing crater and over the rim to the CORE flag;
- the player carries it back to their own DEEP stand next to the start;
- a real capture completes the tutorial.

Until then the flags stay out of the HUD, so earlier lessons are not cluttered.

## Decided with the developer

- The CORE stand is on the crater's rim at its NW, in the map's corner. The DEEP stand is just north of the start, outside the 2D slice.
- Steps: the tunnel entrance, then the volcano bottom (the last respawn, pickable on M), then grab the enemy flag, then capture.
- A carrier who dies drops the flag by the game's rules: it lies where it fell and returns after `flag_return_s`. The tutor only respawns the player at the volcano bottom.
- The capture is a real `FlagEvent::k_captured` (the ego is DEEP). It completes the tutorial: `completed` is set and `tutorial_completed = 1` is written.
- The crater glows orange. Map colours cannot exceed 1.0 and only emissive draws bloom (`render/glow_tuning.hpp` `k_bloom_threshold`), so the glow is a tutorial-drawn disc using the existing per-draw glow (`render/glow.hpp`); no shader work.

## Scope

- In:
  - two flag-stand objectives in the generator;
  - phases `k_tunnel`, `k_volcano`, `k_grab`, `k_capture`; rules `k_flag_grabbed`, `k_flag_captured`; unlock `k_flags`;
  - the HUD flag gate (`TutorialView::show_flags`);
  - the crater glow (`TutorialView::glows` → `FrameScene::course_glows` → a glowing disc in 3D);
  - the final `k_done` text;
  - tests.
- Out:
  - CTF mode or scoring changes (the session stays roam with two teams);
  - flag physics;
  - the map geometry (finale-map);
  - any later "part 2".

## Current state

After the previous tutorial plans:
- Phases end `... k_bots, k_loadout, k_done`; `k_phase_count` 35.
- Zones `tunnel_entrance`, `volcano_bottom` (linked spawn zone) and `crater_glow` exist (finale-map).
- The session is `tutorialModeRules()`: roam, team_count 2. Ego DEEP (2), boss and bots CORE (1).
- Flags:
  - `GameServer` seeds `WorldState::flags` from the map's `k_flag_stand` objectives in every mode (`initialFlags`);
  - `resolveFlagTouches` emits `FlagEvent`s: capture > grab > return. The ego's id is 0; a timed return has agent 0 too, but its kind is `k_returned`;
  - the tutorial map declares no objectives today (`"objectives": []`).
- `FrameScene::flags`/`flag_stands`; the 3D backend draws flag highlights from `ui::flagHighlights(s.flags, ...)` (`renderer3d_impl.cpp`).
- `TutorialView::show_teams` gates the team HUD; `TutorialView::props` (armory) is the precedent for tutorial draws.
- The entity renderer takes a per-draw glow value (`glowForAlpha(GlowLevel, alpha)`).

## Design

### Map (gen_tutorial.py)

`"objectives"` gains two entries (`ground_relative: true`):
- CORE (team 1) at the rim's NW: `CRATER_C + (CRATER_R + 2)·(cos 135°, sin 135°)`, i.e. (-266.0, 236.0), on the rim ring and inside the map;
- DEEP (team 2) at (-190, 24): north of the start (-190, 0), past the belt (|y| <= 14) and outside the slice.

These are the only flags on the map. They exist from the session's start; the HUD gate below hides them until the grab step.

### Course (steps.hpp)

After `k_loadout`, before `k_done`; `k_phase_count` 39. Weapons `k_w4` / 2, group 9.

| phase | target | rule | pickable | opens | task | message |
|---|---|---|---|---|---|---|
| `k_tunnel` | `tunnel_entrance` | `k_in_zone` | no | | "Find the tunnel" | "On the armory's ground floor a tunnel leads north under the hills. Find its entrance." |
| `k_volcano` | `volcano_bottom` | `k_in_zone` | yes | | "Reach the volcano" | "Follow the tunnel to its end -- ski the half pipe if you like. It opens at the bottom of the volcano." |
| `k_grab` | none | `k_flag_grabbed` | no | `k_flags` | "Take the CORE flag" | "The enemy flag stands on the crater's rim, high above. Climb the ledges and grab it." |
| `k_capture` | none | `k_flag_captured` | no | | "Capture it" | "Carry it home to your own flag, just north of where you started. If you die, the flag drops -- go back and get it." |

`k_done`'s message becomes: "Flag captured -- the tutorial is complete! Free play is unlocked. Explore, or press Escape for the menu."

Rules:
- `k_flag_grabbed`: a `FlagEvent` of kind `k_grabbed` with agent 0 and `flag_team == k_core_team` since the step's entry;
- `k_flag_captured`: a `k_captured` event with agent 0 since the step's entry.

The marker: `k_grab` and `k_capture` have no target zone, so no marker box; the flag highlights (now shown) point the way.

### HUD gate

- `Unlock::k_flags` opens at `k_grab`. `TutorialView::show_flags` is true when it is in force or completed.
- While a tutorial runs with `show_flags` false, the shell sets `FrameScene::show_flag_markers = false`, and the 3D backend skips the flag highlights. The flags themselves still draw as world objects.
- `show_flag_markers` defaults to true outside the tutorial, so nothing changes there.
- If another HUD element points at flags (the compass's flag marks, the score element's flag columns), it reads the same flag. The score element is already hidden by `show_teams`.

### Glow

- The director lists one `TutorialGlow` per glow zone: today `crater_glow`. It has the zone footprint's centre and radius, z = span min + 0.05, and colour `k_crater_glow_rgb` = (1.0, 0.45, 0.1).
- The shell copies it into `FrameScene::course_glows` (`CourseGlow`).
- The 3D backend draws each as a flat cylinder (height 0.1 m) with `glowForAlpha(GlowLevel::k_bright, 1)`.
- It is visible from k_name on (the crater is always orange); the draft: "orange glowing hole".

### Director

- `afterTick` reads `events.flags` for the two rules.
- Entering `k_done` completes the course as today; the completion write follows.
- The respawn anchor after `k_volcano` is the volcano bottom.
- Deaths with the flag follow the game's rules; nothing special.

### Dependencies

No new edges (tutorial reads state events; shell, ui, render as for props). No wire or kernel change. The orchestrator updates STATUS, KEYS (none), PLAYTEST, and MAP (the objectives).

### Public API sketch

`steps.hpp`:
- `Phase::k_tunnel`, `k_volcano`, `k_grab`, `k_capture`;
- `CompletionRule::k_flag_grabbed` ("an ego (agent 0) k_grabbed FlagEvent on a k_core_team flag since the step's entry");
- `CompletionRule::k_flag_captured` ("an ego k_captured FlagEvent since the step's entry");
- `Unlock::k_flags`;
- the rows and the derived-function docs (targets `tunnel_entrance`, `volcano_bottom`; group 9).

`src/unbound/ui/tutorial_view.hpp`:

```cpp
/// \brief A glowing disc the 3D view draws for the course (the crater floor). Millimetres,
///   world frame; colour channels in [0, 1].
struct TutorialGlow {
    double center_x_mm = 0.0, center_y_mm = 0.0, center_z_mm = 0.0;
    double radius_mm = 0.0;
    float red = 0.0F, green = 0.0F, blue = 0.0F;
};
// TutorialView gains:
/// \brief Whether HUD flag markers show: the k_flags unlock (from k_grab), true once completed.
bool show_flags = false;
/// \brief The course's glowing discs, from the first view on (one per glow zone: crater_glow).
std::vector<TutorialGlow> glows;
```

`src/unbound/render/renderer_api.hpp`:

```cpp
/// \brief A glowing disc (3D only): centre, radius, colour; drawn at GlowLevel::k_bright.
struct CourseGlow {
    Vec3d center_mm;
    double radius_mm = 0.0;
    RenderColor color;
};
// FrameScene gains:
//   std::vector<CourseGlow> course_glows;   // main-shell-owned like course_markers
//   bool show_flag_markers = true;          // false: the 3D backend skips the flag highlights
```

`src/unbound/tutorial/course.hpp`: `k_crater_glow_zone_name = "crater_glow"`. `resolveCourseMap` requires "tunnel_entrance", "volcano_bottom" (through `targetZoneName`) and "crater_glow" (after the bot zones). `CourseMap::glow_zone`. `k_crater_glow_rgb` (engineering: a lava orange).

`director.hpp` (docs): the two flag rules in `afterTick`; `view()` fills `show_flags` and `glows`.

## Acceptance criteria

1. The baked map has exactly two flag stands: CORE on the rim's NW, DEEP north of the start, both outside the 2D slice (|y| > 14). resolveCourseMap has no problems.
2. `k_steps` has 39 rows; the four rows follow `k_loadout` as designed; `k_volcano` is pickable.
3. Before `k_grab`, no flag highlight is drawn in the tutorial; from `k_grab` on (and after completion) they are. Outside a tutorial they always are.
4. `k_grab` completes only on the ego's grab of the CORE flag. `k_capture` completes only on the ego's capture. Entering `k_done` sets `completed` and writes `tutorial_completed = 1`.
5. Dying while carrying drops the flag (the game's rule). The ego respawns at the volcano bottom, and the flag returns home after `flag_return_s` unless re-grabbed.
6. The crater floor shows a glowing orange disc in 3D at every phase. The 2D view and the scene viewer are unchanged.
7. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

Do not pin texts or the colour value.

- map_test: two `k_flag_stand` objectives; team 1 within 3 m of the rim's NW point on the rim; team 2 within 10 m of (-190, 24); both |y| > 14.
- steps_test:
  - rows, targets and pickable as designed;
  - `unlocksAt(k_grab)` has `k_flags` and `unlocksAt(k_volcano)` does not.
- director_test:
  - `advanceTo(k_grab)`:
    - an injected `FlagEvent{k_grabbed, agent 0, flag_team 1}` advances it;
    - the same with `flag_team 2`, or with agent 102, does not;
    - a `k_returned` event with agent 0 does not;
  - at `k_capture`:
    - `FlagEvent{k_captured, agent 0}` completes the course (`view().completed`);
    - agent 5 does not;
  - `view().show_flags` false before `k_grab`, true from it;
  - `view().glows` holds one disc at `crater_glow`'s centre and radius from the first view on.
- Shell (frame-assembly test):
  - a tutorial view with `show_flags` false gives `show_flag_markers` false; true gives true; outside a tutorial, true;
  - `course_glows` mirrors `glows`.
- End-to-end (director_test, real physics):
  - resetAgent the ego onto the CORE stand at `k_grab`, tick until the grab;
  - resetAgent it onto the DEEP stand (the own flag at home), tick until the capture;
  - the view completes.

## Playtest steps

P-MOD-17 (new; tutorial from the loadout step; any suit):
1. Target: the tunnel entrance on the armory's ground floor. The tunnel and its half pipe lead to the crater floor, which glows orange, with a bloom halo at the default `glow_percent`.
2. Climb the ledges. On the rim the CORE flag stands at the NW; the flag markers appear when the grab step starts.
3. Grab, then fly home south-east to your stand north of the start. Die once on the way: the flag drops, you respawn at the volcano bottom, go back for it.
4. Capture: "Flag captured -- the tutorial is complete!", and the config's `tutorial_completed` becomes 1.
5. Earlier steps (2D lessons, legs, armory): no flag markers on screen.

## Sequencing

1. Generator objectives; regenerate; map test.
2. ui/render/shell: `show_flags`, `TutorialGlow`, `CourseGlow`, `show_flag_markers`, the 3D skip and the disc draw, the frame-assembly mirror; tests.
3. course (glow zone and names), steps (rows, rules, unlock, `k_done` text), director (rules, view fields); tests.

Not in parallel with other tutorial plans that touch steps.hpp or the generator.

## Open questions

None.

## Ready checklist (planner)

- [x] Every new type and field has a `\brief`.
- [x] Every number has a source:
  - the draft (stands' places);
  - map constants;
  - engineering colour named.
- [x] No new dependency edge.
- [x] Simulation invariants hold: flags are the game's own; the director only reads events.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
