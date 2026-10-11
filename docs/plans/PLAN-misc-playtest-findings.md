# PLAN-misc-playtest-findings: dash shares per suit, a deeper chaingun, the debug window behind F3, an earlier flag reach

Status: ready (developer approved 2026-10-11: M1-M3 below)
High pair: no
Backlog source: docs/backlog/misc-playtest-findings.md
Concept sources: guidance/unbound - numbers - armors.csv rows ",energy,1000,2000,4000", ",energy-regen [per s],500,750,1000" and ",energy/dash,300,800,3200". The dash row has been stale since the last dash change (issue 26-10-03-06). This plan replaces it with the backlog's shares; the developer updates the CSV.
No `guidance/deviation-*.md` touches these rows.

The draft, quoted whole:
> * adapt dash balance again (from 80% for all to 50/65/80)
> * raise chaingun sound a bit, shall be more basedrum like
> * debug overlay only drawn with F3 (the moveable window with the stat tabs, too)
> * increase "reach for" flag arm extension range for another meter

Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Four playtest fixes in four separate modules, in one plan because each is a few lines. Four plans would cost four review and write-back rounds and save the coder no context, since every step needs only its own file.

1. The light gets two quick, weaker dashes per full bar, and the heavy keeps one big one. This is the "more small dashes vs. fewer strong ones" identity.
2. The chaingun stops sounding like a hiss and gets a low, punchy thump.
3. The free-floating "Player Debug" window stops cluttering every game and appears only with F3, together with the force widget.
4. The utility arm starts reaching for a flag one metre earlier, so the reach reads as deliberate.

## Decisions (developer, 2026-10-11)

- M1 Chaingun: the fire cue stays within 0.6 x the cooldown (the existing contract, so cues never overlap at full rate). "Bass-drum like" means a short falling low sine plus a soft low-passed click, which fuse into a deep "brrrt" at full rate.
- M2 Flag reach: presentation only. `k_flag_reach_lead_mm` goes 2 m -> 3 m. The sim's grab radius (`k_flag_grab_radius_mm`, `unbound/game/flag.hpp`) does not change.
- M3 Dash shares: light 50 %, medium 65 %, heavy 80 % of the energy pool (backlog). Cost: 500 / 1300 / 3200.

## Scope

- In:
  - (A) `k_suits` dash costs and their invariant;
  - (B) the chaingun fire recipe;
  - (C) `main.cpp` passes the F3 state to the HUD's debug-panel gate;
  - (D) `k_flag_reach_lead_mm`.
- Out:
  - Dash impulse rules (`dashImpulse`, `k_dash_jet_efficiency`), overcharge rules, the high issue 26-09-26-12 (double dash on a reused input).
  - The chaingun spin hum and fly-by.
  - Other debug overlays (F5 fly camera, FPS line).
  - The flag grab radius.
  - Editing `guidance/` (the developer does it).

## Current state

- (A) `unbound/common/suit/suits.hpp` `k_suits`:
  - Energies 1000 / 2000 / 4000, regen 500 / 750 / 1000 per s, `dash_energy_cost` 800 / 1600 / 3200. Each row is commented "80 % of the pool for every suit".
  - A `static_assert` demands `dash_energy_cost * 5 == energy * 4`, and the table Doxygen states that rule.
  - `suit_description.hpp` documents the field as "4/5 of `energy` for every row".
  - Consumers read the table, so nothing else holds the numbers:
    - `physics/suit.hpp` `dashImpulse` (proportional to cost) and `dashOverchargeNs` (cost / regen);
    - its `static_assert` "a level dash is strictly stronger from light to medium to heavy";
    - `render/hud_bar_values.hpp` `dashMarkerFractions` (one mark per affordable dash);
    - `unbound/game/loadout_stats`.
  - `physics/kernel_identity_test.cc` dashes every 173 ticks, so the pinned `k_kernel_identity_hash` changes.
  - STATUS "Dash" line (l. 49), PLAYTEST P-MOV-11/12, issue `low-26-10-03-06-armors-csv-dash-energy.md`.
- (B) `src/unbound/audio/sound_cues.cpp` `chaingunFire(w)`:
  - Two layers: a 3.2 kHz band-pass noise and a 1.8 kHz square click. Gain 0.22, `nominal_hz` 1800.
  - Length `k_chaingun_cue_share` 0.6 x cooldown minus `k_chaingun_cue_margin_ms`, i.e. ~40 / 30 / 24 ms for S / M / L (cooldowns 66.7 / 50 / 40 ms).
  - Sized s > m > l by `sized()` (factors 1, 0.84, 0.71).
  - Remote origin scales frequencies by 0.8 and gain by 0.7 generically.
  - Contract in `sound_cues.hpp` `cueRecipe` Doxygen, tests in `sound_cues_test.cc` (families differ, sized order, the chaingun fits its cooldown).
- (C) `src/unbound/app/main.cpp`:
  - `debug_overlay_visible` (l. ~1428, starts false) is toggled by F3 in `k_playing` (l. ~3006). It gates `FrameScene::debug_overlay`: the force widget and 2D force arrows.
  - The "Player Debug" ImGui window (`render/hud.cpp` `drawPlayerDebugPanel`, tab bar `PlayerDebugTabs`) is gated by `HudState::show_debug_panel`. That flag comes from `ShellHudInputs::show_debug_panel` (default true), which main.cpp never sets (l. ~4538), so the window is always on in both backends (`renderer3d_impl.cpp` l. 458, `renderer2d_impl.cpp` l. 158).
  - `tools/scene_viewer` sets the flag itself (`--debug-panel`).
  - KEYS.md F3 row: "Force widget / debug overlay (starts hidden; also the 2D force arrows)".
- (D) `src/unbound/animation/arm_pose.hpp` l. 109 `k_flag_reach_lead_mm = 2000.0 * mm`. Used by `flagReach` (weight ramps from 0 at grab radius + lead to 1 at the grab radius). Tests in `arm_pose_test.cc` use the constant by name.

## Design

### (A) Dash shares

- `unbound/common/suit/suits.hpp`:
  - Light `.dash_energy_cost = 500` with the comment `// 50 % of the pool`; medium `= 1300`, `// 65 % of the pool`; heavy stays 3200, `// 80 % of the pool`. Source: backlog M3.
  - Replace the 4/5 `static_assert` with one stating the design relation, "a heavier suit's dash takes a strictly larger share of its pool": for consecutive rows a, b, `a.dash_energy_cost * b.energy < b.dash_energy_cost * a.energy`. Message: "a heavier suit's dash takes a larger share of its pool".
  - Table Doxygen: replace the 4/5 sentence with "The dash's share of the pool rises strictly from light to medium to heavy (light 1/2, medium 13/20, heavy 4/5: the light affords two weaker dashes per full pool, the heavy one strong one)".
- `suit_description.hpp` field doc: "energy one dash spends; its share of `energy` rises with the suit (see `k_suits`)".
- `physics/suit.hpp`'s strength `static_assert` must still hold (light 500 and medium 1300 cost energy for a lighter suit's thrust). If it fails to compile, stop and report; do not weaken it.
- Kernel identity: re-run `bazel test //src/unbound/physics:kernel_identity_test` and paste the printed hash into `k_kernel_identity_hash`. That gets its own commit ("sim change: re-pin the kernel identity hash for the dash shares").
- Derived effects (by the existing rules, not new code):
  - overcharge per dash 1 s / ~1.73 s / 3.2 s;
  - level dash impulse light 5/8 and medium 13/16 of today's;
  - energy bar dash marks: light 2 (at 1/2 and full), medium 1 (at 65 %), heavy 1 (at 80 %).

### (B) Chaingun fire

`src/unbound/audio/sound_cues.cpp` `chaingunFire(w)`: keep `total_ms` and `click_ms` as computed today, and replace the recipe with

```cpp
SynthRecipe recipe{
    {tone(Waveform::k_sine, 160.0, 55.0, total_ms, total_ms - 0.5, 1.0, 0.5),
     noise(FilterKind::k_lowpass, 2500.0, 800.0, click_ms, click_ms - 0.2, 0.35, 0.707, 0.3)},
    0.32,
    160.0};
```

- Body: a sine falling from 160 to 55 Hz over the whole cue (the kick's pitch drop).
- Click: a low-passed noise transient of up to 4 ms.
- Gain 0.32 (up from 0.22: "raise a bit"; low frequencies sound quieter at equal amplitude).
- `sized()` stays, so M and L are deeper.

The numbers are tuning (engineering choice, confirmed by ear in the playtest), not contract.
The contract in `sound_cues.hpp` `cueRecipe` gains one sentence in the `k_fire` bullet: "The chaingun family's first layer is a k_sine whose end_hz is below its start_hz (a falling thump), and every chaingun's nominal_hz is below the pistol's."

### (C) Player Debug window behind F3

- `src/unbound/app/main.cpp`, where `shell_hud_inputs` is filled: `shell_hud_inputs.show_debug_panel = debug_overlay_visible;`. One F3 state now gates the force widget, the 2D arrows and the Player Debug window. It starts hidden and toggles only in game, as today.
- `src/unbound/render/view_state.hpp` `HudState::show_debug_panel` Doxygen: the game passes its F3 state (hidden until F3); `tools/scene_viewer` sets it from `--debug-panel`; the default stays true for other callers. `src/unbound/app/hud_state.hpp` `ShellHudInputs::show_debug_panel`: add `/// The F3 debug state (main.cpp's debug_overlay_visible); gates the Player Debug window.`
- No new key, no config key. KEYS.md F3 row becomes "Force widget, debug overlay and Player Debug window (start hidden; also the 2D force arrows)". That is orchestrator write-back.

### (D) Flag reach lead

`src/unbound/animation/arm_pose.hpp`: `k_flag_reach_lead_mm = 3000.0 * mm`. The Doxygen keeps "presentation only, the grab radius is unchanged".

### Write-back for the orchestrator (not the coder)

- STATUS l. 49 "Cost 4/5 of the pool (800/1600/3200)" -> "Cost 1/2, 13/20, 4/5 of the pool (500/1300/3200)", plus the new kernel hash on l. 23.
- Issue 26-10-03-06: the CSV row should now read 500,1300,3200.
- KEYS.md F3 row.
- PLAYTEST P-MOV-11/12 replaced by the steps below.

No dependency edge changes. Threads: none. Wire and map formats: none.

### Public API sketch

No new functions. The changed public declarations and contracts:

```cpp
// unbound/common/suit/suit_description.hpp
I32 dash_energy_cost;  ///< energy one dash spends; its share of `energy` rises with the suit (see `k_suits`)

// unbound/common/suit/suits.hpp, k_suits Doxygen (replaces the 4/5 sentence)
/// ... 0 < dash_energy_cost <= energy (a full pool affords a dash); the dash's share of the pool
///   rises strictly from light to medium to heavy (`a.dash_energy_cost * b.energy <
///   b.dash_energy_cost * a.energy` for each lighter a before heavier b), so the light affords
///   more, weaker dashes per full pool than the heavy.

// src/unbound/audio/sound_cues.hpp, cueRecipe Doxygen, k_fire bullet (added sentence)
///     The chaingun family's first layer is a k_sine whose end_hz < start_hz (a falling
///     thump), and every chaingun's nominal_hz is below the pistol's (local origin).

// src/unbound/render/view_state.hpp
/// \brief Gates the free-floating "Player Debug" ImGui window (`drawPlayerDebugPanel`) in both
///   backends' `drawFrame`. The game passes its F3 debug state (hidden until F3, toggled with the
///   force widget); `tools/scene_viewer` sets it from `--debug-panel`. Defaults to true.
bool show_debug_panel = true;

// src/unbound/animation/arm_pose.hpp
/// \brief How far past the grab radius (horizontal) the arm starts reaching for a flag
///   (presentation only, the grab radius is unchanged).
inline constexpr MilliMeterF64 k_flag_reach_lead_mm = 3000.0 * mm;
```

## Acceptance criteria

1. (A) Light, medium and heavy dash costs are 1/2, 13/20 and 4/5 of their pools. The share `static_assert` replaces the 4/5 one, and the table and field docs match.
   For every suit: `0 < cost <= energy`, a full pool affords at least one dash, and the light affords strictly more dashes per full pool than the heavy.
   `physics/suit.hpp`'s strength `static_assert` still compiles unchanged.
2. (A) `k_kernel_identity_hash` is re-pinned in its own commit and nothing else in that commit changes. All other tests pass with no tuning literal edited.
3. (B) Every chaingun size (S, M, L): the cue still fits 0.6 x its cooldown. The first layer is a sine falling in pitch; nominal_hz is below the pistol's; S > M > L still holds; the chaingun differs from every other family.
   Remote chaingun cues are still lower and quieter than local ones.
4. (C) In a 3D and in a 2D game the Player Debug window is not drawn until F3. F3 shows it together with the force widget (2D: arrows), and F3 again hides both. `tools/scene_viewer` behaves as before (`--debug-panel`).
5. (D) The arm starts reaching at grab radius + 3 m for every arm item that can handle a flag (`armCanHandleFlag`). The weight is 1 at the grab radius as before.
6. `bazel test //...`, `//:smoke`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` are all green.

## Test contract

- (A) `unbound/common/suit/suits_test.cc`:
  - The share strictly rises light < medium < heavy (cross-multiplied, no literals).
  - `energy / dash_energy_cost` (integer) of the light is greater than the heavy's, and at least 1 for every suit.
  - The existing invariant test stays.

  Already relation-based, should pass untouched:
  - `physics/suit_test.cc` dash tests;
  - `render/hud_bar_values_test.cc` `dashMarkerFractions`;
  - `loadout_stats` tests.

  If one of them pins 4/5 or a cost literal, rewrite it as a relation. Do not re-pin the number.

  Must not test: the costs 500 / 1300 / 3200 or the 50 / 65 / 80 % shares as literals.
- (B) `src/unbound/audio/sound_cues_test.cc`:
  - For S, M, L: `layers[0].wave == k_sine` and `layers[0].end_hz < layers[0].start_hz`.
  - For S, M, L: `nominal_hz` < the pistol's `k_fire` `nominal_hz` (local origin).
  - Existing tests (families differ, sized order, fits cooldown, remote below local) stay.

  Must not test: the 160 / 55 Hz, 2500 / 800 Hz, gain 0.32 values, or the rendered PCM.
- (C) No unit test: main.cpp is not under test, and `hudStateInputFrom` already passes `show_debug_panel` through (`hud_state_test.cc`). The reviewer checks the one assignment; the playtest confirms it.
- (D) `src/unbound/animation/arm_pose_test.cc` already tests through the constant by name. Nothing new is needed; it must stay green without edits.

  Must not test: the 3000 mm value.
- Smoke: `tools/run_tests.sh` (`//:smoke` includes the dash and kill-cam smokes) is green after (A).

## Playtest steps

The orchestrator replaces P-MOV-11/12 and adds AUD, HUD and ARM steps. Settings: `testbed` map, `bots 1`, tdm, `respawn_delay_s 3`, 3D mesh, then repeat (A) and (C) in 2D.

- (A) Dash bar, each suit at full energy, double-tap jet + direction:
  - Light: one dash leaves half the bar, a second dash right away empties it; each is visibly weaker than before (5/8). Ready again ~2 s per dash (1 s overcharge + 1 s regen). Energy bar: two dash marks (half and full).
  - Medium: one dash leaves ~1/3 bar, and no second dash until it refills to 65 % (one mark at 65 %).
  - Heavy: unchanged from the last version (one mark at 80 %, ~32 m/s up-lunge, 3.2 s dead arm).
  - Wrong: light still one dash per bar; medium two.
  - Over-corrected: light dashes too weak to matter in a fight; light chaining two dashes feels like a teleport.
  - Tutorial "Dash over the wall" as light with an up-forward dash still clears it. If it no longer does, report it: the fix is a map edit, not the dash.
- (B) Chaingun S, M and L, hold fire at a wall, first and third person, then a bot firing at you from 20 m:
  - Correct: a deep, punchy "brrrt", louder than before but not over disc fire or explosions. L deepest, S tightest. Remote fire duller and quieter.
  - Wrong: the old hiss/click.
  - Over-corrected: a boomy rumble that masks other cues, or barely audible on laptop speakers. Name the speaker type.
- (C) Start any game (3D, then 2D): no Player Debug window. F3: window and force widget/arrows appear; F3 again: both gone. Spectating (F8) the window stays as last toggled.
  - Wrong: the window shows at start, or F3 toggles only one of the two.
- (D) Light with grenades and medium with mines, walk toward a dropped enemy flag on flat ground: the utility arm starts extending at about 4.5 m horizontal distance (1 m earlier than before) and is on the flag at the grab. Same with the flag at home.
  - Wrong: no change.
  - Over-corrected: the arm reaches while you are clearly passing by.

## Sequencing

Each step is one commit and builds and tests green on its own. The steps are independent, so do them in this order but treat none as a prerequisite of another.

1. (C) `main.cpp` assignment and the two Doxygen updates.
2. (D) `k_flag_reach_lead_mm` 3000 mm.
3. (B) `chaingunFire` recipe and the `cueRecipe` contract sentence.
4. (A) `k_suits` costs, comments, the replaced `static_assert` and the docs.
5. (A) Re-pin `k_kernel_identity_hash` (sim change, own commit).
6. Tester: the (A) and (B) relations above.

Parallel: (A) touches `unbound/common/suit` and the kernel test; (B) `src/unbound/audio`; (C) `src/unbound/app/main.cpp`, `render/view_state.hpp`, `app/hud_state.hpp`; (D) `src/unbound/animation/arm_pose.hpp`.
This plan can run alongside PLAN-killcam-slowmo (disjoint files).
(D) shares `arm_pose.hpp` with the queued model-series plans (PLAN-held-arm-reach, PLAN-arm-actions). A one-constant edit merges trivially, but the orchestrator should merge this plan before those start, or rebase it.
Step 5 changes the kernel hash, so no other plan that re-pins the hash should be in flight at the same time.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no new functions; changed contracts stated).
- [x] Every number has a source (M1-M3, backlog, engineering choice marked as tuning).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (table data only; the hash is re-pinned on purpose).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
