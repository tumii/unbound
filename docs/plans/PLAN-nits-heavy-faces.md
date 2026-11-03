# PLAN-nits-heavy-faces: heavy helmets show only their eyes

Status: ready
Pair: normal (code deletion across the suit mesh builders and their tests; render only)
Backlog source: docs/backlog/some-additional-nits.md:
> * remove facial features from heavy armors (only eyes, no additional armors/mandibles, yet)

Developer decisions (planning session):
- all three factions' heavy-only chin parts go: DEEP's two chin plates, MERC's two chin plates and CORE's milky chin dome;
- MERC's heavy keeps its 4 visor stitch marks (they belong to the visor);
- the chin code and its tests are deleted, not switched off (git keeps them).

Concept sources: `docs/background/deep.md` Suit style "Heavy. ... shell plates bolted on over chest, shoulders, chin and lower face". The developer's "no ... yet" defers the chin and lower-face part. No `guidance/` row.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The heavy suits' faces read like the lighter suits': helmet and eyes. The chin plates read faintly anyway (issue 26-10-18-13 (c)), and the developer wants the heavy look rebuilt later from larger shells.

## Scope

- In: delete
  - `ArmorLayout::chin_shell` (DEEP) and `MercArmour::chin_shell` (MERC), with every use;
  - DEEP's chin plates (`chinPlates`, the DEEP chin-plate function, `k_chin_plate_bottom_mm`, `k_mandible_*`);
  - MERC's `mercChinShell`;
  - CORE's `k_head` dome site (`case BodyPartKind::k_head` in the dome sites, `k_dome_chin_share_x/_y`, `k_dome_chin_rise`);
  - the tests and Doxygen clauses that state them.
- Out:
  - The helmets themselves: DEEP's compound-optics dome with its built-in chin guard (all suits), CORE's twin domes and longer chin (all suits), MERC's slit, stitches and blades.
  - Every other heavy shell: CORE chest, shoulders, shins and feet domes; DEEP and MERC chest, shoulder, shin and boot shells.

## Current state

- `unbound/modelling/suit/armor.hpp` (`//unbound/modelling:suit`, 393 dependents):
  - `ArmorLayout::chin_shell` (line 52, doc line 27); rows light/medium `false`, heavy `true` (lines 90, 111, 132);
  - `armorLayoutExtends` compares it (lines 279, 298);
  - `armorReach` gives `k_head` and `k_jaw` 0 whatever it is (line 236).
- `src/unbound/render/merc_armour_mesh.hpp` (`:merc_armour_mesh`, 27 dependents): `MercArmour::chin_shell` (line 29), heavy row `true` (line 56), `mercArmourExtends` (line 81).
- `src/unbound/render/suit_mesh.cpp` (`:suit_mesh`, 25 dependents):
  - chin plate constants at lines 1781-1787;
  - `chinPlates` (line 1799) and DEEP's chin plates (from line 1844);
  - `mercChinShell` (line 2236), dispatched at line 2411;
  - the head's armour at line 2969 (`layout.chin_shell && style.helmet == k_compound_optics`);
  - the CORE dome sites' `case BodyPartKind::k_head` (line 2865) with `k_dome_chin_share_x/_y` and `k_dome_chin_rise` (lines 2604-2606).
- `src/unbound/render/suit_mesh.hpp` Doxygen:
  - line 228: the head armour empty "without `A.chin_shell`";
  - lines 353-370: the `k_head` clause's chin plates;
  - lines 671-673: the CORE shell list "... both `k_foot` and `k_head`";
  - line 721: MERC "`k_head` without `M.chin_shell`".
- Tests naming them:
  - `suit_mesh_test.cc`: lines 675, 2326, 2605, 3608, the chin-plate block from line 3739, line 5040, and the head dome at line 6776;
  - `merc_armour_mesh_test.cc`: line 374.
- `docs/issues/low-26-10-18-13-heavy-silhouette-and-viewer-gaps.md` item (c) is about these plates. It is moot after this plan; the orchestrator drops (c). The issue stays open for (a) and (b).

## Design

- Delete the fields, their row values and their `...Extends` clauses. Delete the functions and constants listed under Scope, and anything that becomes unused through them; `scripts/unused_deps.py` and the compiler's unused warnings show it.
- A heavy's head part becomes what a medium's is:
  - DEEP (`k_compound_optics`): armour empty, shell empty;
  - MERC (`k_faceted_plates` with the slit helmet): armour empty;
  - CORE (`k_grown_muscle`): shell empty.
- Doxygen:
  - `suit_mesh.hpp` line 228: the head's armour layer is "empty for every suit and style";
  - lines 353-370: the head clause keeps the helmet base and drops the chin-plate sentences;
  - lines 671-673: the CORE heavy shell list ends at "both `k_foot`";
  - line 721: drop the `chin_shell` condition;
  - `armor.hpp` line 27 and `armorLayoutExtends`'s `\brief`: drop `chin_shell`.
- Tests: delete the chin-plate block and the head dome test, and retarget the lines that branch on `chin_shell` to "the head's armour (and CORE's head shell) is empty for every suit". List them under "Tests I rewrote or deleted".
- No new code, no new constant.

### Public API sketch

```cpp
/// (armor.hpp) ArmorLayout without `chin_shell`; `armorLayoutExtends` compares every remaining
///   shell plate (`shin_shell`, `boot_shell`, `chest_shell`, `shoulder_shell`).
/// (merc_armour_mesh.hpp) MercArmour without `chin_shell`; `mercArmourExtends` likewise.
/// (suit_mesh.hpp, buildSuitMeshes) `k_head`: base `buildHelmetStyleMeshes(suit, style.helmet)
///   .shell`; armour and shell empty for every suit and every style.
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `unbound/modelling/suit/armor.hpp` | `//unbound/modelling:suit` | 393 |
| `src/unbound/render/merc_armour_mesh.hpp` | `:merc_armour_mesh` | 27 |
| `src/unbound/render/suit_mesh.hpp` | `:suit_mesh` | 25 |

`armor.hpp` loses one field: its own commit, step 1, after which nothing reads the field. Expected size: 6 files (`armor.hpp`, `merc_armour_mesh.hpp`, `suit_mesh.hpp/.cpp`, `suit_mesh_test.cc`, `merc_armour_mesh_test.cc`), modules modelling and render, about 50 coder turns.

### Derived data

- No sim reads `chin_shell`, so the kernel hash must stay; `kernel_identity_test` is the check.
- The relation tests (arm reach, stows, view cover) only gain room: removed geometry never narrows a margin.
- Scene scripts: `faction_b_heads.sh`'s "Correct" text names the DEEP helmet's chin guard. That guard is the helmet's own, which stays, so no script changes.

## Acceptance criteria

1. `grep -rn 'chin_shell\|chinPlates\|mercChinShell\|k_mandible_\|k_dome_chin_' src unbound tools` finds nothing.
2. For every suit and every faction style, `buildSuitMeshes`' `k_head` part has an empty armour layer and an empty shell layer.
3. The heavy MERC helmet keeps 4 stitch marks (`mercStitchRights(k_heavy)` unchanged); every heavy keeps its optics.
4. `kernel_identity_test` passes with the hash unchanged.
5. `tools/run_tests.sh` and the merge gates pass.

## Test contract

- `buildSuitMeshes`, every `SuitType` x every faction style: `k_head` armour and shell empty; its base is the helmet shell as before.
- `armorLayoutExtends` and `mercArmourExtends`: still true light -> medium -> heavy; a layout with fewer chest chevrons than its lighter one is still rejected (an unchanged class, re-run).
- CORE heavy: shells non-empty exactly for chest, both shoulders, both shins and both feet.
- Must not be tested: counts of removed vertices, any literal of the deleted constants.

## Playtest steps

P-REN-64 (next free in REN after P-REN-63):
- Setup: `./play`, 1280x720, a heavy in each team colour.
- Check the model viewer or the third-person front view at 1.5 m and 5 m. Correct: DEEP, MERC and CORE heavies show helmet and eyes only; no plates on the chin and no milky dome on the CORE chin.
- Art critic: `faction_b_heads.sh`, `deep_plates_a_standing.sh`.

## Sequencing

1. `armor.hpp` and `merc_armour_mesh.hpp`: delete the fields and their `Extends` clauses. In the same commit, delete their readers in `suit_mesh.cpp` and the tests that branch on them, so the tree builds: these are the head-armour dispatches at lines 2411 and 2969, and the plate functions that become unreferenced. Commit.
2. `suit_mesh.cpp`: delete the CORE head dome site and its constants. `suit_mesh.hpp`: the Doxygen above. The remaining test retargets. Commit.

Shares no file with any other ready plan (no other plan edits `armor.hpp`, `merc_armour_mesh.hpp` or `suit_mesh.*`).

## Out of scope / follow-ups

- The larger heavy shells in `playtest-findings-11-02.md` (DEEP breast and shin chevrons, glow on the inner side), which may bring a chin part back.

## Open questions

None.
