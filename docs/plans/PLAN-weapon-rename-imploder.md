# PLAN-weapon-rename-imploder: wrist crossbows become Impaler XS / Imploder XS, ex-tip impalers become Imploders

Status: ready
Pair: low (mechanical search and replace; every name is in the table below; no sim, wire, thread or geometry change)
Backlog source: none (developer request in the planning session of 2026-11-30)
Concept sources: guidance/unbound - numbers - weapons.csv rows ",small ex-tip impaler,s,...", ",medium ex-tip impaler,m,...", ",large ex-tip impaler,l,..."; guidance/unbound - weapons - public summary.csv row ",wrist crossbow,\"arrow projectile, singleshot\"," (the names change, the rows' numbers do not; the CSVs are human-owned and stay as they are, see Out of scope)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The one-bar side arms are the smallest impalers, so they are named for that family: the wrist crossbow becomes the **Impaler XS**. Its explosive-tip variant becomes the **Imploder XS**, and the ex-tip impalers S/M/L become **Imploder S/M/L**. One vocabulary in game, configs, maps, code and tests (developer decision: names and ids, one plan; old config tokens are not accepted).

## Scope

- In:
  - The five `WeaponType` enumerators, their `name` tokens, `display_name`s and the ex-tip `family` (table below).
  - Every identifier, file name, Bazel target, string literal and code comment in `src/`, `unbound/`, `tools/`, `maps/`, `scripts/` that spells the old names (mapping rules below).
  - The tutorial map regenerated (`maps/ubd_tutorial_source/ubd_tutorial.json`, booth zone names come from `weapon::name`).
- Out (non-goals and follow-ups):
  - The CSVs in `guidance/` keep their wording (human-owned). Follow-up for the developer: edit the CSV rows or add a `guidance/deviation-*.md` for the names.
  - `docs/` files (status, MAP, PLAYTEST, issues): the orchestrator rewrites them when the plan lands. The coder does not edit `docs/`.
  - `src/unbound/serve/info_page/timeline.json` (blog history entries keep the names they were written with).
  - No alias for the old tokens. An old token in a personal `.loadouts.cfg` reads as unknown and goes through today's repair (`weapon::weaponFromName` returns nullopt, `sanitizeLoadout` repairs, `game_config.hpp` comment at the `melee` field). Nothing new is written for that.
  - Enumerator values and order stay. No snapshot version bump, no kernel hash change.
  - The stats page order is `PLAN-stats-weapon-order.md`.

## Current state

- `unbound/common/weapon/weapon_type.hpp`: `enum class WeaponType` with `k_wrist_crossbow`, `k_wrist_crossbow_ex` (after `k_thumper`, before the chainguns) and `k_impaler_ex_s/m/l` (after `k_impaler_l`).
- `unbound/common/weapon/weapons.hpp` rows today:

| enumerator | `name` | `display_name` | `family` |
|---|---|---|---|
| `k_wrist_crossbow` | `wrist_crossbow` | `Wrist Crossbow` | `impaler` |
| `k_wrist_crossbow_ex` | `wrist_crossbow_ex` | `Ex-Tip Wrist Crossbow` | `impaler_ex` |
| `k_impaler_ex_s` | `impaler_ex_s` | `Ex-Tip Impaler S` | `impaler_ex` |
| `k_impaler_ex_m` | `impaler_ex_m` | `Ex-Tip Impaler M` | `impaler_ex` |
| `k_impaler_ex_l` | `impaler_ex_l` | `Ex-Tip Impaler L` | `impaler_ex` |

- `weapon::weaponFromName` (`weapons.hpp:858`) maps tokens to types; the config parser, scene viewer and `--weapons` arguments go through it.
- Tutorial booth zones are named `"booth_" + weapon::name(...)` (`src/unbound/tutorial/course.hpp:198`). `maps/ubd_tutorial_source/gen_tutorial.py` lists the tokens itself (`SIZED_WEAPONS` at line 214, the side-arm row at line 217) and writes `ubd_tutorial.json` (booths `booth_wrist_crossbow`, `booth_wrist_crossbow_ex`, `booth_impaler_ex_s/m/l`). `//maps:tutorial_gen_test` (`--check`) requires the checked-in JSON to equal the generator's output byte for byte.
- `git grep -l -i 'wrist_crossbow\|impaler_ex\|wrist crossbow\|ex-tip\|WristCrossbow\|ImpalerEx'` outside `docs/`, `guidance/`, `generated/`: 66 files (counted at `ac23b32`). They include `src/unbound/physics/wrist_crossbow_test.cc` (target `//src/unbound/physics:wrist_crossbow_test`), `tools/scene_viewer/scenes/wrist_crossbow_a.sh`, `scripts/unused_deps_allow.txt:123` (names that target), and `unbound/modelling/weapon/weapon_geometry.hpp` (`k_wrist_crossbow_limb_half_span`, `wristCrossbowParts`, ...).
- `src/unbound/serve/info_page/make_info_page.py`: sidearm cards and links are slugged by weapon `name`, sized cards by `family` (`weapon_card` slug, line 430). The family title is the first row's display name without its size suffix (`family_title`), so the ex-tip row titles itself "Imploder" once the display names change.

## Design

### New names (the only decisions)

| old enumerator | new enumerator | new `name` | new `display_name` | new `family` |
|---|---|---|---|---|
| `k_wrist_crossbow` | `k_impaler_xs` | `impaler_xs` | `Impaler XS` | `impaler` (unchanged) |
| `k_wrist_crossbow_ex` | `k_imploder_xs` | `imploder_xs` | `Imploder XS` | `imploder` |
| `k_impaler_ex_s` | `k_imploder_s` | `imploder_s` | `Imploder S` | `imploder` |
| `k_impaler_ex_m` | `k_imploder_m` | `imploder_m` | `Imploder M` | `imploder` |
| `k_impaler_ex_l` | `k_imploder_l` | `imploder_l` | `Imploder L` | `imploder` |

### Mapping rules for every other spelling

Apply in this order (longest first, so `wrist_crossbow_ex` never becomes `impaler_xs_ex`):

1. `wrist_crossbow_ex` -> `imploder_xs`; `WristCrossbowEx` -> `ImploderXs`; `wristCrossbowEx` -> `imploderXs`.
2. `wrist_crossbow` -> `impaler_xs`; `WristCrossbow` -> `ImpalerXs`; `wristCrossbow` -> `impalerXs` (for example `k_wrist_crossbow_limb_half_span` -> `k_impaler_xs_limb_half_span`, `wristCrossbowParts` -> `impalerXsParts`).
3. `impaler_ex` -> `imploder` (`k_impaler_ex_s` -> `k_imploder_s`, `"impaler_ex"` -> `"imploder"`); `ImpalerEx` -> `Imploder`; `impalerEx` -> `imploder` (for example `impalerExFire` -> `imploderFire`).
4. Prose in comments, test names and messages: "ex-tip wrist crossbow(s)" -> "imploder XS"; "wrist crossbow(s)" -> "impaler XS"; "ex-tip impaler(s)" -> "imploder(s)"; "ex-tip crossbows" -> "imploders"; "ex-tip bolt" -> "imploder bolt"; "impaler EX" / "impaler ex" -> "imploder", and "wrist crossbow ex" -> "imploder XS" (examples: `sound_cues.hpp:21`, the crosshair comment text in `src/unbound/config/game_config.cpp:722`, `render/hud_layout.hpp:454`). Capitalised forms follow the same rule ("Wrist Crossbow" -> "Impaler XS").
5. Files: `src/unbound/physics/wrist_crossbow_test.cc` -> `impaler_xs_test.cc`, target `wrist_crossbow_test` -> `impaler_xs_test` (and its line in `scripts/unused_deps_allow.txt`); `tools/scene_viewer/scenes/wrist_crossbow_a.sh` -> `impaler_xs_a.sh`.

After the rename, a case-insensitive grep for `wrist.crossbow`, `impaler.ex`, `ex-tip` and `ImpalerEx` over `src unbound tools maps scripts` finds nothing (acceptance 2).

Where a rename makes a line too long or changes alignment, the pre-commit hook formats it. A test that names a weapon in its test name (`TEST(..., WristCrossbow...)`) is renamed by rule 2. Expectations do not change.

### Tutorial map

After `gen_tutorial.py` is updated by the rules, the coder regenerates the JSON: `python3 maps/ubd_tutorial_source/gen_tutorial.py` from the repo root (the generator's default mode writes the checked-in outputs; `--check` compares). Only booth names change. Booth positions, the terrain PNGs and all geometry stay byte-equal; the PNGs are not rewritten if equal. `gen_tutorial_test.py`'s `test_the_wrist_crossbow_booths_stand_west_of_the_thumper` becomes `test_the_impaler_xs_booths_stand_west_of_the_thumper` with the new keys.

### Public API sketch

No new functions. Changed declarations are the renamed enumerators, plus the rows of `k_weapons`:

```cpp
// unbound/common/weapon/weapon_type.hpp -- same position and value as the enumerators they replace
enum class WeaponType : U8 {
    // ...
    k_impaler_xs,   ///< was k_wrist_crossbow
    k_imploder_xs,  ///< was k_wrist_crossbow_ex
    // ...
    k_imploder_s,
    k_imploder_m,
    k_imploder_l,
    // ...
};
```

(The `///<` notes above are for the reader of this plan only. The code carries no history: no "was" comments.)

`weapon::name(t)`, `weapon::describe(t).display_name` and `.family` return the new table's strings; `weapon::weaponFromName` accepts exactly the new tokens and returns `nullopt` for `"wrist_crossbow"`, `"wrist_crossbow_ex"`, `"impaler_ex_s"`, `"impaler_ex_m"`, `"impaler_ex_l"`.

### Blast radius

- `//unbound/common:weapon` (holds `weapon_type.hpp`, `weapons.hpp`): 1252 of 1694 targets depend on it (`bazel query 'rdeps(//..., //unbound/common:weapon)'`, counted at `ac23b32`). Renaming an enumerator cannot be API-stable, so the rename is one step that rebuilds the tree once. That is accepted: the developer chose one plan.
- `//unbound/modelling:weapon`: 647 dependents (identifier renames only).
- About 70 files, 10 modules touched, all mechanical. This is above the size rule's file count. The developer accepted it: a sed-style rename with no logic. Expected 30–50 coder turns, most of them one full build and test run.

### Derived data

- `maps/ubd_tutorial_source/ubd_tutorial.json`: regenerated (booth names). The `.ubdmap` is a genrule output, rebuilt by Bazel.
- Snapshot version, kernel hash, hold tables, steady intervals, cover residuals: unchanged (enumerator values and every number stay).
- `bazel-bin/src/unbound/serve/info_stats.json` and the info page: rebuilt by Bazel, with new names.
- Replays: they store enumerator values, not tokens, so they stay valid.

## Acceptance criteria

1. `weapons.hpp` rows for the five weapons carry exactly the enumerators, `name`s, `display_name`s and `family`s of the "New names" table; every other field of those rows is byte-equal to `ac23b32`.
2. `git grep -n -i -E 'wrist.?crossbow|impaler.?ex|ex-tip' -- src unbound tools maps scripts` prints nothing.
3. `src/unbound/physics/impaler_xs_test.cc` and `tools/scene_viewer/scenes/impaler_xs_a.sh` exist; the old paths do not; `scripts/unused_deps_allow.txt` names `//src/unbound/physics:impaler_xs_test`.
4. `bazel test //maps:tutorial_gen_test //maps:tutorial_gen_contract_test` pass with the regenerated JSON, and the JSON diff against `ac23b32` touches only lines containing a booth `name`.
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
6. `git diff ac23b32 --stat -- guidance docs` is empty in the coder's commits.

## Test contract

- `weapon::weaponFromName`: each of the five new tokens maps to its new enumerator; each of the five old tokens returns `nullopt`. `weapon::name` round-trips each new enumerator.
- `describe(k_imploder_xs).family == describe(k_imploder_s).family` (one family), and `describe(k_impaler_xs).family == describe(k_impaler_s).family`.
- The display names of the five rows equal the table's strings. They are the documented contract of this plan, so the literals may appear.
- Info page (`make_info_page_test.py`): the graph row of the imploder family is titled "Imploder", and the side-arm card of `impaler_xs` reads "Impaler XS".
- Smoke: the existing `//src/unbound/physics:impaler_xs_test` (renamed, unchanged otherwise) fires both XS side arms through `stepWorld`.
- Do not test: enumerator numeric values, the order of rows, any tuning number.

## Playtest steps

- P-WPN-91 Rename: `./play --host`, 720p and 1080p. (1) Loadout screen: the side-arm list shows "Impaler XS" and "Imploder XS", the sized lists show "Imploder S/M/L", and no "Wrist Crossbow" or "Ex-Tip" appears. (2) Equip the Imploder XS: the HUD weapon list names it in full, not cut off. (3) `./play --configure`, loadout tab: same names. (4) Info page (`/info`), equipment and stats tabs: the cards and graph rows read "Impaler XS", "Imploder XS" and "Imploder". (5) Tutorial map: the booths still work. Wrong: an old name anywhere, or a blank loadout slot where an old personal loadout named a crossbow (it should fall back to the repaired default).

## Sequencing

1. One commit: steps (a) to (d) together, since a partial rename does not build.
   - (a) `weapon_type.hpp` and `weapons.hpp` renamed per the table.
   - (b) The mapping rules applied over `src unbound tools maps scripts`, with the file and target renames.
   - (c) `gen_tutorial.py` updated, the JSON regenerated.
   - (d) `bazel build //...`, then `tools/run_tests.sh` and the merge-gate scripts.
2. Can run beside any plan that does not touch these files. Conflicts are likely with `PLAN-impaler-xs-arms.md` (`weapon_geometry.hpp`, `look_pitch_view_test.cc`) and `PLAN-stats-weapon-order.md` (`make_info_page.py`). Run those after this one or before it, not at the same time. Whichever lands second uses the names on `main`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No new function; changed returns documented.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric premise; no probe needed. Derived data listed.
- [x] Playtest ID P-WPN-91 free (highest used P-WPN-89; P-WPN-90 goes to `PLAN-impaler-xs-arms.md`).
- [x] No new dependency edge.
- [x] Blast radius filled in; the size exception is the developer's decision.
- [x] Simulation invariants hold (no numeric change).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
