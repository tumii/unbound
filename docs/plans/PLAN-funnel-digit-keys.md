# PLAN-funnel-digit-keys: team, Auto, spectate and role picks on the digit keys

Status: ready
Pair: normal
Backlog source: none (the developer's draft in the planning session, quoted below)
Concept sources: none (no `guidance/` row covers spawn-screen keys; checked `grep -ri "funnel\|select team\|F1" guidance/`)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft, verbatim:
> Spawn funnel key improvements/changes:
> Teams shall get 1,2,... As keys, same style as loadout (with preambled number in a box; but it should also be clickable, like the rest)
> Roles get the same treatment (numbers, press able/clickable)
> Remove F1, F2,.. from the key binds for teams; instead bund F1 as secondary for M and F2 as secondary for L.

The developer's decisions, made in planning:
- Auto-join is digit **0**, Spectate (the "forfeit" button for a duelist) is digit **8**. F1-F5 and F8 do nothing on the spawn screen any more.
- Roles follow reading order: **1** CAPPER, **2** OFFENSE, **3** DEFENSE, **4** ON FLAG; AUTO/FLEX is **0**, like Auto.
- The number box is clickable on the team, role and loadout panels. A click on the box does what a click on its button does.
- The F1/F2 secondary binds for M and L are the follow-up plan `PLAN-funnel-fkey-screens.md`. They land after this plan because F1 must stop picking team 1 first.

## Goal

On the spawn screen, the top-row digits pick from whichever panel is active: teams on SELECT TEAM, roles on the role step, loadouts on SELECT LOADOUT. Every choice shows its digit in a key box in front of its button, the same way the loadout rows do now. One hand stays on 0-9 for the whole funnel, and F1/F2 become free for M and L.

## Scope

- In:
  - A new pure rule header `src/unbound/ui/funnel_keys.hpp`: which step the digits address, what each digit does on each step, and the digit each team and role button shows.
  - Router: the funnel key stage maps top-row 0-9 through that rule. F1-F5 and F8 stop being funnel keys.
  - `shell::k_key_0` (top-row 0).
  - Spawn-screen column (`app/shell_panels.cpp`): a clickable key box before every team button, Auto, Spectate/Forfeit and every role button. The loadout rows' existing box becomes clickable. Button labels drop the "(F1)", "(F5)", "(F8)" suffixes.
  - Removing `k_spectate_key_hint` and `k_auto_team_key_hint` from `ui/join_prompt.hpp`.
  - Closing issue `26-10-17-14` (F3 overlay plus team 3 while watching; the F5 lag window). Once F3 and F5 are no longer team or auto keys, neither collision can happen.
  - Comment updates where a header still names F1-F5/F8 as funnel keys (list in Sequencing step 5).
- Out:
  - F1/F2 as secondaries of `bind_map`/`bind_loadout_screen`: `PLAN-funnel-fkey-screens.md`.
  - Keypad loadout keys (`bind_loadout_1..9`): unchanged, they still pick loadouts at every step.
  - Making funnel digits rebindable. They stay hard-coded like F1-F8 were.
  - Panel geometry (`funnelColumnLayout`, row heights, column width): unchanged.
  - Removing the now-unused `k_key_f1`/`k_key_f8` constants from `shell/keys.hpp`. Tests still use them, and removing them would rebuild 31 targets for no behaviour change.
  - `docs/KEYS.md`, `docs/PLAYTEST.md` and status files belong to the orchestrator (see Derived data).

## Current state

- Funnel stages: `ui::JoinStage` in `src/unbound/ui/join_flow.hpp` (team, role, loadout, spawn). There is a role step only when `JoinFunnel::roles`, and `game/player_role.hpp` `modeHasRoles` is true for `ModeKind::k_ctf` only. `PlayerRole` is `{k_flex, k_capper, k_offense, k_defense, k_on_flag}` with `k_player_role_count = 5`.
- Panel states: `ui::funnelPanels` in `src/unbound/ui/funnel_panels.hpp` returns `FunnelPanels{team, loadout, spawn, map_active, scoreboard_over_lower, role_step}`. Team is `k_active` while a team is owed (also while watching, auto-pending or the reopened team panel); `role_step` is true while a role is owed. `shell::funnelPanelsOf(FunnelState, ShellSession)` (`shell/funnel.cpp:92`) passes `team_choice = !session.tutorial_active`, so in the tutorial the team panel is never `k_active`.
- Router (`src/unbound/shell/routing.cpp:592-617`, stage `RouteStage::k_funnel_keys`): gated on not replay, no panel, `(!tutorial_active || context.tutorial_map_screen)`, not connecting, fresh down, `context.funnel_input_live`. Today it emits `ChooseLoadout{1..9}` for top-row 1-9 on every step. Outside the tutorial it also emits `PickTeam{0}` for F1 (teamless), `PickTeam{1..4}` for F1-F4 plus `AutoTeam` for F5 (team modes), and `Spectate` for F8. A role has no key today: `PickRole` comes only from the panel. `shell.hpp:210` documents that `ChooseLoadout` does nothing on the spawn screen while `funnelPanelsOf(...).team` is `k_active`, so today's digits are inert on the team and role steps.
- `RouteContext` (`src/unbound/shell/routing.hpp:273`) already carries `funnel_input_live`, `map_active` (from `funnelPanelsOf`, set in `shell.cpp:289`) and `team_count`. The `RouteStage::k_debug_overlay` stage (F3 in play) sits right before `k_funnel_keys` and resumes into it. That is issue `26-10-17-14`, linked at `routing.cpp:580`.
- Commands (`routing.hpp:159-172`): `ChooseLoadout{int index}`, `PickTeam{uint8 team}` (0 = MERC), `AutoTeam{}`, `PickRole{PlayerRole role}`, `Spectate{}`. `applyFunnelCommand` (`shell/funnel.hpp:120-190`) applies them. Nothing changes there.
- Keys: `src/unbound/shell/keys.hpp` has `k_key_1..k_key_9 = 30..38` and no top-row 0. In SDL3 `SDL_SCANCODE_0 = 39` (`SDL3/SDL_scancode.h:99` of the pinned `sdl3_src`). `app/frame_pump.cpp:21-32` holds the `static_assert`s that tie `shell::k_key_*` to SDL scancodes.
- Drawing (`src/unbound/app/shell_panels.cpp`):
  - `drawTeamPanelBody` (l. 267) draws one full-width `glowButton` per team with the label `teamDisplayName(team) + "  (F<n>)"` and height `k_funnel_team_button_height_px` (36). The team glow is `teamGlowFill`. It reports hover through `hovered`.
  - Below the teams, at height `k_funnel_auto_spectate_height_px` (28): `"AUTO  (" + k_auto_team_key_hint + ")"` at half width (team modes only), then `"<SPECTATE|FORFEIT>  (" + k_spectate_key_hint + ")"` at half width, or full width in a teamless mode.
  - `drawRolePanelBody` (l. 312): CAPPER | OFFENSE, DEFENSE | ON FLAG at half width and height 36, then AUTO/FLEX at full width and height 28, all unlit.
  - `drawLoadoutPanelBody` (l. 331) draws the key box with `render::drawKeycaps` (`render/keycaps.hpp:54`, `Keycap{label, key_name, lit, col, row}`) over an `ImGui::Dummy` of `columns.key_w` x `k_funnel_loadout_row_height_px`, so the box takes no click. Rows sit inside `BeginDisabled(!suit_open || !team)`.
  - The column is `k_funnel_dialog_width_px = 320` wide (`render/view_tuning.hpp:124`), padding 8, so the inner width is 304 px.
- ImGui 1.92.8 (`MODULE.bazel`, `strip_prefix = "imgui-1.92.8"`): `InvisibleButton` (`imgui_widgets.cpp:844`) goes through `ButtonBehavior`, and `ItemHoverable` (`imgui.cpp` ~l. 5012) returns false for an item carrying `ImGuiItemFlags_Disabled`. So an `InvisibleButton` inside `BeginDisabled` neither hovers nor clicks.
- Hints: `src/unbound/ui/join_prompt.hpp` holds `k_spectate_key_hint = "F8"` and `k_auto_team_key_hint = "F5"`, read only by `shell_panels.cpp`.
- Issue `docs/issues/low-26-10-17-14-f3-overlay-and-team-while-watching.md`: closed by this plan (see Scope).

## Design

Modules: `ui` (new leaf header), `shell` (router, context), `app` (drawing, one `static_assert`). Every dependency edge points the way MAP.md and `scripts/dependency_rules.txt` already allow: `shell:routing` depends on `ui:voice_menu` and `shell_panels` depends on `ui:funnel_panels` today. The one new edges are `//src/unbound/shell:routing -> //src/unbound/ui:funnel_keys` and `//src/unbound/app:shell_panels -> //src/unbound/ui:funnel_keys`, both shell/app to ui.

New target in `src/unbound/ui/BUILD.bazel`:
```
cc_library(
    name = "funnel_keys",
    hdrs = ["funnel_keys.hpp"],
    visibility = ["//visibility:public"],
    deps = ["//unbound/game:game_mode", "//unbound/game:player_role"],
)
```
The header has no ImGui, no SDL and no shell types. `funnel_keys` does not depend on `funnel_panels`: the shell passes the two panel facts in as booleans.

Digit table. These numbers are the developer's decision and the documented contract:

| Step | 1 .. team_count | 1 (teamless) | 2-4 | 5-7 | 8 | 9 | 0 |
|---|---|---|---|---|---|---|---|
| team | that team | MERC (team 0) | team if <= team_count | none | Spectate | none | Auto (team modes), none (teamless) |
| role | 1 CAPPER | | 2 OFFENSE, 3 DEFENSE, 4 ON FLAG | none | none | none | AUTO/FLEX |
| loadout | loadout n for every digit 1-9 | | | | | | none |

`k_spectate_digit (8) > k_max_teams (4)`, so Spectate never shares a digit with a team. The header `static_assert`s this.

Router (`RouteStage::k_funnel_keys`): same gate as today. A key down that is top-row 1-9 or 0 becomes `funnelDigitAction(context.funnel_key_step, context.team_count, digit)`. `k_loadout` becomes `ChooseLoadout{loadout}`, `k_team` becomes `PickTeam{team}`, `k_auto_team` becomes `AutoTeam{}`, `k_spectate` becomes `Spectate{}`, `k_role` becomes `PickRole{role}`. `k_none` and any other key emit nothing, and the event goes on to `k_keypad_loadout` exactly as a non-matching key does today. In a tutorial session (`session.tutorial_active`) only `k_loadout` fires, the same as today's "only ChooseLoadout fires in a tutorial". The F1-F4, F5 and F8 branches are deleted. `RouteContext::funnel_key_step` is set in `shell.cpp` next to `map_active`, from the same `funnelPanelsOf` result: `ui::funnelKeyStep(panels.team == ui::PanelState::k_active, panels.role_step)`. Compute `funnelPanelsOf` once there and read both fields from it.

Drawing (`app/shell_panels.cpp`, anonymous namespace): one helper draws "key box + button" as a single click target.
- `bool keyedButton(char const* label, int digit, ImVec2 size, std::optional<ImVec4> glow_fill, bool* hovered)`.
- It draws a square box of side `size.y` at the cursor with `render::drawKeycaps`: `Keycap{std::to_string(digit), {}, glow_fill.has_value(), 0, 0}`, lit colour `*glow_fill` when set, else `k_glow_fill`, alpha `ImGui::GetStyle().Alpha`.
- Over the box it places `ImGui::InvisibleButton("##key", {size.y, size.y})`, then `SameLine()`, then `glowButton(label, {max(0, size.x - size.y - ItemSpacing.x), size.y}, glow_fill)`.
- It returns box-clicked || button-clicked. `*hovered` is true when either item is hovered (when `hovered` is non-null).

Use it as follows:
- Team rows: label `teamDisplayName(team)` with no suffix, digit `ui::teamDigit(team, funnel.team_count)`, size `{inner_w, 36}`, glow `teamGlowFill` when `!watching && funnel.team == team` as today. Hover over either part sets `*hovered = team`.
- Auto (team modes): label `"AUTO"`, digit `ui::k_auto_team_digit`, size `{half_w, 28}`, glow `plainGlow(auto_pending)`.
- Spectate: label the upper-cased `spectateActionWord` as today, digit `ui::k_spectate_digit`, size `{teamed ? half_w : inner_w, 28}`, glow `plainGlow(watching)`.
- Roles: the same order and sizes as today. Each button gets digit `ui::roleDigit(role)` and stays unlit.
- Loadout rows: replace the `ImGui::Dummy(key_w, row_h)` over the drawn box with `ImGui::InvisibleButton("##key", {key_w, row_h})`. A click on it calls `choose_loadout(i, loadout)` like the button. It sits inside the row's existing `BeginDisabled`, so a disabled row's box takes no click (ImGui behaviour cited above). The loadout rows keep their own columns (`loadoutRowColumns`) and do not use `keyedButton`.

Room check from the plan's own numbers: inner width 304, `ItemSpacing.x` = the style's, half width = (304 - s) / 2. With s = 8 that is 148, so a half button keeps 148 - 36 - 8 = 104 px (height-36 rows) or 148 - 28 - 8 = 112 px (Auto/Spectate). That holds "SPECTATE", "FORFEIT", "OFFENSE" and "ON FLAG" at the default font with room to spare. The column is fixed in logical px, so this is the same at 1280x720 and 1920x1080.

No sim, wire, thread, config or map-format change. No new binding: digits stay hard-coded (`KEYS.md` "Hard-coded" table).

### Public API sketch

`src/unbound/ui/funnel_keys.hpp` (new):

```cpp
#pragma once

#include <cstdint>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/player_role.hpp"

// The spawn screen's digit keys as pure rules: which funnel step the top-row digits 0-9 address,
// what each digit does there, and the digit each team and role button shows. The router and the
// panels both read these, so a key and its label never disagree. No ImGui, no SDL.
namespace unbound::ui {

/// \brief The funnel step the top-row digits address.
enum class FunnelKeyStep : std::uint8_t {
    k_team,     ///< SELECT TEAM is active: teams, Auto, Spectate
    k_role,     ///< the role step: roles
    k_loadout,  ///< everything else: loadouts (also when no panel takes digits)
};

/// \brief The step the digits address: k_role when `role_step`, else k_team when
///   `team_active`, else k_loadout. Pure.
/// \detail The shell passes FunnelPanels::team == PanelState::k_active and FunnelPanels::role_step
///   of the same funnelPanels result. role_step wins whatever team_active says.
[[nodiscard]] constexpr FunnelKeyStep funnelKeyStep(bool team_active, bool role_step);

/// \brief The digit of the Auto (auto-join) button on the team step: 0.
inline constexpr int k_auto_team_digit = 0;
/// \brief The digit of the Spectate/Forfeit button on the team step: 8 (above every team's digit).
inline constexpr int k_spectate_digit = 8;
/// \brief The digit of the AUTO/FLEX role button on the role step: 0.
inline constexpr int k_flex_role_digit = 0;
static_assert(k_spectate_digit > k_max_teams, "spectate must not share a digit with a team");

/// \brief The digit a team button shows and answers to: 1 for k_merc_team in a teamless mode
///   (team_count == 0), else `team` itself. Pure.
/// \pre team_count <= k_max_teams; team_count == 0 implies team == k_merc_team; team_count > 0
///   implies 1 <= team <= team_count. Other inputs are undefined.
[[nodiscard]] constexpr int teamDigit(std::uint8_t team, std::uint8_t team_count);

/// \brief The digit a role button shows and answers to: k_capper 1, k_offense 2, k_defense 3,
///   k_on_flag 4, k_flex k_flex_role_digit (0). Distinct per role. Pure.
/// \pre role < k_player_role_count.
[[nodiscard]] constexpr int roleDigit(PlayerRole role);

/// \brief What a digit press asks for.
enum class FunnelDigitKind : std::uint8_t {
    k_none,       ///< the digit means nothing on this step
    k_team,       ///< pick FunnelDigitAction::team
    k_auto_team,  ///< ask the server to pick the team
    k_spectate,   ///< spectate (a duelist: forfeit)
    k_role,       ///< pick FunnelDigitAction::role
    k_loadout,    ///< choose saved loadout FunnelDigitAction::loadout
};

/// \brief One digit press's meaning. Fields the kind does not name keep their defaults
///   (team 0, role k_flex, loadout 0).
struct FunnelDigitAction {
    FunnelDigitKind kind = FunnelDigitKind::k_none;
    std::uint8_t team = 0;
    PlayerRole role = PlayerRole::k_flex;
    int loadout = 0;
};

/// \brief The meaning of top-row digit `digit` on `step` with `team_count` teams. Pure.
/// \pre 0 <= digit <= 9; team_count <= k_max_teams. Other inputs are undefined.
/// \detail
///   - k_team, team_count == 0: digit 1 -> k_team with team k_merc_team; k_spectate_digit ->
///     k_spectate; every other digit (0 included: a teamless mode has no Auto) -> k_none.
///   - k_team, team_count > 0: 1 <= digit <= team_count -> k_team with team == digit;
///     k_auto_team_digit -> k_auto_team; k_spectate_digit -> k_spectate; every other digit ->
///     k_none.
///   - k_role: the digit roleDigit(r) of some role r -> k_role with role r; 5-9 -> k_none.
///   - k_loadout: 1-9 -> k_loadout with loadout == digit; 0 -> k_none.
///   So for every team t valid under teamDigit's precondition, funnelDigitAction(k_team,
///   team_count, teamDigit(t, team_count)) is {k_team, t}, and for every role r,
///   funnelDigitAction(k_role, n, roleDigit(r)) is {k_role, r} for any valid n.
[[nodiscard]] constexpr FunnelDigitAction funnelDigitAction(FunnelKeyStep step,
                                                            std::uint8_t team_count, int digit);

}  // namespace unbound::ui
```

`src/unbound/shell/keys.hpp` (added after `k_key_9`):

```cpp
/// \brief The letter-row digit key 0 (SDL_SCANCODE_0, right after SDL_SCANCODE_9).
inline constexpr KeyCode k_key_0 = 39;
```

`src/unbound/shell/routing.hpp`, `RouteContext` (new field, next to `map_active`):

```cpp
    /// ui::funnelKeyStep(panels.team == ui::PanelState::k_active, panels.role_step) of the
    /// funnel's funnelPanelsOf: the step the top-row digits address in k_funnel_keys.
    ui::FunnelKeyStep funnel_key_step = ui::FunnelKeyStep::k_loadout;
```

`routing.hpp`, the `k_funnel_keys` bullet of the `routeEventStep` handler list. Replace it whole with:

```
///   - k_funnel_keys: a non-repeat key down outside a replay, outside the tutorial or with
///     tutorial_map_screen, no panel open, not connecting, with funnel_input_live, on a top-row
///     digit (k_key_1..k_key_9 as 1-9, k_key_0 as 0): ui::funnelDigitAction(funnel_key_step,
///     team_count, digit) -> k_loadout ChooseLoadout{loadout}, k_team PickTeam{team},
///     k_auto_team AutoTeam, k_spectate Spectate, k_role PickRole{role}; k_none and every other
///     key emit nothing here. In a tutorial only k_loadout fires: team, auto-team, spectate and
///     role digits stay inert at every phase, completed included. No function key is a funnel
///     key.
```

Command doc lines in `routing.hpp` that change:

```cpp
/// \brief The Auto digit (ui::k_auto_team_digit) or button on the team step of a team mode: ask
///   the server to pick a team.
struct AutoTeam {};
/// \brief A role digit (ui::roleDigit) or button on the role step: pick `role` for the current
///   team.
struct PickRole { ... };
/// \brief The spectate digit (ui::k_spectate_digit) or button on the team step: ask to spectate.
struct Spectate {};
```
Also: `RouteContext::tutorial_map_screen`'s doc says "the team, auto-team, role and spectate digits never act in a tutorial" in place of "F1-F5 (team, auto-team) and F8 (spectate) never open in a tutorial".

`src/unbound/ui/join_prompt.hpp`: delete `k_spectate_key_hint` and `k_auto_team_key_hint`. The file comment then says it holds the spawn-pick refusal texts and the loadout-screen hint. The digits live in `ui/funnel_keys.hpp`.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `shell/keys.hpp` | `//src/unbound/shell:keys` | 31 |
| `ui/funnel_keys.hpp` (new) | `//src/unbound/ui:funnel_keys` | 0 today, then 2 direct |
| `shell/routing.hpp` | `//src/unbound/shell:routing` | 21 |
| `ui/join_prompt.hpp` | `//src/unbound/ui:join_prompt` | 24 |
| `app/shell_panels.cpp` (no header change) | `//src/unbound/app:shell_panels` | 13 |
| `shell/shell.cpp` (no header change) | `//src/unbound/shell:shell` | 9 |
| comment only: `ui/tutorial_view.hpp` | `//src/unbound/ui:tutorial_view` | 123 |
| comment only: `ui/bodiless_kind.hpp` | `//src/unbound/ui:bodiless_kind` | 98 |
| comment only: `ui/join_flow.hpp` | `//src/unbound/ui:join_flow` | 34 |
| comment only: `ui/spawn_screen_exit.hpp` | `//src/unbound/ui:spawn_screen_exit` | 23 |

`keys.hpp` gets its own first step. The four comment-only headers come last in one commit: no code depends on them changing, and only that step pays the 123-target rebuild.

Size: 11 changed source files plus 3 BUILD lines and the 4 comment-only headers, in 3 modules (`ui`, `shell`, `app`). That is at the plan size limit. The three modules are unavoidable: the rule lives in `ui`, the router in `shell` and the drawing in `app`. The comment-only edits are one line each. The part that would add a fourth module (`config`) is split into `PLAN-funnel-fkey-screens.md`. Existing tests to retarget: about 28 F-key presses in `routing_test.cc`, 10 in `shell_smoke_test.cc` and about 5 in `shell_test.cc`. Rough coder turns: 80-110.

### Derived data

- No hold tables, layouts, baked maps, kernel hash, snapshot version or wire format are touched. `funnelColumnLayout` is unchanged.
- Docs the orchestrator updates when the plan lands:
  - `docs/KEYS.md`: the hard-coded rows "Loadout pick", "Join team 1-4", "Play", "Auto-join" and "Spectate" become the digit table above. The "F5 has two meanings" paragraph is deleted, since F5 is only debug spectate and F3 only the overlay. "The weapon-slot keys take the exact negation" stays.
  - The tutorial line "team (F1-F5) and spectate (F8) keys" changes to name the digits.
  - `docs/PLAYTEST.md` steps that press F1-F5 to pick a team or F8 to spectate need new keys (`grep -n "F1\b\|F5\b\|F8\b" docs/PLAYTEST.md`; e.g. P-HUD-13's "hold F5" while watching, P-HUD-21, P-HUD-34, P-VIS-05).
  - The status file for the funnel area.
- Issue `26-10-17-14` closes: delete the file and the `// ISSUE 26-10-17-14` line at `routing.cpp:580`.

## Acceptance criteria

- `src/unbound/ui/funnel_keys.hpp` exists with the declarations of the sketch, and `//src/unbound/ui:funnel_keys` depends only on `//unbound/game:game_mode` and `//unbound/game:player_role`.
- `shell::k_key_0 == 39` and `app/frame_pump.cpp` `static_assert`s `sh::k_key_0 == SDL_SCANCODE_0`.
- `routing.cpp`'s `k_funnel_keys` case has no reference to `k_key_f1`, `k_key_f5` or `k_key_f8`. `grep -n "k_key_f[1-8]" src/unbound/shell/routing.cpp` shows only the F3 overlay and F5 debug-spectate stages.
- With `funnel_input_live`, a fresh top-row digit press emits exactly the command the digit table gives for `context.funnel_key_step` and `context.team_count`, for every team count 0-4 and every step. F1, F2, F4 and F8 emit no funnel command. F3 and F5 emit only `ToggleDebugOverlay` / `ToggleDebugSpectate` in play, and nothing on the spawn screen.
- In a tutorial session, digits emit `ChooseLoadout` only (with `tutorial_map_screen`), whatever `funnel_key_step` is.
- `shell.cpp` sets `context.funnel_key_step` from the same `funnelPanelsOf` call that sets `context.map_active`.
- `shell_panels.cpp` draws a key box before every team button, the Auto and Spectate/Forfeit buttons and every role button. The box shows `teamDigit`, `k_auto_team_digit`, `k_spectate_digit` or `roleDigit`, and a click on the box calls the same action as its button. Team, Auto and Spectate labels carry no "(F…)" suffix.
- The loadout row's key box is an `InvisibleButton` that calls `choose_loadout` and lies inside the row's `BeginDisabled`.
- `ui/join_prompt.hpp` no longer declares `k_spectate_key_hint` or `k_auto_team_key_hint`. `grep -rn "k_spectate_key_hint\|k_auto_team_key_hint" src` is empty.
- `docs/issues/low-26-10-17-14-f3-overlay-and-team-while-watching.md` is deleted, and `grep -rn "26-10-17-14" src` is empty.
- No source comment names F1-F5 or F8 as a funnel key. `grep -rn "F1-F5\|(F8)\|F8)" src --include=*.hpp --include=*.cpp` is empty, except mentions of F5 as debug spectate.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`ui::funnelKeyStep` (pure, 4 inputs): (false,false) gives k_loadout, (true,false) gives k_team, (false,true) and (true,true) give k_role.

`ui::teamDigit`: teamless (0, MERC) gives 1. For every team_count n in 1-4 and every team t in 1..n, the result is t. Out-of-precondition inputs are undefined; do not test them.

`ui::roleDigit`: the five results are pairwise distinct. k_flex gives `k_flex_role_digit`. CAPPER, OFFENSE, DEFENSE and ON FLAG give 1, 2, 3, 4 (documented contract). Round trip: `funnelDigitAction(k_role, n, roleDigit(r))` is `{k_role, r}` for every r.

`ui::funnelDigitAction`. Classes per step, for each team_count 0-4 where it matters:
- k_team, n = 0: 1 gives MERC. 8 gives spectate. 0, 2-7 and 9 give none.
- k_team, n in 1-4: 1..n give that team. n+1..7 and 9 give none (e.g. n = 2: 3 gives none). 0 gives auto. 8 gives spectate. Boundary: digit n gives a team, digit n+1 gives none (for n < 4).
- k_role: 0-4 give the role by `roleDigit`. 5-9 give none.
- k_loadout: 1-9 give that loadout. 0 gives none.
- Fields the kind does not name keep their defaults (team 0, role k_flex, loadout 0).
- A digit outside 0-9 or team_count > 4 is undefined; do not test it.

Router (`shell::routeEventStep` / `routeEvents` through `RouteContext`):
- On the spawn screen with `funnel_input_live`, `funnel_key_step = k_team` and team_count 2: k_key_1 gives `PickTeam{1}`, k_key_0 gives `AutoTeam`, k_key_8 gives `Spectate`, and k_key_3 gives no funnel command.
- With team_count 0: k_key_1 gives `PickTeam{0}`, and k_key_0 gives nothing.
- With `k_role`: k_key_2 gives `PickRole{k_offense}`, k_key_0 gives `PickRole{k_flex}`, and k_key_5 gives nothing.
- With `k_loadout`: k_key_9 gives `ChooseLoadout{9}`, and k_key_0 gives nothing.
- F1, F4 and F8 on the spawn screen give no funnel command at any step.
- Watching in play (`app_mode == k_playing`, `funnel_input_live` true, team_count 3) with `k_team`: F3 gives `ToggleDebugOverlay` and no `PickTeam`, and k_key_3 gives `PickTeam{3}`.
- A repeat key down gives nothing. A tutorial session with `tutorial_map_screen` and `k_team` or `k_role` gives nothing for any digit, and `ChooseLoadout` for 1-9 on `k_loadout`.

Shell: `funnel_key_step` follows `funnelPanelsOf`. For example, after a team pick in a CTF view (roles), the next digit press is a role.

Smoke (shell, the entry points the app uses: `Shell` frames with key events):
1. CTF view, 2 teams, bodiless on the spawn screen.
2. Press 1: a `TeamRequest` for team 1.
3. Press 2: a `TeamRequest{1, k_offense}`.
4. Press 3: loadout 3 chosen, and the spawn panel becomes active (`funnelPanelsOf(...).spawn == k_active`).
5. Then a teamless view: press 1 gives a `TeamRequest` for team 0.

Not tested: drawing (`shell_panels.cpp` key boxes, labels, click areas: playtest), pixel sizes, the `k_key_*` scancode values beyond the existing `static_assert`s.

Existing tests that press F1/F5/F8 to pick a team, auto-join or spectate are retargeted to the digit with the same intent: F1 becomes k_key_1 (or k_key_n for team n), F5 auto becomes k_key_0, F8 becomes k_key_8. Tests that pin F3 and F5 as funnel keys while watching are rewritten to the new rule above. The coder lists them under "Tests I rewrote or deleted".

## Playtest steps

P-FUNNEL-22 Digit keys on the spawn screen (`./play --host`, `bots 2`, 1280x720, then the same at 1920x1080):
1. tdm, 2 teams, on the spawn screen. SELECT TEAM shows a box "1" before the first team, "2" before the second, "0" before AUTO and "8" before SPECTATE. No "(F1)", "(F5)" or "(F8)" anywhere.
2. Press 2: team 2 is taken, SELECT LOADOUT opens, and the loadout boxes read 1-9.
3. Press 4: loadout 4 is confirmed and the spawn panel is active.
4. Click SELECT TEAM, then click the "1" box itself (not the button): team 1 is taken.
5. Press 0: auto-join. Press 8: spectating. Press 1 while watching: back on team 1.
6. CTF (`/force mode ctf`): after a team, the role panel shows 1 CAPPER, 2 OFFENSE, 3 DEFENSE, 4 ON FLAG and 0 AUTO/FLEX. Press 3: DEFENSE taken, loadout step.
7. roam (teamless): one team row with box "1" and SPECTATE with box "8"; 1 joins.
8. F1, F2, F4, F5 and F8 on the spawn screen do nothing. F5 in play still toggles debug spectate, and F3 in play toggles only the overlay.

Wrong: a key box missing, a box that does not take a click, a digit that picks the wrong team or role, a disabled (capped) loadout row whose box still takes a click, button text clipped at either resolution, or an F-key still picking. Over-corrected: digits picking a team while the loadout panel is active.

## Sequencing

1. `shell/keys.hpp`: add `k_key_0 = 39`. `app/frame_pump.cpp`: extend the digit `static_assert` with `sh::k_key_0 == SDL_SCANCODE_0`. Commit (31 rdeps; nothing else in this commit).
2. `ui/funnel_keys.hpp` and its `cc_library` in `ui/BUILD.bazel`, exactly as the sketch. No users yet; the build stays green. Commit.
3. Router:
   - `shell/BUILD.bazel` `:routing` gains `"//src/unbound/ui:funnel_keys"`.
   - `routing.hpp`: the include, `RouteContext::funnel_key_step`, the command and handler-list docs.
   - `routing.cpp`: the `k_funnel_keys` case rewritten. Drop the `ISSUE 26-10-17-14` comment line and delete the issue file.
   - `shell.cpp`: set `context.funnel_key_step`.
   - Retarget the existing shell/routing tests that pressed F1/F5/F8.
   - Commit; `tools/run_tests.sh` green.
4. Panels:
   - `app/BUILD.bazel` `:shell_panels` gains `"//src/unbound/ui:funnel_keys"`.
   - `shell_panels.cpp`: `keyedButton`, the team, Auto, Spectate and role bodies, and the clickable loadout box.
   - `ui/join_prompt.hpp`: drop the two F hints and fix its file comment. If `unused_deps.py` then flags `shell_panels` -> `ui:join_prompt`, drop that dep (`funnel_panels` still uses `join_prompt`).
   - Commit.
5. Comment-only updates, one commit:
   - `ui/tutorial_view.hpp:58` "The team (F1-F5) and spectate (F8) keys" becomes "The team, auto-team, role and spectate digits".
   - `ui/bodiless_kind.hpp:14` "(F8)" becomes "(Spectate)".
   - `ui/spawn_screen_exit.hpp:28` "(F8)" becomes "(Spectate)".
   - `ui/join_flow.hpp:288` "(team/suit keys, F8)" becomes "(the funnel digits)".
   - Also `ui/join_flow_test.cc:70`'s message "F1 = play" becomes "1 = play".
   - Run `tools/run_tests.sh` once.

Steps 1-2 touch no file another open plan is likely to touch. Steps 3-4 conflict with any plan that edits `shell/routing.*` or `app/shell_panels.cpp`. `PLAN-funnel-fkey-screens.md` must start after this plan is merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the developer's digit decision; `SDL_SCANCODE_0 = 39` from the SDL header; layout px from `funnel_panels.hpp`/`view_tuning.hpp`), and the room check was recomputed.
- [x] Every "Current state" claim is cited from code read for this plan (routing.cpp, routing.hpp, funnel_panels.hpp, join_flow.hpp, shell_panels.cpp, shell.cpp, funnel.cpp, keys.hpp, ImGui 1.92.8 and SDL3 sources).
- [x] No geometric, manoeuvre or search premise, so no probe is needed. No derived data beyond the docs listed.
- [x] P-FUNNEL-22 is the next free ID (P-FUNNEL-21 is the highest). Issue 26-10-17-14 exists. No scene shots. No "with tests" in the coder steps.
- [x] New edges shell->ui and app->ui are already allowed directions. No include cycle (`funnel_keys` depends only on `unbound/game`).
- [x] Blast radius filled in. `keys.hpp` and the widely included comment-only headers have steps of their own. The plan is at the size limit, with the reason stated.
- [x] Simulation invariants untouched (no sim code).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
