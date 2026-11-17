# PLAN-role-scoreboard: the picked role reaches the server and shows on the scoreboard

Status: ready
Pair: normal
Backlog source: docs/backlog/spotting-and-roles.md ("role is shown on score board (we may need to extend the width at this point, don't if we do not have to)"; "if a role is chosen, that is known on server")
Concept sources: guidance/unbound - gameplay.csv row "role dependent,in objective-based game modes scores might differ per role per task".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: plan 5 of the spotting-and-roles series. Needs PLAN-role-pick-server (`setAgentRole`, `requestLocalRole`, `TeamRequestData::role`, `ScoreEntryData::role`) and PLAN-role-pick-funnel (`shell::TeamRequest::role`) merged. After it, a role picked in the funnel is the server's role in local play, on a listen host and on a joining client, and every scoreboard tags each player with it.

## Goal

Close the loop of the role pick: the three session threads hand the funnel's role to the server, and the Tab scoreboard and the spawn screen's compact scoreboard show each player's role as a three-letter tag in front of the name ("DEF  Benjamin") in CTF, without a new column, so no board gets wider than its names make it (the backlog: "don't [extend the width] if we do not have to").

## Scope

- In: local, host and client session threads forward `TeamRequest::role`; `PlayerScore::role` filled from `ScoreEntryData` (client) and from `GameServer::agentRole` (local play); `ScoreRow::role` set by `scoreRowsFrom` in a mode with roles; the player cell text `ui::scoreboardPlayerText` drawn by both boards.
- Out: a separate role column; role colours (guidance/unbound - hud.csv "colors" row, a follow-up); the match summary (already shows the role column in CTF, fed by PLAN-role-pick-server); scoring.

## Current state

- Team requests reach the server in three places: `src/unbound/session/local_session.cpp:433-447` (`server.assignSpectator` / `assignAutoTeam` / `assignTeam`, or a forfeit), `src/unbound/session/host_session.cpp:285-294` (`host.requestLocalSpectate` / `requestLocalAutoTeam` / `requestLocalTeam`), `src/unbound/session/client_session.cpp:1041-1051` (fills `TeamRequestData{kind, team_id}` and sends it reliably).
- Score rows: `src/unbound/render/session_types.hpp:28` `PlayerScore` (positional initialisers in `session/local_session.cpp:112` `scoresFromServer` and `session/session_feed.cpp:229` `toPlayerScore`; trailing members default so positional initialisers keep compiling); `src/unbound/render/view_state.hpp:420` `ScoreRow`. Both headers are in `//src/unbound/render:api` (194 dependents).
- `src/unbound/ui/session_derivations.hpp:68` `scoreRowsFrom(stats, roster, others, bot_suit_memory, shootout_lines)`; its only production caller is `src/unbound/shell/frame_assembly.cpp:502` (it has `view.match`).
- Drawing: `src/unbound/render/hud_common.cpp:282` `drawScoreboardBody` (shared by `drawScoreboard` and the funnel's `drawScoreboardIn`) draws the player cell with `ImGui::TextUnformatted(s.name.c_str())` (`:364`). The Tab board auto-resizes (`:414-416`); the compact board stretches the player column and keeps it at least `k_compact_name_min_px` 120 px (`:172`, `:244-250`).
- `ui/scoreboard_layout.hpp`: pure scoreboard layout (header-only target, 35 dependents).

## Design

Modules: session, render, ui, shell (the developer accepted 3-4 modules per plan for this series; the shell and session edits are a few lines each).

- **Forwarding**: local play: after the `assignAutoTeam`/`assignTeam` branch (not after a spectate or forfeit), `(void)server.setAgentRole(k_ego_agent_id, team_request->role)`; listen host: after `requestLocalAutoTeam`/`requestLocalTeam`, `(void)host.requestLocalRole(team_request->role)`; client: `data.role = team_request->role` (any kind; the host ignores it with k_spectate). The server's rules decide (a refusal outside role modes is silent).
- **Rows**: `PlayerScore::role` (trailing, default k_flex): `toPlayerScore` copies `entry.role`; `scoresFromServer` sets `server.agentRole(id).value_or(PlayerRole::k_flex)`; `tutorScoreRow` keeps the default. `ScoreRow::role` is `std::optional<PlayerRole>`: `scoreRowsFrom` gains a trailing `ModeKind mode` and sets it to the row's `PlayerScore::role` when `modeHasRoles(mode)`, else nullopt; `frame_assembly.cpp` passes `view.match.mode`.
- **Text**: `ui::scoreboardPlayerText(row)`: `playerRoleAbbreviation(*row.role) + "  " + row.name` with a role, `row.name` without. `drawScoreboardBody` draws it in the player cell. No column is added; the Tab board's name column grows by the tag only in CTF; the compact board's column widths keep their current rule.

### Public API sketch

```cpp
// src/unbound/render/session_types.hpp, struct PlayerScore (trailing)
    /// \brief The server's role for this row (GameServer::agentRole, k_flex for none; ridden by
    ///   ScoreEntryData::role on a networked client). Read only in a mode with roles.
    PlayerRole role = PlayerRole::k_flex;

// src/unbound/render/view_state.hpp, struct ScoreRow
    /// \brief The row's role in a mode with roles (modeHasRoles), nullopt in every other mode;
    ///   set by ui::scoreRowsFrom.
    std::optional<PlayerRole> role;
```

```cpp
// src/unbound/ui/session_derivations.hpp

/// scoreRowsFrom(stats, roster, others, bot_suit_memory, shootout_lines, ModeKind mode)
///   \detail gains: "`ScoreRow::role` is the row's PlayerScore::role when modeHasRoles(mode),
///   else nullopt."
```

```cpp
// src/unbound/ui/scoreboard_layout.hpp

/// \brief The player cell's text of `row`: playerRoleAbbreviation(*row.role) followed by two
///   spaces and row.name when row.role is set ("DEF  Benjamin"), row.name alone otherwise
///   (also when the name is empty: the tag and the two spaces alone). Pure.
[[nodiscard]] std::string scoreboardPlayerText(ScoreRow const& row);
```

`render/hud_common.hpp` `drawScoreboard` / `drawScoreboardIn` Doxygen gains: "The player column shows ui::scoreboardPlayerText of each row."

### Blast radius

- `//src/unbound/render:api` (`session_types.hpp`, `view_state.hpp`): 194 dependents; two appended fields with defaults, in step 1 alone.
- `//src/unbound/ui:scoreboard_layout`: 35; `//src/unbound/ui:session_derivations`: 15; session thread mains: leaf binaries' libraries.
- Size: 12 files (`session_types.hpp`, `view_state.hpp`, `hud_common.hpp/.cpp`, `scoreboard_layout.hpp`, `session_derivations.hpp/.cpp`, `frame_assembly.cpp`, `session_feed.cpp`, `local_session.cpp`, `host_session.cpp`, `client_session.cpp`) plus BUILD deps on `//unbound/game:player_role` where a file names `PlayerRole` directly (`render -> game`, `ui -> game`, `session -> game` are allowed edges); about 60 coder turns.

### Derived data

None (no wire, snapshot or map change in this plan).

## Acceptance criteria

1. In local play, on a listen host and on a joining client in CTF, a role picked in the funnel becomes `GameServer::agentRole` of the picker (local and host: the ego; client: its agent id), and a team pick or auto pick sets k_flex.
2. `toPlayerScore` carries `ScoreEntryData::role`; `scoresFromServer` carries `agentRole(id).value_or(k_flex)`.
3. `scoreRowsFrom` sets `ScoreRow::role` only when `modeHasRoles(mode)`.
4. `scoreboardPlayerText` returns the tag, two spaces and the name with a role and the name alone without.
5. Both scoreboards draw `scoreboardPlayerText` in the player column; no column is added (`k_scoreboard_columns` unchanged).
6. In CTF the Tab board and the compact board show each row's tag at 1280x720 and 1920x1080 without clipping the tag (P-HUD-46).
7. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

- `scoreboardPlayerText`: each role's tag with a name; no role; a role with an empty name.
- `scoreRowsFrom`: CTF copies each row's role (one row per role); TDM and roam leave nullopt; other fields unchanged by the new parameter.
- `toPlayerScore`: role copied (each role once).
- Session forwarding: `executeLocalCommand`-style tests are not available for the thread mains; cover it through the smoke below.
- Smoke: a CTF `GameHost` with a loopback joiner that makes the calls the client thread makes: `encodeTeamRequest(TeamRequestData{k_join_team, 1, k_capper})` from a loopback joiner into the host, a spawn, ticks, then `toPlayerScore` of the decoded `k_stats` row and `scoreRowsFrom(..., ModeKind::k_ctf)` give a row whose `scoreboardPlayerText` starts with "CAP". (The thread mains' three forwarding lines are checked by P-HUD-46.)
- Do not test: column widths, ImGui drawing.

## Playtest steps

- P-HUD-46 Role on the scoreboard (`./play --host`, CTF preset, `bots 2`, a second client `./play --connect 127.0.0.1` on the other team, 3D, 1280x720 then 1920x1080): host picks DEFENSE, the client picks CAPPER. Correct: Tab on both shows "DEF  <host name>" and "CAP  <client name>", the bots "FLX  bot_..."; the spawn screen's compact board shows the same tags; after a map change (`/force map <another ctf map>`) the tags stay; after the client switches team (F1/F2) its tag reads FLX until it picks again. In TDM no tags. Repeat the host part in local play (`./play`, CTF). Wrong: no tags, a tag cut off, tags in TDM, the client's tag never leaving FLX. Over-corrected: the board noticeably wider in TDM.

## Sequencing

1. `PlayerScore::role`, `ScoreRow::role` (+ render BUILD dep). Builds (194 dependents).
2. `scoreboardPlayerText`; `scoreRowsFrom(..., mode)` and its caller in `frame_assembly.cpp`; `drawScoreboardBody` draws the text. Builds.
3. Session: `toPlayerScore`, `scoresFromServer`, and the three forwarding sites. Builds.

Cannot run in parallel with PLAN-role-pick-funnel (needs its field). PLAN-spot-callout-chat also edits `local_session.cpp` (a different block): run the two one after the other.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (four modules with glue-size edits, accepted by the developer).
- [x] Simulation invariants in GUIDELINES.md hold (nothing in the sim changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
