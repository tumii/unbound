# PLAN-key-wizard: first-start key questions replace Simplified/Advanced

Status: ready
Pair: normal
Backlog source: docs/backlog/add-input-wizard.md (second of three plans; needs PLAN-up-jet-composite merged)
Concept sources: guidance/unbound - movement.csv rows "up, aka. jump","if jetting: jet upwards, if not: jump"; "down, aka. ski","if jetting: jet downwards, if not: ski"; "only jet","apply force that cancels gravity (used to hover)". No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A new player picks a key layout by answering what the keys should do, not by choosing between two named schemes they cannot judge yet.
The backlog draft:

> we retire simple and advanced mode and set the default keys by default and ALWAYS ask
> - shall your jet button (default right mouse button) always provide up lift? (then sets jet, or jet+up)
> - shall your jet button also apply jump [...]
> - enable down jet (recommended, default key: left ctrl)
> - (if down jet was selected: bundle down jet and ski for less keys to handle? default ski key: space)

The developer narrowed the second question: it is asked only after a yes to the first, and a yes there gives up+jump+jet (`bind_up_jump_jet`).

## Scope

- In:
  - `KeyScheme`/`applyKeyScheme` are replaced by `KeyWizardAnswers`/`applyKeyWizard` in `serve/first_start`.
  - `POST /setup/keys` takes the four answers as `key=value` lines.
  - The wizard's key step shows the four questions, each follow-up only after a yes to its parent. The preselection gives the shipped default layout. The step ends with "Done" (on to the tutorial step) or "Customize" (save, then open settings > input).
  - The Simplified, Advanced, "Guided setup (coming later)" and Manual buttons go.
  - `docs/KEYS.md` wizard paragraph rewritten.
- Out:
  - Any change to the shipped default layout or to `KeyMapper`.
  - Offering the questions again outside the first-start wizard (follow-up).
  - The slope-jump gate (PLAN-composite-slope-jump).

## Current state

- `src/unbound/serve/first_start.hpp:24-25,92-99`: `enum class KeyScheme { k_simplified, k_advanced }`, `applyKeyScheme(config, defaults, scheme)`. `first_start.cpp:161-178`: copies every input-domain field from `defaults` (`fieldDescriptors()`, `copyField`). Simplified then binds `bind_up_jump_jet` = Mouse Right and `bind_ski` = Space, unbinds `bind_jet`, `bind_up_jump`, `bind_ski_down`, `bind_up` and `bind_down`, and sets `jet_down_enabled = false`, `attach_mode = "hold"`, `attach_with_ski = true`.
- `src/unbound/serve/config_server.cpp:1293-1307` `setupKeys`: body "simplified"|"advanced" (trimmed). Otherwise 400 `badSetup()`; 409 `noPlayerSelected()` without a known active player. It applies the scheme on `loadGameConfigNamedSet(config_dir, *name)` against the `"default"` set and writes the input domain (`writeSetDomains`, `savedOrFailed`).
- `config_server.cpp:1160-1176` `parseSetupBody(body, allowed_keys)`: `key=value` lines, trailing `\r` stripped, empty lines skipped, nullopt on a line without `=` or an unknown key, last value wins. `/setup/display` uses it and requires all its keys (`fields->size() != 5` gives 400).
- `src/unbound/serve/config_server.hpp:430-433` documents `/setup/keys`; `:446-455` lists the ids of `GET /` (`setup-keys-simplified`, `setup-keys-advanced`, `setup-keys-manual`, `setup-keys-wizard` with `disabled`).
- `src/unbound/serve/config_page/config_page.html:164-172`: `setup-step-keys` with the explanation paragraph and four buttons. `:3513-3523`: `setupKeys(scheme)` posts and shows `setup-step-tutorial`; `setupKeysManual()` posts "advanced", calls `closeSetupWizard()` and `load()`, then `showPage('settings', 'input')` and shows `setup-resume` (line 495, "Finish setup", which opens `setup-step-tutorial`).
- Shipped default input (`configs/default.input.cfg`, `GameConfig{}`): `bind_jet` Mouse Right, `bind_up_jump` Left Shift, `bind_down` Left Ctrl, `bind_ski` Space, `bind_up`, `bind_jump`, `bind_ski_down`, `bind_up_jet` (after PLAN-up-jet-composite) and `bind_up_jump_jet` unbound, `jet_down_enabled = true`.
- `docs/KEYS.md:89-94`: the simplified/advanced paragraph.
- PLAYTEST: P-CFG-10 ("keys simplified"), P-CFG-12 ("Simplified keys in game"), P-CFG-28 ("wizard Keys "Advanced"") name the old buttons.

## Design

Module `serve` only (`first_start`, `config_server`, `config_page.html`), plus `docs/KEYS.md`. No new dependency edge.

The answers are applied to the `"default"` set's input domain, and every binding they move is taken from `defaults`, never a literal: "the jet key" is `defaults.bind_jet`, "the down key" is `defaults.bind_down`, "the ski key" is `defaults.bind_ski`.
So the questions' key names in the page (right mouse, Left Ctrl, Space) are the shipped defaults' names. The page text is static.

Mapping (after copying every input field from `defaults`):

| Answers | Bindings set |
|---|---|
| `jet_up` and `jet_jump` | `bind_up_jump_jet = defaults.bind_jet`, `bind_jet` unbound |
| `jet_up`, not `jet_jump` | `bind_up_jet = defaults.bind_jet`, `bind_jet` unbound |
| not `jet_up` (any `jet_jump`) | nothing |
| not `down_jet` (any `ski_down`) | `jet_down_enabled = false`, `bind_down` unbound, `bind_ski_down` unbound |
| `down_jet` and `ski_down` | `jet_down_enabled = true`, `bind_ski_down = defaults.bind_ski`, `bind_ski` and `bind_down` unbound |
| `down_jet`, not `ski_down` | `jet_down_enabled = true` |

`bind_up_jump` (Left Shift) is kept in every case; the draft keeps the default keys and changes only the jet, down and ski keys.
The resulting hover combos follow from PLAN-up-jet-composite (jet+up key plus a down key, no move key) and need nothing here.

Page (`setup-step-keys`), top to bottom:
- Paragraph: "Keys. Every key can be changed later in settings > input."
- Checkbox `setup-key-jet-up`, unchecked: "Right mouse (jet) always lifts you up".
- Row `setup-key-jet-jump-row`, holding checkbox `setup-key-jet-jump`, unchecked: "... and jumps while you stand or ride a wall". The row is shown only while `setup-key-jet-up` is checked.
- Checkbox `setup-key-down-jet`, checked: "Jet down with Left Ctrl (recommended)".
- Row `setup-key-ski-down-row`, holding checkbox `setup-key-ski-down`, unchecked: "... on Space together with ski instead (fewer keys)". The row is shown only while `setup-key-down-jet` is checked.
- Buttons `setup-keys-done` "Done" and `setup-keys-customize` "Customize".

JS `setupKeysBody()` builds `jet_up=yes|no\njet_jump=yes|no\ndown_jet=yes|no\nski_down=yes|no\n`, with a hidden follow-up sent as `no`.
"Done" posts and shows `setup-step-tutorial`.
"Customize" posts, then does what `setupKeysManual` does today (close, `load()`, settings > input, show `setup-resume`).
Both stop on a non-OK reply, as `setupPost` already does.

### Public API sketch

```cpp
// src/unbound/serve/first_start.hpp (KeyScheme and applyKeyScheme are removed)

/// \brief The answers of the setup wizard's key step. The member defaults are the step's
///   preselection, which yields the shipped default layout.
struct KeyWizardAnswers {
    bool jet_up = false;    ///< the jet key always thrusts up
    bool jet_jump = false;  ///< with jet_up: the jet key also jumps (read only when jet_up)
    bool down_jet = true;   ///< a down-jet is enabled
    bool ski_down = false;  ///< with down_jet: the down-jet rides on the ski key (read only when
                            ///< down_jet)
};

/// \brief `config` with its input domain replaced by the layout the key answers describe, built
///   on `defaults`.
/// \detail Every input-domain field first takes `defaults`' value. Then:
///   - `jet_up && jet_jump`: bind_up_jump_jet = defaults.bind_jet, bind_jet = {"", ""};
///   - `jet_up && !jet_jump`: bind_up_jet = defaults.bind_jet, bind_jet = {"", ""};
///   - `!jet_up`: no jet change (`jet_jump` is ignored);
///   - `!down_jet`: jet_down_enabled = false, bind_down = {"", ""}, bind_ski_down = {"", ""}
///     (`ski_down` is ignored);
///   - `down_jet && ski_down`: jet_down_enabled = true, bind_ski_down = defaults.bind_ski,
///     bind_ski = {"", ""}, bind_down = {"", ""};
///   - `down_jet && !ski_down`: jet_down_enabled = true.
///   Every other input field keeps `defaults`' value; fields of the other eight domains are
///   returned unchanged. With `KeyWizardAnswers{}` and a `defaults` whose jet_down_enabled is
///   true, the input domain equals `defaults`'. Pure.
[[nodiscard]] GameConfig applyKeyWizard(GameConfig config, GameConfig const& defaults,
                                        KeyWizardAnswers answers);
```

`config_server.hpp` route doc, replacing the `/setup/keys` entry:

```
//   POST /setup/keys             body lines "jet_up=yes|no", "jet_jump=yes|no",
//                                 "down_jet=yes|no", "ski_down=yes|no" (the line rules of
//                                 /setup/player; all four required; values exactly "yes" or
//                                 "no", no trimming or case folding) -> applyKeyWizard(active
//                                 set, loadGameConfigNamedSet(config_dir, "default"), answers),
//                                 input domain saved; 200 "saved\n"; 400 "bad setup\n" on a
//                                 missing, unknown or malformed line or another value; 409 / 500
//                                 as /setup/display; nothing written on any non-200
```

The `GET /` id list drops `setup-keys-simplified`, `setup-keys-advanced`, `setup-keys-manual` and `setup-keys-wizard`. It adds `setup-key-jet-up`, `setup-key-jet-jump`, `setup-key-down-jet`, `setup-key-ski-down` (checkboxes in `setup-step-keys`; `setup-key-down-jet` carries `checked`, the other three do not), `setup-keys-done` and `setup-keys-customize`.

### Blast radius

| Header | Target | rdeps (of 2048) |
|---|---|---|
| `serve/first_start.hpp` | `//src/unbound/serve:first_start` | 16 |
| `serve/config_server.hpp` | `//src/unbound/serve:serve` | 14 |
| `config_page.html` | `//src/unbound/serve:config_page` | 16 |

Five files (three code, one page, KEYS.md), one module. About 40 to 60 coder turns.

### Derived data

None: no config schema change (`bind_up_jet` comes from PLAN-up-jet-composite), and no sim, map or wire change.

## Acceptance criteria

1. `KeyScheme` and `applyKeyScheme` are gone (`grep -rn 'KeyScheme\|applyKeyScheme\|simplified' src/unbound/serve` finds nothing).
2. `applyKeyWizard` implements the mapping table for all 16 answer combinations. Bindings come from `defaults`, never from literals.
3. `applyKeyWizard(c, defaults, KeyWizardAnswers{})` has an input domain equal to `defaults`' (`!domainDiffers(k_input, result, defaults)`) for the shipped default set.
4. `POST /setup/keys` follows the route doc. Body `simplified` or `advanced` now answers 400.
5. The page's key step has the ids and preselection above. No button calls `/setup/keys` with a scheme word (`//src/unbound/serve:page_scripts_test` and `config_server_test` pass).
6. `docs/KEYS.md` describes the four questions and the mapping table in place of the simplified/advanced paragraph.
7. `tools/run_tests.sh` and `tools/merge_gate.sh --config=quiet` pass.

## Test contract

- `applyKeyWizard` (`//src/unbound/serve:first_start_test`), with `defaults` = a `GameConfig` whose movement bindings are all distinct and non-empty, so that every move is visible:
  - all 16 combinations of the four bools. For each one, the movement fields named in the table (`bind_jet`, `bind_up_jet`, `bind_up_jump_jet`, `bind_down`, `bind_ski`, `bind_ski_down`, `jet_down_enabled`) and `bind_up_jump == defaults.bind_up_jump`;
  - ignored answers: `jet_jump` without `jet_up` gives the same result as without `jet_jump`; `ski_down` without `down_jet` gives the same as without it;
  - a `config` whose input fields all differ from `defaults` comes back with every input field not named in the table equal to `defaults`';
  - fields of a non-input domain (e.g. `player_name`, `window_width`) are unchanged;
  - `KeyWizardAnswers{}` on the shipped `"default"` set: the input domain equals it.
- `POST /setup/keys` (`//src/unbound/serve:config_server_test`):
  - a valid four-line body gives 200 "saved\n", and the active set's input file holds the mapped bindings (e.g. `jet_up=yes`, `jet_jump=no`: `bind_up_jet` equals default's `bind_jet`, `bind_jet` unbound);
  - lines in any order, CRLF line ends and a repeated key (last wins) are accepted;
  - 400 "bad setup\n" and nothing written for: a missing key, an unknown key, a line without `=`, the value `Yes`/`true`/`1`/empty, and the bodies `simplified` and `advanced`;
  - 409 without a known active player (body checked first: a malformed body is 400).
- `GET /` (`config_server_test`): the new ids are present, `setup-key-down-jet` is checked and the other three checkboxes are not, and the four removed ids are absent.
- Smoke (`config_server_test`): on a fresh config dir, `POST /setup/player`, then `/setup/display`, then `/setup/keys` with `jet_up=yes`, `jet_jump=yes`, `down_jet=yes` and `ski_down=yes`. The resulting set parses with `bind_up_jump_jet` and `bind_ski_down` equal to default's `bind_jet` and `bind_ski`, and `bind_jet`, `bind_ski` and `bind_down` unbound.
- Do not test: the page's visual layout, the exact question wording, or the default key names as literals.

## Playtest steps

- P-CFG-64 Key questions (fresh dir `rm -rf "$TMPDIR/ub-kw"; ./play --config-dir "$TMPDIR/ub-kw"`, browser at 1280x720 and at 1920x1080, through the player and display steps to the key step).
  - Correct: four questions are readable without scrolling. "Right mouse always lifts you up" and "Jet down with Left Ctrl" are visible; Left Ctrl is ticked. Ticking the first shows "… and jumps while you stand or ride a wall", and unticking it hides that again. Unticking the Left Ctrl question hides "… on Space together with ski instead". "Done" goes on to the tutorial/veteran step. "Customize" opens settings > input with the chosen keys and a "Finish setup" button.
  - Wrong: a follow-up visible while its parent is unticked; a Simplified, Advanced or Manual button; "Customize" without "Finish setup".
- Superseded: P-CFG-12 (deleted). P-CFG-10: replace "keys simplified" with "key step Done with the preselection". P-CFG-28: replace "wizard Keys "Advanced"" with "wizard key step Done with the preselection" (the preselection is the shipped default layout, which that step checks).

## Sequencing

1. `first_start.hpp`/`.cpp`: add `KeyWizardAnswers` and `applyKeyWizard`; keep `applyKeyScheme` for now so `config_server.cpp` still builds.
2. `config_server.cpp`/`.hpp`: `setupKeys` parses the four lines and calls `applyKeyWizard`; update the route doc and the `GET /` id list.
3. `config_page.html`: the new key step, `setupKeysBody`, "Done"/"Customize" handlers; remove `setupKeys(scheme)`/`setupKeysManual` and the four old buttons.
4. Remove `KeyScheme` and `applyKeyScheme`; `docs/KEYS.md` paragraph.

Needs PLAN-up-jet-composite merged (`bind_up_jet`). Disjoint from PLAN-composite-slope-jump; the two can run in parallel.

## Out of scope / follow-ups

- A "key questions" button on settings > input that re-runs the same questions for an existing player (not in the draft).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
