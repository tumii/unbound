# PLAN-gender-pick-tutorial: a gender pick in the tutorial's WELCOME dialog (FB-9b)

Status: ready
Pair: low
Backlog source: none; the developer's series request of 26-12-17 ("Add option per player config male/female"), runway `docs/plans/PLAN-RUNWAY-female.md` "FB-9 Front-end picks".
Concept sources: none (`guidance/` has no row on gender).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Branch: `feature/female`. Runs in parallel with FB-9a (`PLAN-gender-pick-wizard.md`); the two share no file.

## Goal

A player who starts the tutorial without their own player set picks male or female in the WELCOME dialog, next to name and colours. The set the tutorial installs carries that `player_gender`, and the ego's body switches on the confirm frame.

## Scope

- In:
  - a male/female pick in `drawTutorialNameDialog`;
  - a `gender` member on `tutorial::NameDialogResult` and `NameDialogState`, passed through `TutorialShell::update`;
  - a pure helper `withNameDialogAnswers` that the install path uses.
- Out:
  - the first-start wizard (FB-9a);
  - the tutorial's scripted agents (`tutorial/director.cpp` `rosterIdentities`), which stay as they are;
  - the tutor's lines;
  - any change to what a gender draws or voices.

## Current state

- `unbound/common/gender.hpp` (`//unbound/common:gender`) has:
  - `Gender { k_male = 0, k_female = 1 }`;
  - `genderName`, which gives "male" / "female";
  - `genderFromName`, which is exact and gives nullopt otherwise.
- `src/unbound/tutorial/shell_state.hpp:23`: `struct NameDialogResult { std::string name; std::array<int, 3> suit_rgb{}; std::array<int, 3> effect_rgb{}; };`
  - `TutorialShell::update` (`shell_state.cpp:41-50`) turns an accepted confirm into `actions.install_player_config = NameDialogResult{*name, clampedRgb(suit), clampedRgb(effect)}`.
  - Target `//src/unbound/tutorial:shell_state`; its deps do not include `//unbound/common:gender`.
  - Ten aggregate inits in `shell_state_test.cc` use three initialisers.
- `src/unbound/app/shell_panels.hpp:193` `NameDialogState { name; suit_rgb; effect_rgb; }`.
  - `drawTutorialNameDialog` (`shell_panels.cpp:717`) draws, in order: "WELCOME", a separator, "What should we call you?", the name input, ColorEdit3 "Suit colour", ColorEdit3 "Effect colour", and "Start".
  - Target `//src/unbound/app:shell_panels`, which has no gender dep.
- `src/unbound/app/tutorial_front.cpp:46-66` `TutorialFrontEnd::update`, on `install_player_config`:
  1. takes `freshPlayerConfig(config_dir)`;
  2. sets name and the six colour channels inline;
  3. sets `player_uid = generatePlayerUid()`;
  4. installs the set under `uniqueConfigName(...)`;
  5. assigns `*config = fresh` and returns `rebind`.
- `drawDialogs` (`:86-96`) seeds the dialog's colours once from `config`.
- Target `//src/unbound/app:tutorial_front`, which has no gender dep. This install path is reachable only through ImGui, so no test covers it today.
- `app/main.cpp:2198-2207` compares `localIdentityOf(config)` (which includes `genderFromName(player_gender)`, `:415`) with the last published identity every frame. So `*config = fresh` with a new gender re-announces the ego the same frame; no main.cpp change is needed.

## Design

Touches the modules `tutorial` and `app`. The new edges `tutorial -> //unbound/common:gender` and `app -> //unbound/common:gender` are allowed by `scripts/dependency_rules.txt` (`* -> common`, `app -> *`). No sim, wire, threading or key change.

1. **`NameDialogResult`** gains `Gender gender = Gender::k_male;` as its last member.
   - The three-initialiser inits stay valid and mean male.
   - `TutorialShell::update` passes `events.name_confirmed->gender` unchanged into `install_player_config`.
   - Add `//unbound/common:gender` to `:shell_state`'s deps.
2. **`NameDialogState`** gains `Gender gender = Gender::k_male;`.
   - `drawTutorialNameDialog` draws, right after the name input:
     - `ImGui::RadioButton("Male", state->gender == Gender::k_male)`;
     - `ImGui::SameLine()`;
     - `ImGui::RadioButton("Female", state->gender == Gender::k_female)`;
     - `ImGui::SameLine()`;
     - `ImGui::TextUnformatted("Gender")`.

     A click sets `state->gender`. The overload is `bool RadioButton(const char* label, bool active)` in ImGui 1.92.8 (`imgui.h:641`). The label on the right matches the ColorEdit3 rows below it.
   - The returned result carries `state->gender`.
   - Add `//unbound/common:gender` to `:shell_panels`'s deps.
3. **`tutorial_front`:**
   - New free function `withNameDialogAnswers` (sketch).
   - `update` replaces its inline field copies with `GameConfig fresh = withNameDialogAnswers(freshPlayerConfig(config_dir), chosen);`, then sets `player_uid` and the rest exactly as today.
   - The `drawDialogs` seed also sets `m_name_dialog.gender = genderFromName(config.player_gender).value_or(Gender::k_male)`.
   - Add `//unbound/common:gender` to `:tutorial_front`'s deps.

Decision: the dialog opens on the running config's gender. That config is the protected tutorial or default set, so male. No forced choice.

### Public API sketch

```cpp
// src/unbound/tutorial/shell_state.hpp
/// \brief What the name dialog returned: the typed name, two colours (each channel 0..255) and
///   the picked gender (`k_male` when not set).
struct NameDialogResult {
    std::string name;
    std::array<int, 3> suit_rgb{};
    std::array<int, 3> effect_rgb{};
    Gender gender = Gender::k_male;
};
// TutorialShellActions::install_player_config doc gains: "... and the confirmed gender,
//   unchanged."

// src/unbound/app/shell_panels.hpp
/// \brief The name dialog's edit state, owned by main.cpp for the dialog's lifetime.
/// \detail (today's text, plus:) `gender` is the radio pick, seeded once from the running config.
struct NameDialogState {
    std::array<char, ui::k_tutorial_name_max_bytes + 1> name{};
    std::array<float, 3> suit_rgb{};
    std::array<float, 3> effect_rgb{};
    Gender gender = Gender::k_male;
};
/// \brief Submits the centred, auto-sized "WELCOME" dialog: the line "What should we call you?",
///   a name field capped at k_tutorial_name_max_bytes, "Male" and "Female" radio buttons with
///   the label "Gender", "Suit colour" and "Effect colour" pickers and a "Start" button enabled
///   iff ui::tutorialNameFromInput(name) has a value.
/// \detail (today's text, plus:) the result carries state->gender.
std::optional<tutorial::NameDialogResult> drawTutorialNameDialog(NameDialogState* state,
                                                                 int window_width,
                                                                 int window_height);

// src/unbound/app/tutorial_front.hpp
/// \brief `fresh` with the WELCOME dialog's answers written into its player fields.
/// \detail player_name = chosen.name; player_color_r/g/b = chosen.suit_rgb[0..2];
///   effect_color_r/g/b = chosen.effect_rgb[0..2]; player_gender = genderName(chosen.gender).
///   Every other field, player_uid included, is returned unchanged. The values are copied as
///   given (TutorialShell already sanitised the name and clamped the channels). Pure.
/// \pre `chosen.gender` is a declared enumerator.
[[nodiscard]] GameConfig withNameDialogAnswers(GameConfig fresh,
                                               tutorial::NameDialogResult const& chosen);
```

The `TutorialFrontEnd::drawDialogs` doc gains: "... its colours and its gender (genderFromName(config.player_gender), k_male when invalid) are seeded from `config`".

### Blast radius

| Changed header | Target | rdeps |
|---|---|---|
| `tutorial/shell_state.hpp` | `//src/unbound/tutorial:shell_state` | 20 |
| `app/shell_panels.hpp` | `//src/unbound/app:shell_panels` | 18 |
| `app/tutorial_front.hpp` | `//src/unbound/app:tutorial_front` | 11 |

Eight files change: `shell_state.hpp/.cpp`, `tutorial/BUILD.bazel`, `shell_panels.hpp/.cpp`, `tutorial_front.hpp/.cpp` and `app/BUILD.bazel`. That is two modules and about 25 coder turns.

### Derived data

None. No snapshot, wire, kernel hash or table changes. The tutorial's read-only config set is not written.

## Acceptance criteria

- `TutorialShell::update` with an accepted confirm of gender `k_female` yields `install_player_config->gender == k_female`; a confirm without a gender yields `k_male`. Both are tested in `shell_state_test.cc`.
- `withNameDialogAnswers(fresh, chosen)` writes name, six channels and `player_gender == genderName(chosen.gender)` for both genders, and leaves `player_uid` and a field of each other domain unchanged. Tested in `tutorial_front_test.cc`.
- `TutorialFrontEnd::update` builds its fresh set through `withNameDialogAnswers`, which the reviewer checks in the diff of `tutorial_front.cpp`.
- `drawTutorialNameDialog` draws the radio pair between the name field and "Suit colour" and returns `state->gender`. The reviewer checks this in `shell_panels.cpp`.
- The BUILD deps are added, and `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

- **`NameDialogResult`:** a default-constructed result and a three-initialiser aggregate have `gender == k_male`.
- **`TutorialShell::update`:**
  - Confirms of `k_male` and of `k_female` while awaiting a name each yield `install_player_config` with that gender. Name and colour handling are as today.
  - A rejected confirm (empty name after `tutorialNameFromInput`) yields no action whatever the gender.
  - A second confirm after an accepted one yields nothing, as today. Give the second one the other gender and assert there is no action.
- **`withNameDialogAnswers`:**
  - Classes: both genders.
  - Start from a fresh `GameConfig` with distinct non-default values in a non-player field and in `player_uid`, and from a `fresh` whose `player_gender` is "female" with a `k_male` pick, which must give "male".
  - Assert the eight written fields (name, six channels, gender), and that the untouched fields are unchanged.
- **Smoke:**
  1. A `TutorialShell` on a view awaiting a name receives `name_confirmed = {"Ada", {255,0,0}, {0,255,255}, Gender::k_female}`.
  2. `withNameDialogAnswers(freshPlayerConfig(dir), *actions.install_player_config)` for a fresh temp dir has `genderFromName(player_gender) == k_female` and `player_name == "Ada"`.
- **Do not test:** the ImGui dialog and its layout, `TutorialFrontEnd::update`'s file write through ImGui, or main.cpp's identity republish.

## Playtest steps

New step `P-CFG-63`:
- P-CFG-63 WELCOME gender pick, at 1280x720 and at 1920x1080 windowed. Use a fresh dir: `rm -rf /tmp/ubt && mkdir -p /tmp/ubt && cp configs/default.*.cfg /tmp/ubt/`, then `./play --config-dir /tmp/ubt --tutorial`.
  - Correct: the WELCOME dialog shows the name field, then a "Male"/"Female" radio pair with "Gender" on its right, with Male set, then the two colour pickers and "Start", all inside the dialog box. Type a name, click Female, press Enter. Play to the 3D step (C) and take the third-person view: your suit has the female body. `grep player_gender /tmp/ubt/*.player.cfg` shows `female` on the new set.
  - Wrong: no radio pair; a male body after picking Female; `male` in the file; the radio row clipped or outside the box.

No existing step is superseded. P-CFG-13 (wizard then tutorial, no WELCOME dialog) still holds.

## Sequencing

1. `NameDialogResult::gender`, the pass-through in `shell_state.cpp`, the Doxygen, and the `:shell_state` dep. This builds on its own, because the default member keeps every init valid.
2. `NameDialogState::gender`, the radio pair and the result field in `shell_panels.cpp`, the Doxygen, and the `:shell_panels` dep.
3. `withNameDialogAnswers` (declaration and definition), `update` switched to it, the `drawDialogs` seed, and the `:tutorial_front` dep.

Each step leaves `bazel build //...` and `tools/run_tests.sh` green.

## Open questions

None.

## For the orchestrator at merge

- `docs/status/config.md`, the `player_gender` line: add that the tutorial WELCOME dialog sets it, alongside FB-9a's wizard note.
- PLAYTEST: add P-CFG-63. If FB-9a merges first and takes P-CFG-62, this ID is still free.
- Runway: FB-9 done once FB-9a and FB-9b have both merged.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] No tuning numbers; the criteria were recomputed.
- [x] The "Current state" claims are cited from code read on 26-12-19; the ImGui overload is cited from `imgui.h:641` (1.92.8).
- [x] No geometric premise; derived data: none.
- [x] The playtest step is absolute and covers 720p and 1080p; it supersedes nothing.
- [x] P-CFG-63 is free; there are no scene shots; no "with tests".
- [x] The new edges into `common` are allowed.
- [x] Blast radius filled in: two modules, eight files.
- [x] Simulation invariants are untouched.
- [x] Criteria and test contract cover every In line.
- [x] Open questions are empty.
