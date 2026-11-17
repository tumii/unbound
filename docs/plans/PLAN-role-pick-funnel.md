# PLAN-role-pick-funnel: the "pick role" step in the spawn funnel

Status: ready
Pair: normal
Backlog source: docs/backlog/spotting-and-roles.md ("for CTF only: in the spawn funnel, after the pick team, in the same spot, there is a "pick role" dialog: options: capper, offense, defense, on flag, AUTO/FLEX")
Concept sources: guidance/unbound - gameplay.csv row "role dependent,in objective-based game modes scores might differ per role per task"; guidance/unbound - progression.csv row "role tutorials" (default CTF roles).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: plan 4 of the spotting-and-roles series. Needs PLAN-player-role-type (the enum and labels) and PLAN-role-pick-server (`TeamRequestData::role`, `GameServer::setAgentRole`, `GameHost::requestLocalRole`) merged. PLAN-role-scoreboard forwards `shell::TeamRequest::role` from the three session threads to the server and shows the role on the scoreboard; until it lands, a picked role stays in the funnel and the server keeps k_flex.

## Goal

In CTF, right after the team pick, the SELECT TEAM panel turns into a role picker (CAPPER, OFFENSE, DEFENSE, ON FLAG, AUTO/FLEX) in the same place; spawning waits for the pick. Every team request then carries the chosen role, so the server can score, show and announce it (the backlog: the role "is known on server").

## Scope

- In: `ui::JoinFunnel` role state and the new `JoinStage::k_pick_role`; `ui::pickRole`, `ui::syncModeRoles` and the role resets in the existing funnel functions; `ui::FunnelPanels::role_step` and the team-panel height for a role mode; the shell's `PickRole` command, `PanelActions::pick_role`, the team request's role; the role buttons drawn in the team panel's rectangle; `beginFunnelFrame` syncing whether the mode has roles.
- Out: the three session threads forwarding the role (PLAN-role-scoreboard); keyboard shortcuts for the role buttons (mouse only; the F keys keep picking teams, KEYS.md unchanged); showing the current role on the collapsed panel; role tutorials (progression.csv, later); bots.

## Current state

- `src/unbound/ui/join_flow.hpp`: `JoinStage {k_pick_team, k_pick_loadout, k_pick_spawn, k_playing, k_watching}`, `JoinFunnel {team_count, team, loadout_confirmed, has_body, watching, auto_pending}`, `joinStage`, `canRequestSpawn` (stage k_pick_spawn or k_playing), `pickTeam`, `requestAutoTeam`, `adoptServerTeam`, `adoptForcedTeam`, `resetFunnelForMode(funnel, team_count)`, `pickWatch`, `confirmLoadout`, `syncTeamCount`. Target `//src/unbound/ui:join_flow`, 34 dependents.
- `src/unbound/ui/funnel_panels.hpp:58-94`: `FunnelPanelInputs {funnel, team_panel_open, team_choice}`, `FunnelPanels {team, loadout, spawn, map_active, scoreboard_over_lower}`, `funnelPanels` ("team owed" = team_choice and (no team, watching, auto_pending or team_panel_open)), `owedPanel`. `funnelColumnLayout(frame, team_count)` `:315`: team.h = 2*8 + rows*36 + rows*4 + 28 with rows = max(team_count, 1); for CTF's 2 teams 124 px, inner height 108 px. Target 22 dependents.
- `src/unbound/shell/funnel.cpp:30-49`: the shell's `pickTeam` (own settled team only clears `team_panel_open`, no request; an accepted other pick issues `TeamRequest{0, team, false}`), `requestAutoTeam` (`TeamRequest{..., auto_pick = true}`); `beginFunnelFrame` `:84-104` (mode change -> `resetFunnelForMode`; `syncTeamCount`; a tutorial session takes the server's team every frame).
- `src/unbound/shell/session_datums.hpp:103` `struct TeamRequest {request_id, team_id, spectate, auto_pick}` (target `//src/unbound/shell:session_datums`, 92 dependents). `shell/requests.hpp` issues it into `ShellRequests::team`, a latest-wins channel per frame.
- `src/unbound/shell/routing.hpp:161-167` `PickTeam`, `AutoTeam`, `Spectate`; `ShellCommand` variant `:221`. `shell/frame_inputs.hpp:128` `PanelActions {pick_team, auto_team, spectate, open_team_panel, hovered_team, ...}`; `applyFunnelPanelActions` (`shell/funnel.hpp:148-155`) maps them to commands, dropping team commands in a tutorial session.
- `src/unbound/app/shell_panels.cpp:267-308` `drawTeamPanelBody` (team buttons 36 px full width; AUTO and SPECTATE half width 28 px), `:426-431` `drawFunnelColumn`; `app/shell_panels.hpp:89-120` `FunnelColumnView`, `FunnelColumnActions`. `app/main.cpp:1672-1721` builds the layout, view and actions (`next_panel_actions.pick_team = team`).
- `render/session_types.hpp:86` `MatchViewState::mode` with `mode_announced`.
- Edges used: ui -> game, shell -> game, app -> * (all in `scripts/dependency_rules.txt`).

## Design

Modules: ui, shell, app. No new package edge; `//src/unbound/ui:join_flow`, `//src/unbound/ui:funnel_panels`, `//src/unbound/shell:session_datums` and the shell/app targets that name `PlayerRole` add `//unbound/game:player_role` to their deps.

- **Funnel state** (`ui::JoinFunnel`): `roles` (the announced mode has roles and the session is no tutorial) and `role` (unset until picked for the current team). `joinStage` puts `k_pick_role` after `k_pick_team`: with a team, `roles` and no `role`, the stage is k_pick_role, so `canRequestSpawn` is false until the pick (AUTO/FLEX is one click).
- **When the role is forgotten** (mirrors the server's "until team change" rule, PLAN-role-pick-server): every accepted `pickTeam` (also the same team while watching or auto-pending), `adoptForcedTeam` onto another team or to spectators, `pickWatch`, `resetFunnelForMode`, `syncTeamCount` dropping the team, and `syncModeRoles(false)`. The shell's own-settled-team PickTeam (the reopened panel clicked on the current team) in a role mode clears the role too, so the role step follows ("reopening SELECT TEAM re-picks it", the developer's decision); it sends no request, and the server keeps the old role until the new pick arrives.
- **Requests**: `shell::TeamRequest::role` (default k_flex). A team pick and an auto pick send k_flex; `PickRole` sends `TeamRequest{team = *funnel.team, role}`. Each request carries the full team and role, so the latest-wins channel never loses a pick.
- **Panel**: role owed -> the team panel is k_active with `role_step` set; loadout and spawn k_locked, map inactive, `scoreboard_over_lower` true (exactly as while the team is owed). The role body fills the team panel's inner 108 px: row 1 CAPPER | OFFENSE, row 2 DEFENSE | ON FLAG (half width each, 36 px), row 3 AUTO/FLEX (full width, 28 px): 36 + 4 + 36 + 4 + 28 = 108. Labels are `playerRoleLabel`. No button glows (no role is set while the step shows). `funnelColumnLayout` takes `bool roles`: rows = max(team_count, roles ? 2 : 1), so a 1-team role mode still fits the role body; 2..4 teams are unchanged.
- **Sync**: `beginFunnelFrame`, after `syncTeamCount`: `ui::syncModeRoles(&join_funnel, view.match.mode_announced && modeHasRoles(view.match.mode) && !session.tutorial_active)`. The tutorial never owes a role (its director owns the team).

### Public API sketch

```cpp
// src/unbound/ui/join_flow.hpp

enum class JoinStage : std::uint8_t {
    k_pick_team,
    k_pick_role,     ///< team accepted in a mode with roles, no role picked for it yet
    k_pick_loadout,
    k_pick_spawn,
    k_playing,
    k_watching,
};

struct JoinFunnel {
    ...existing fields...
    /// \brief The announced mode has roles and the session is no tutorial (syncModeRoles).
    bool roles = false;
    /// \brief The role picked for the current team; unset until one is (and after every reset
    ///   listed at pickRole).
    std::optional<PlayerRole> role;
};

/// joinStage \brief (changed): k_watching when watching; k_playing when has_body; k_pick_team
///   without a team; k_pick_role when roles and no role; k_pick_loadout without
///   loadout_confirmed; else k_pick_spawn. Pure.

/// \brief Applies a role pick for the funnel's current team.
/// \detail Accepted (true) when funnel->roles, a team is picked, not watching and not
///   auto_pending: sets funnel->role. Otherwise returns false and changes nothing. The role is
///   unset again by: an accepted pickTeam (any team, the current one included), adoptForcedTeam
///   onto another team or to k_spectator_team, pickWatch, resetFunnelForMode, syncTeamCount when
///   it drops the team, and syncModeRoles(funnel, false).
/// \pre role < k_player_role_count.
[[nodiscard]] bool pickRole(JoinFunnel* funnel, PlayerRole role);

/// \brief Sets funnel->roles = `roles`; when `roles` is false the role is unset too. Pure state
///   update; returns nothing.
void syncModeRoles(JoinFunnel* funnel, bool roles);
```

`pickTeam`, `adoptForcedTeam`, `pickWatch`, `resetFunnelForMode`, `syncTeamCount` Doxygen each gain the role clause above (`adoptServerTeam` goes through `pickTeam`).

```cpp
// src/unbound/ui/funnel_panels.hpp

struct FunnelPanels {
    ...existing fields...
    bool role_step = false;  ///< the active team panel shows the role buttons, not the team ones
};

/// funnelPanels \detail (changed): "Team owed" as before -> as before (role_step false).
///   Otherwise "role owed" is: team_choice, funnel.roles, a team picked and no funnel.role ->
///   team k_active, role_step true, loadout and spawn k_locked, map_active false,
///   scoreboard_over_lower true. Otherwise as before. has_body does not change the result. Pure.

/// funnelColumnLayout(ColumnFrame const& frame, std::uint8_t team_count, bool roles)
///   \detail (changed): rows = max(team_count, roles ? 2 : 1); everything else as before.
```

```cpp
// src/unbound/shell/session_datums.hpp, struct TeamRequest
    /// \brief The role picked with the team (k_flex when none yet); ignored with spectate.
    PlayerRole role = PlayerRole::k_flex;

// src/unbound/shell/routing.hpp
/// \brief A role button of the funnel panel: pick `role` for the current team.
struct PickRole {
    PlayerRole role = PlayerRole::k_flex;
};
// ShellCommand gains PickRole.

// src/unbound/shell/frame_inputs.hpp, struct PanelActions
    std::optional<PlayerRole> pick_role;  ///< a role button of the funnel panel
```

`applyFunnelCommand` Doxygen (shell/funnel.hpp) changes:
- "PickTeam: the funnel's own team, not watching and no auto_pending -> team_panel_open clears and, when join_funnel.roles, join_funnel.role is unset; no TeamRequest. Otherwise ui::pickTeam; an accepted pick issues TeamRequest{team, role k_flex} ..."
- "AutoTeam: ... a TeamRequest with auto_pick and role k_flex ..."
- "PickRole: ui::pickRole; an accepted pick issues TeamRequest{*join_funnel.team, role}. A refused one changes nothing."

`applyFunnelPanelActions` Doxygen: "pick_role acts as PickRole, dropped in a tutorial session like the team actions." `beginFunnelFrame` Doxygen gains the `syncModeRoles` sentence above.

```cpp
// src/unbound/app/shell_panels.hpp, struct FunnelColumnActions
    std::function<void(PlayerRole role)> request_role;
// drawFunnelColumn \detail gains: "While panels.role_step the active team panel shows the role
//   buttons instead: CAPPER and OFFENSE, then DEFENSE and ON FLAG, at half width and the team
//   button height, then AUTO/FLEX at full width and the AUTO button height (playerRoleLabel),
//   none glowing; a click calls request_role."
```

### Blast radius

- `//src/unbound/shell:session_datums`: 92 dependents (one appended field with a default). `//src/unbound/ui:join_flow`: 34. `//src/unbound/ui:funnel_panels`: 22. `//src/unbound/shell:funnel`: 13. `shell:requests`: 22 (not changed; listed because it includes the datums).
- No header the whole tree includes. The datums field is step 1 on its own.
- Size: 12 files (`join_flow.hpp`, `funnel_panels.hpp`, `session_datums.hpp`, `routing.hpp`, `frame_inputs.hpp`, `funnel.hpp/.cpp`, `shell_panels.hpp/.cpp`, `main.cpp`, BUILD files of ui and shell); modules ui, shell, app; about 70 coder turns.

### Derived data

None: no wire, snapshot, map or kernel change (the wire field is PLAN-role-pick-server's).

## Acceptance criteria

1. In a funnel with `roles`, a picked team and no role, `joinStage` is k_pick_role and `canRequestSpawn` is false; after `pickRole` it is k_pick_loadout (or k_pick_spawn with a confirmed loadout).
2. `pickRole` is refused without `roles`, without a team, while watching and while auto-pending.
3. The role is unset after each reset listed in `pickRole`'s Doxygen; it survives a death, a map change (`followSessionMap`), `confirmLoadout` and a `syncTeamCount` that keeps the team.
4. `funnelPanels` gives the role-step state when the role is owed, the team-owed state when the team is owed (also with `roles`), and today's states otherwise; a tutorial session (`team_choice` false) never shows the role step.
5. `funnelColumnLayout(frame, n, roles)` keeps today's rects for `roles` false and for n >= 2; for n = 1 with roles the team panel is as tall as for n = 2.
6. PickRole issues `TeamRequest{team, role}`; PickTeam and AutoTeam issue role k_flex; the reopened panel's click on the own team in a role mode unsets the role without a request.
7. `beginFunnelFrame` sets `roles` true only for an announced CTF mode outside a tutorial.
8. In CTF the team panel shows the five role buttons in its own rectangle at 1280x720 and 1920x1080 (playtest P-FUNNEL-18; the rectangle is the unchanged team panel rect for 2 teams).
9. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

- `joinStage`: each stage reachable, with the role step only when `roles` is true; watching and has_body still win over the role step.
- `pickRole`: accept (each role) and the four refuse classes; precondition violation (out-of-range role): undefined, do not test.
- Role resets: one case per listed reset; survivals: death (has_body toggling), `confirmLoadout`, `syncTeamCount` keeping the team, `syncModeRoles(true)` when already true.
- `adoptServerTeam` after an auto request: role unset, stage k_pick_role in a role mode.
- `funnelPanels`: team owed + roles (team state, role_step false); role owed (role-step state); role picked (today's states); `team_choice` false with roles (no role step).
- `funnelColumnLayout`: roles false unchanged for 0..4 teams; roles true equal for 2..4; 1 team with roles equals 2 teams' team rect height.
- Shell (`applyFunnelCommand` / `applyFunnelPanelActions` with a FrameInputs fixture as the existing funnel tests do): PickRole issues the request with the funnel's team and the role; PickRole refused before a team: no request; PickTeam other team: role k_flex in the request and role unset; PickTeam own team in a role mode: no request, role unset, `team_panel_open` false; pick_role dropped in a tutorial session; `beginFunnelFrame` with an announced CTF view sets roles, with a TDM view clears it.
- Smoke: a `ShellState` stepped through `stepShell` with a CTF session view: pick team 1 (panel action), the panels show role_step, pick k_defense (panel action), the frame's `ShellRequests::team` carries team 1 and k_defense, and the funnel reaches k_pick_loadout.
- Do not test: pixel positions inside the panel (ImGui drawing), button colours.

## Playtest steps

- P-FUNNEL-18 Role picker (`./play --host`, server preset with mode CTF, `bots 0`, 3D, 1280x720, then 1920x1080): on the spawn screen pick a team. Correct: the SELECT TEAM panel shows CAPPER, OFFENSE / DEFENSE, ON FLAG / AUTO/FLEX in the same rectangle, loadout and spawn are locked and the compact scoreboard covers them; a role click unlocks the loadout panel; reopening SELECT TEAM and clicking the same team shows the role buttons again; F2 (the other team) shows them again too. In TDM no role buttons appear. Wrong: buttons clipped or spilling below the panel, spawning possible before a role is picked, the role step in TDM or in the tutorial. (The server-side role and the scoreboard tag are checked in P-HUD-46 after PLAN-role-scoreboard.)

## Sequencing

1. `shell::TeamRequest::role` (+ BUILD dep). Builds (92 dependents).
2. `ui/join_flow.hpp`: `roles`, `role`, `k_pick_role`, `pickRole`, `syncModeRoles`, the resets. Builds.
3. `ui/funnel_panels.hpp`: `role_step`, `funnelColumnLayout(…, roles)`; the one caller (`app/main.cpp:1672`) passes `funnel.join_funnel.roles`. Builds.
4. Shell: `PickRole`, `PanelActions::pick_role`, `applyFunnelCommand`/`applyFunnelPanelActions`, `beginFunnelFrame` sync, the PickTeam/AutoTeam requests' role. Builds.
5. App: `FunnelColumnActions::request_role`, the role body in `drawTeamPanelBody`'s place while `role_step`, `main.cpp` wiring `next_panel_actions.pick_role`. Builds.

Cannot run in parallel with PLAN-role-scoreboard (it builds on the `TeamRequest::role` field). Runs in parallel with PLAN-map-callouts and PLAN-spot-callout-chat (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (108 px inner height = 36 + 4 + 36 + 4 + 28).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (panel geometry is closed-form).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (three modules, accepted by the developer for this series).
- [x] Simulation invariants in GUIDELINES.md hold (nothing in the sim changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
