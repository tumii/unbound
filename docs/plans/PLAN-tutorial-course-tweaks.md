# PLAN-tutorial-course-tweaks: the revolver as the tutorial's start gun, leg B's catch tube twice as tall

Status: ready
Pair: low
Backlog source: docs/backlog/ZZZ-housekeeping.md, RUNWAY > next > tutorial (first and third bullet)
Concept sources: none (no CSV row names the tutorial's inventory or course geometry).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Sibling: PLAN-tutorial-loadouts (the second bullet of the same backlog block; disjoint files, can run in parallel).

## Goal

> * tutorial:
>   * start gun pistol->revolver
>   * leg B catch-wall height shall be doubled.

The course hands out the revolver instead of the pistol, so the gun a newcomer learns to shoot is the one the newcomer loadouts (PLAN-tutorial-loadouts) give the light and medium suits. Pillar B's west catch tube rises to twice its height above the pillar top, so an overshooting blast jump from A is caught instead of carrying the player over B.

## Scope

- In: every tutorial inventory set that holds `k_pistol` holds `k_revolver` instead; the course texts that name the pistol name the revolver; pillar B's tube top at twice today's height above the pillar top; the regenerated `ubd_tutorial.json`.
- Out: the armory's pistol booth (`booth_pistol` stays, the pistol remains a choosable weapon); pillar B's 14 m stopper and its sweep; pillars A, C, D; the boss loadout; any weapon tuning; the newcomer loadouts file (PLAN-tutorial-loadouts).

## Current state

- `src/unbound/tutorial/steps.hpp` (`:steps`, header-only): `steps_detail::k_w1` (melee + pistol), `k_w2` (+ `disc_launcher_s`), `k_w3` (+ rubber grenade arm), `k_w4` (+ grapple arm) put `weapon::WeaponType::k_pistol` in slot 1 (lines 258-285). Row texts: `k_fire` task "Fire the pistol", message "Here is a pistol -- it is yours now. Aim with the mouse and fire with {fire}. {slot1} also selects it." (lines 379-381); `k_shielded` message "This box carries a shield. Hit it with the pistol." (line 399). Doxygen naming the pistol: line 24 (`Phase` \detail), lines 258 and 262 (set briefs), lines 768-770 (`weaponsForPhase`), line 786 (`spawnSlotForPhase`). `src/unbound/tutorial/director.hpp:57` says "k_fire grants the pistol".
- Pistol vs revolver (`unbound/common/weapon/weapons.hpp:89-114`, `magazine.hpp:27-31`): both `WeaponCategoryType::k_side_arm`, so every suit that takes one takes the other (`validateLoadout` reads the category). The revolver is semi-automatic (`.automatic` unset; one round per press), `hit_yield` 64 vs 31, magazine 6 vs 16. The shielded block (`tutorial/course.hpp:122-125`, 500 shield + 60 hitpoints) survives one revolver hit, so `k_shielded`'s `k_group_hit_or_cleared` still completes on the first hit and `k_disc` still has a box to destroy.
- `maps/ubd_tutorial_source/gen_tutorial.py`: `TUBE_TOP = TOP_Z + math.ceil(LIGHT_DISC_APEX) + math.ceil(LIGHT_H) + TUBE_MARGIN` (line 315) = 36 + 14 + 2 + 1 = 53 m, so the tube stands 17 m over the pillar top (`TOP_Z` 36.0). `pillars()` (line 1427) builds pillar B's stopper (`stopper_h` = ceil(13.036) = 14 m, 7 to 1 o'clock) and above it the tube (6 to 12 o'clock) from the stopper top to `TUBE_TOP`. `signs()` puts B's letter at `TUBE_TOP + LETTER_H` (line 1385). The module docstring (lines 11-12) describes the tube.
- `LIGHT_DISC_APEX` 13.036 m is course_dims' light `disc_jump_apex_mm`, a flight with the jet held throughout (`tools/course_dims/maneuvers.hpp`, `SuitDims` \detail: `thrust_z 1`).
- Relation tests on the tube today: `src/unbound/tutorial/map_test.cc` `PillarBsTubeIsTallerThanALightDiscJumpApexPlusTheSuit` (tube height ≥ light apex gain + light height: 17 m vs 14.836 m, margin 2.164 m), `PillarBsTubeClosesItsWestHalfAboveTheStopperAndLeavesTheEastOpen`, `EachPillarCarriesItsLetterOverItsTopAboveTheStopper`; `maps/ubd_tutorial_source/gen_tutorial_test.py` `test_only_pillar_b_has_a_tube_stepping_from_its_tube_clock_up_to_tube_top`, `test_bs_letter_stands_above_its_tube`.
- STATUS: `docs/status/modes.md` tutorial bullet ("pillar B's stopper is as tall as a light disc-jump apex, with a half-tube from 6 to 12 o'clock above it"). Open issues for the area: `low-26-12-01-12-tutorial-ring-segment-seams-sparkle.md`, `nit-26-11-10-15-tutorial-tunnel-port-leftovers.md`; neither is touched.

## Design

- Modules: `tutorial` (one header, one doc line in `director.hpp`), `maps/ubd_tutorial_source` (generator + regenerated JSON). No new file, no new dependency edge.
- `steps.hpp`: in `k_w1`..`k_w4` replace `weapon::WeaponType::k_pistol` with `weapon::WeaponType::k_revolver`. Texts:
  - `k_fire`: task "Fire the revolver"; message "Here is a revolver -- it is yours now. Aim with the mouse and fire with {fire}: one shot per press. {slot1} also selects it." (the "one shot per press" clause is new: the pistol was automatic, the revolver is not, and a newcomer who holds the button must not think it jammed).
  - `k_shielded`: message "This box carries a shield. Hit it with the revolver."
  - Every Doxygen line listed in Current state says "revolver" for "pistol" (`director.hpp:57` too).
- `gen_tutorial.py`: replace line 315 with
  ```python
  # Twice a light's best disc jump (rounded up) plus its height and a margin: the catch tube's
  # height over the pillar top.
  TUBE_H = 2 * (math.ceil(LIGHT_DISC_APEX) + math.ceil(LIGHT_H) + TUBE_MARGIN)
  TUBE_TOP = TOP_Z + TUBE_H
  ```
  `TUBE_H` = 2 × (14 + 2 + 1) = 34 m, `TUBE_TOP` = 70 m, B's letter centre at 76 m. Rewrite the docstring sentence (lines 11-12) to: "Pillar B's stopper is as tall as a light disc jump's apex (rounded up) and carries a catch tube from 6 to 12 o'clock above it, twice as tall over the pillar top as that apex plus a light suit and a margin". Then run `python3 maps/ubd_tutorial_source/gen_tutorial.py` and commit what it writes (`ubd_tutorial.json`; the layer PNGs are terrain only and should come out unchanged; commit whatever `--check` needs).
- Numbers: 2 (the backlog's "doubled"), `LIGHT_DISC_APEX`, `LIGHT_H`, `TUBE_MARGIN` unchanged.

### Public API sketch

The changed contract lines, as they will read:

```cpp
/// \brief Melee and the revolver.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w1 = { /* k_sword, k_revolver, k_none... */ };
/// \brief Melee, the revolver and the light disc launcher.
inline constexpr std::array<weapon::WeaponType, k_inventory_slot_count> k_w2 = { /* k_sword, k_revolver, k_disc_launcher_s, k_none... */ };

/// \brief The ego's inventory while `phase` is active, step(phase).weapons (the same set in
///   whichever suit the ego wears).
/// \detail k_name..k_melee: {sword, none...}; k_fire..k_shielded: {sword, revolver, none...} (the
///   revolver arrives on k_fire's entry); k_disc..k_leg_c: {sword, revolver, disc_launcher_s,
///   none...} (the disc launcher arrives on k_disc's entry); ... (rest unchanged). No phase's
///   set holds the pistol. Every set passes validateLoadout for the light, medium and heavy
///   suits. Pure.
[[nodiscard]] constexpr std::array<weapon::WeaponType, k_inventory_slot_count> weaponsForPhase(Phase phase);

/// \brief ... 1 (`k_weapon_1`, the revolver) otherwise. Pure.
[[nodiscard]] constexpr std::uint8_t spawnSlotForPhase(Phase phase);
```

Generator contract (docstring of the constant, see Design): pillar B's tube boxes reach `TUBE_TOP = TOP_Z + TUBE_H`, `TUBE_H = 2 * (ceil(LIGHT_DISC_APEX) + ceil(LIGHT_H) + TUBE_MARGIN)`.

### Blast radius

- `//src/unbound/tutorial:steps`: 21 dependents (`bazel query 'rdeps(//..., //src/unbound/tutorial:steps)'`), all in `tutorial`, `app` and their tests.
- `maps/ubd_tutorial_source/ubd_tutorial.json`: the baked tutorial map and its tests (`:tutorial_map_test`, the generator py_test).
- Size: 4 changed files (`steps.hpp`, `director.hpp`, `gen_tutorial.py`, `ubd_tutorial.json`), 2 modules, about 20 coder turns.

### Derived data

- `maps/ubd_tutorial_source/ubd_tutorial.json`: regenerated in this plan (the py_test runs `--check`).
- Kernel hash, snapshot version, replay format: untouched (no sim code; the tutorial map is never recorded as a match replay).
- Relation tests with their margins after the change: tube height ≥ light apex gain + light height: 34 m vs 14.836 m (margin 19.164 m, was 2.164 m); B's letter bottom (76 - LETTER_H/2 = 73 m) above `TUBE_TOP` (70 m): margin 3 m, as today; stopper ≥ light apex gain: 14 m vs 13.036 m, unchanged.
- `docs/status/modes.md` tutorial bullet: the orchestrator rewrites "with a half-tube from 6 to 12 o'clock above it" to say the tube stands twice a light disc-jump apex plus suit over the top, and names the revolver as the course's sidearm.

## Acceptance criteria

1. For every `Phase` p: `weaponsForPhase(p)` contains no `k_pistol`; for every p from `k_fire` on, slot 1 (`k_weapon_1`) is `k_revolver`; before `k_fire` slot 1 is `k_none` (unchanged).
2. Every `weaponsForPhase(p)` passes `validateLoadout` for the light, medium and heavy suit.
3. No `task`, `message`, `hint` or popup text in `k_steps` contains "pistol"; `k_fire`'s task and message and `k_shielded`'s message contain "revolver".
4. In the regenerated map, pillar B's tube top stands `TUBE_H` = 2 × (ceil(LIGHT_DISC_APEX) + ceil(LIGHT_H) + TUBE_MARGIN) above `TOP_Z`; the tube still closes the west half from the stopper top up and leaves 0° and 300° open; the stopper top is unchanged.
5. The tube's height over the pillar top is at least twice the measured light disc-jump apex gain plus the light suit's height (course_dims, live).
6. `python3 maps/ubd_tutorial_source/gen_tutorial.py --check` exits 0 on the committed tree.
7. The booth list still contains `booth_pistol` (the armory is unchanged).

## Test contract

- `weaponsForPhase` / `spawnSlotForPhase`: classes "before k_fire", "k_fire..k_shielded", "k_disc and later", every phase of each; boundaries k_melee → k_fire (slot 1 goes `k_none` → `k_revolver`). Rewrite the existing pistol assertions (`course_test.cc` `PistolFromFireThroughShieldedSelectsSidearmSlot`, `PistolAndDiscLauncherFromDiscOnNeverABallLauncher`; `director_test.cc` `ThePistolArrivesAtKFire`) to the revolver. Booth tests that equip the pistol (`ThePistolBoothEquips…`, `LeavingAndReenteringThePistolBooth…`, `course_test.cc`'s `k_base_set` sets) stay: the pistol is still a booth weapon.
- Step texts: no row text contains "pistol"; the two rows above name "revolver". Do not pin whole message strings.
- Map (`map_test.cc`): tighten `PillarBsTubeIsTallerThanALightDiscJumpApexPlusTheSuit` to 2 × (apex gain + light height) − 1 mm (relation, live course_dims measure); keep the west-half and letter tests. Generator test: tube boxes top at `g.TUBE_TOP` and `g.TUBE_TOP - g.TOP_Z == 2 * (ceil(apex) + ceil(light_h) + margin)` from the module's own constants.
- Smoke: a director run (existing `director_test` harness) from k_melee's completion into k_fire: the ego's `spawn.loadout.weapons[1]` is `k_revolver` and one fire press completes k_fire.
- Do not test: the revolver's damage, magazine or cooldown; the literal 34 m or 70 m in C++; text wording beyond the weapon name.

## Playtest steps

- P-MOD-88 Tutorial revolver and leg B tube (`./play --tutorial`, 3D, 1280x720; light, then a second run on the heavy picked via M at the map step for leg B only):
  - 2D rooms: at k_fire the revolver arrives and the line says one shot per press; the plain box falls to it; the shielded box takes a hit (task ticks) and survives until the disc; the boss is beatable with the revolver and the disc launcher. Wrong: the boss feels clearly harder than with the pistol (say how many tries), or a newcomer holds fire and nothing happens without reading the hint.
  - Leg B: blast-jump from A as the message says, overshooting on purpose (full jet, long aim). Correct: the tube catches you and you drop onto B. Wrong: you clear it. Over-corrected: from A's top the tube hides the B letter or reads as a tower rather than a catch wall; say which.

## Sequencing

1. `steps.hpp` + `director.hpp`: the four sets, the two rows' texts, the Doxygen lines. Builds alone; `//src/unbound/tutorial/...` tests that pin the pistol fail until the tester updates them (the orchestrator runs tester after coder).
2. `gen_tutorial.py`: `TUBE_H`, `TUBE_TOP`, the docstring; run the generator, commit `ubd_tutorial.json`. Builds alone.
Both steps touch files disjoint from PLAN-tutorial-loadouts; the two plans can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises: the tube only grows; the catch relation is measured live by the existing map test (course_dims). No probe run: the height is the developer's "double", not derived.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
