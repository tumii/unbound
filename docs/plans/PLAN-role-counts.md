# PLAN-role-counts: the role step shows how many teammates hold each role

Status: ready
Pair: low
Backlog source: docs/backlog/advent-18-spawning.md ("role selection shall show number of players already using that role in parenthesis (1/5), a (0/x) is drawn thick and red, any role with more than 50% of the players of the team is drawn yellow")
Concept sources: none (no `guidance/` row covers the role picker; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Series: `PLAN-RUNWAY-advent-18.md`, piece 3. Can run in parallel with the two own-team spawn plans. Not at the same time as `PLAN-ui-script`: both edit `src/unbound/app/main.cpp` and `src/unbound/app/BUILD.bazel`.

## Goal

In CTF the role step offers CAPPER, OFFENSE, DEFENSE, ON FLAG and AUTO/FLEX with no hint of what the team already has. After this plan each named role button also shows "(n/x)": n teammates already in that role, x the team's size. An uncovered role is red and bold; a role more than half the team already holds is yellow. A player can fill a gap at a glance.

## Scope

- In: a pure count, tone and text for one role (`ui/role_counts.hpp`); the four named role buttons draw a second line with the count in the tone's colour; `main.cpp` fills the counts while the role step shows.
- Out: AUTO/FLEX gets no count (flex is "no role"; bots are always flex); the scoreboard; the voice menu; any change to how roles are stored or sent; counting players who picked a role but have not spawned (they have no stats row yet).

## Current state

- Roles: `unbound/game/player_role.hpp:18` `enum class PlayerRole : std::uint8_t { k_flex, k_capper, k_offense, k_defense, k_on_flag }`, `k_player_role_count = 5`, `playerRoleLabel`.
- The client sees every player's role and team in the stats rows: `src/unbound/render/session_types.hpp:33` `PlayerScore` (`agent_id`, `team_id` (0 = MERC, survives death), `role` (`GameServer::agentRole`, k_flex for none), `present`). Bots have rows and are always flex (`docs/status/modes.md`). Every joiner that has spawned has one row (`game_host.hpp:1155`). The view holds them as `SessionView::stats` (`shell/session_datums.hpp:374`, `shared_ptr<vector<PlayerScore> const>`); the local player's id is `view->local.agent_id` (`std::optional<std::uint64_t>`, `:214`).
- Team size: `ui::suitCapTeamSize(match, local_body_team, team)` (`src/unbound/ui/funnel_panels.hpp:150`) is `match.team_population[team]` plus 1 unless the local player is already counted. `team_population` is bodies on the team plus ladder entrants without a body (`rules/match.hpp:464`), so bots count. Pre: `team <= k_max_teams`.
- The role step: `src/unbound/app/shell_panels.cpp:520` `drawRolePanelBody`: CAPPER | OFFENSE, DEFENSE | ON FLAG at half width and `ui::k_funnel_team_button_height_px` (36), then AUTO/FLEX at full width; each is `keyedButton(label, roleDigit, size, std::nullopt, nullptr)` (`:435`: a key box of side `size.y`, item spacing, then `glowButton` with the rest). It shows while `FunnelColumnView::panels.role_step` (`ui/funnel_panels.hpp:74`), i.e. with a numbered team picked in a mode with roles.
- `FunnelColumnView` (`src/unbound/app/shell_panels.hpp:137`) is filled in `src/unbound/app/main.cpp:2092-2120`. `funnel_team` there is `funnel.join_funnel.team.value_or(0)` (`:2084`). The suit readout is the pattern to follow (`suit_counts`, `ui::suitCountFor`).
- Layout: column `k_funnel_dialog_width_px` 320 (`render/view_tuning.hpp:127`), panel padding 8, so a half-width role button is (304 − spacing) / 2 wide minus its 36 px key box and spacing: about 104 logical px. The UI font is 13 px (`render/imgui_ui_scale.cpp:12`). These are logical px, the same at 1280x720 and 1920x1080 (`render/ui_scale.hpp`).
- Red already used for a refusal: `k_loadout_refused_color = IM_COL32(255, 80, 64, 255)` (`app/main.cpp:284`).
- Playtest P-FUNNEL-18 (the role picker's layout) and P-FUNNEL-22 (6) (role digits) stay valid.

## Design

- New `src/unbound/ui/role_counts.hpp` + `.cpp`, target `//src/unbound/ui:role_counts` (deps `//src/unbound/render:api` for `PlayerScore`, `//unbound/game:player_role`). Pure, no ImGui. The team size comes in as a number, so the header does not depend on `funnel_panels`.
- `FunnelColumnView` gains `std::array<ui::RoleCount, k_player_role_count> role_counts{}`, indexed by the `PlayerRole` value; the k_flex entry is unused.
- `main.cpp`: while `column.panels.role_step`, for each of the four named roles, `column.role_counts[r] = ui::roleCountFor(*view->stats, funnel_team, role, view->local.agent_id, ui::suitCapTeamSize(view->match, local_body_team, funnel_team))`. The team size is computed once. Outside the role step the array stays default and is not drawn.
- `drawRolePanelBody(view, actions)` (it now takes the view): each named role button shows two lines, each centred horizontally in the button and the pair centred vertically. Line 1 is `playerRoleLabel(role)`, line 2 is `ui::roleCountText(count)`. Both lines take the tone's colour:
  - `k_empty`: `IM_COL32(255, 80, 64, 255)`, the refusal red. Faux bold: each line drawn twice, at x and x + 1 px, the same technique as the HUD's bright rows (`render/hud.hpp:189`).
  - `k_crowded`: `IM_COL32(255, 210, 64, 255)`, a yellow chosen to read on the button fill next to the red.
  - `k_normal`: the style's text colour.
  The constants live in `shell_panels.cpp` beside the other panel colours. The key box, hover, click and digit keys are unchanged. AUTO/FLEX is unchanged.
- Fit: line 2 is at most "(99/99)", 7 glyphs; line 1's longest is "OFFENSE"/"DEFENSE"/"ON FLAG", 7 glyphs. At 13 px that is about 50 px wide, inside the ~104 px button. Two lines are about 30 px tall, inside 36.

### Public API sketch

```cpp
// src/unbound/ui/role_counts.hpp
namespace unbound::ui {

/// \brief How many of a team hold one role, against the team's size.
struct RoleCount {
    std::size_t in_role = 0;    ///< teammates (not the local player) holding the role
    std::size_t team_size = 0;  ///< the team's size, the local player included
};

/// \brief How a role's count is drawn.
enum class RoleCountTone : std::uint8_t {
    k_normal,   ///< the text colour
    k_empty,    ///< nobody holds the role: red and bold
    k_crowded,  ///< more than half the team holds it: yellow
};

/// \brief The count for `role` on `team`: in_role = the number of rows in `stats` with `present`,
///   `team_id == team`, `role == role` and `agent_id` not equal to `*local_agent_id` (no row is
///   skipped when `local_agent_id` is empty); team_size = `team_size`, copied. Pure.
/// \detail Rows of other teams, absent rows (`present == false`) and the local player's own row
///   never count. Bots count only under k_flex, the role their rows carry.
[[nodiscard]] RoleCount roleCountFor(std::span<PlayerScore const> stats, std::uint8_t team,
                                     PlayerRole role, std::optional<std::uint64_t> local_agent_id,
                                     std::size_t team_size);

/// \brief k_empty when in_role == 0; else k_crowded when 2 * in_role > team_size; else
///   k_normal. Pure.
/// \detail Exactly half is k_normal (2 of 4); one over half is k_crowded (3 of 5). With
///   team_size 0 every non-zero count is k_crowded.
[[nodiscard]] RoleCountTone roleCountTone(RoleCount const& count);

/// \brief "(<in_role>/<team_size>)", decimal, no spaces, e.g. "(1/5)". Pure.
[[nodiscard]] std::string roleCountText(RoleCount const& count);

}  // namespace unbound::ui
```

```cpp
// src/unbound/app/shell_panels.hpp, FunnelColumnView
    /// Index = PlayerRole value: the count each named role button shows during the role step
    /// (ui::roleCountFor); the k_flex entry is not drawn. Default (0 of 0) outside the role step.
    std::array<ui::RoleCount, k_player_role_count> role_counts{};
```

`drawFunnelColumn`'s doc (`shell_panels.hpp:167-187`) gains, after "none glowing": "each of the four named role buttons shows its label over ui::roleCountText(role_counts[role]), both lines centred and in the colour of ui::roleCountTone: red and faux-bold for k_empty, yellow for k_crowded, the text colour for k_normal; AUTO/FLEX shows no count."

### Blast radius

| header | target | rdeps |
|---|---|---|
| `ui/role_counts.hpp` (new) | `//src/unbound/ui:role_counts` | new leaf |
| `app/shell_panels.hpp` | `//src/unbound/app:shell_panels` | 18 |

`main.cpp` belongs to the binary. Size: 7 files (new header and `.cpp`, `ui/BUILD.bazel`, `shell_panels.hpp/.cpp`, `main.cpp`, `app/BUILD.bazel`), 2 modules, about 35 coder turns.

### Derived data

None. Presentation only.

## Acceptance criteria

- `ui::roleCountFor`, `roleCountTone` and `roleCountText` exist as sketched in `src/unbound/ui/role_counts.hpp`, tested in `role_counts_test.cc`.
- `FunnelColumnView::role_counts` exists. `main.cpp` fills it only while `panels.role_step`, with one team size for all four roles from `ui::suitCapTeamSize`.
- `drawRolePanelBody` draws the count line on CAPPER, OFFENSE, DEFENSE and ON FLAG and none on AUTO/FLEX. The tone colours and the faux bold are as in Design (the reviewer reads `shell_panels.cpp`).
- The role step's rectangle, key boxes, digits and click targets are unchanged. P-FUNNEL-18 and P-FUNNEL-22 (6) still describe it.

## Test contract

- `roleCountFor`: one stats vector with rows on teams 1 and 2, roles mixed, one row `present == false`, one row the local player's. Classes: count on the asked team only; absent rows skipped; the local row skipped when `local_agent_id` names it and counted when it is empty; a bot-like flex row counts only for k_flex; an empty `stats` gives 0; `team_size` copied verbatim.
- `roleCountTone`: (0, 5) k_empty; (0, 0) k_empty; (1, 5) k_normal; (2, 4) k_normal (exactly half); (3, 5) k_crowded; (3, 4) k_crowded; (1, 1) k_crowded; (1, 0) k_crowded.
- `roleCountText`: (1, 5) "(1/5)"; (0, 12) "(0/12)"; (10, 10) "(10/10)".
- Smoke: a CTF `SessionView`-shaped input is not needed. The smoke is `roleCountFor` over a 5-row team-1 stats vector (two cappers, one defense, two flex bots) with team size 6 (local player not yet in a row). Then the four roles read capper (2/6) k_normal, offense (0/6) k_empty, defense (1/6) k_normal, on flag (0/6) k_empty.
- Not tested: the ImGui drawing, colour values, the faux-bold offset.

## Playtest steps

- P-FUNNEL-27 Role counts (`./play --host`, server preset CTF, `bots 0`, 1280x720 then 1920x1080; a second `./play --connect 127.0.0.1` and a third client; everyone joins CORE):
  1. Host picks CORE. Correct: CAPPER (0/1), OFFENSE (0/1), DEFENSE (0/1), ON FLAG (0/1), each count red and bold (two lines per button, nothing clipped); AUTO/FLEX shows no count.
  2. Host picks DEFENSE and spawns; the second client picks CORE. Correct: on the second client DEFENSE reads (1/2) in the normal colour, the other three (0/2) in red and bold.
  3. The second client picks DEFENSE and spawns; the third client picks CORE. Correct: on the third client DEFENSE reads (2/3) in yellow, the other three (0/3) in red and bold.
  4. While the third client still has not spawned, the host presses M, clicks SELECT TEAM, then CORE. Correct: the host's DEFENSE reads (1/2) in the normal colour. Its own row is not counted, and the unspawned third client is not in the team yet.
  - Wrong: a count that includes the other team or the asking player; a count on AUTO/FLEX.
  - Over-corrected: no counts when the role step is reopened after a role was picked.

Supersedes no step.

## Sequencing

1. `ui/role_counts.hpp` + `.cpp` and the `:role_counts` target in `src/unbound/ui/BUILD.bazel`. `bazel build //src/unbound/ui:role_counts`.
2. `app/shell_panels.hpp`: the `role_counts` field and the doc; `shell_panels.cpp`: `drawRolePanelBody` takes the view and draws the counts; the `:role_counts` dep on `//src/unbound/app:shell_panels`. Builds with the array still default (counts read "(0/0)", red, but only in the role step).
3. `app/main.cpp`: fill `column.role_counts` during the role step; the dep on the `main` binary target if it includes the header. `tools/run_tests.sh`.

Parallel with `PLAN-own-team-spawn-markers` and `PLAN-own-team-spawn-zones`; not with `PLAN-ui-script`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (`ui -> render:api`, `ui -> game` are listed); no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
