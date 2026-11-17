# PLAN-role-pick-server: the server knows each player's chosen CTF role

Status: ready
Pair: normal
Backlog source: docs/backlog/spotting-and-roles.md ("if a role is chosen, that is known on server, scoring is used regarding role (today everybody is flex and it is later decided what they are, not anymore! ...)"; "role is shown on score board")
Concept sources: guidance/unbound - gameplay.csv rows "general,scoring in game should teach score-affine players to fullfill their respective role rather than only reflect k/d ratio" and "role dependent,in objective-based game modes scores might differ per role per task".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: plan 3 of the spotting-and-roles series. Needs PLAN-player-role-type merged (`unbound/game/player_role.hpp`). PLAN-role-pick-funnel (the picker and the session paths that send the role), PLAN-role-scoreboard (the Tab column), PLAN-spot-callout-chat and PLAN-role-scoring read what this plan stores.

## Goal

Today the CTF summary guesses a role from stats after the map (`roleOf`). The developer wants the role the player chose to be known on the server and used everywhere instead. This plan adds the server's per-player role record, carries it on the team request and on the scoreboard stats, makes the summary show the chosen role, and deletes the guess.

## Scope

- In: `GameServer::setAgentRole` / `agentRole` with their keep/reset rules; `TeamRequestData::role` on the wire and `GameHost`'s joiner handling (with id and pending); `GameHost::requestLocalRole`; `ScoreEntryData::role` on the wire, filled by `GameHost::scores()`; `RowIdentity::role` feeding `SummaryRow::role`; `roleOf` deleted.
- Out: the funnel picker, `shell::TeamRequest::role` and the three session thread paths (PLAN-role-pick-funnel); `PlayerScore`/`ScoreRow` role and the Tab column, local play's score rows (PLAN-role-scoreboard); scoring by role (PLAN-role-scoring); bots choosing roles (they stay k_flex).

## Current state

- `src/unbound/server/game_server.hpp:433` `assignTeam` (changing a team removes the body; first assignment destroys nothing), `:440` `assignSpectator`, `:446` `teamOf`, `:116` `removeAgent`, `:92` `resetWorld` (keeps the team of every id without a body in the new world, and ends by calling `setModeRules(modeRules())`, `game_server.hpp:70-90`), `setModeRules` (`game_server.cpp:1066`: clears match events, the stats tracker, event origins).
- `GameServer::matchSummaries` (`game_server.hpp:774-790`; `game_server.cpp:1042-1047`) builds `RowIdentity{name, teamOf(id), isPresent(id)}` per id and calls `buildSummaryRows`.
- `src/unbound/rules/match_stats.hpp` `RowIdentity` {name, team_id, present}; `buildSummaryRows` sets `role = roleOf(stats)` (`rules/match_stats.cpp:521`). `src/unbound/rules/awards.hpp:19` `roleOf`; its tests `src/unbound/rules/awards_test.cc:38-65` (`RoleOfTest`, four cases).
- `src/unbound/net/messages.hpp:290` `TeamRequestData {kind, team_id}`; codec `messages.cpp:1150-1170` (payload: kind byte, team byte; "truncated team request" under 3 bytes; "bad team request kind"; "bad team id" past k_max_teams).
- `messages.hpp:146` `ScoreEntryData`; `encodeStats`/`decodeStats` `messages.cpp:451-500`: per row the i64 fields, `team_id` u8, `present` u8 (0/1, "net message: stats: bad present flag"), name.
- `src/unbound/server/game_host.cpp:1105-1145` handles `k_team_request`: k_auto_team (id-less: `chooseAutoTeam` into `pending_team` and `k_team_assigned`; with id: `assignAutoTeam`), id-less join/spectate into `Joiner::pending_team` (`game_host.hpp:757`), with id: forfeit/assignSpectator/assignTeam. `game_host.cpp:1042` applies `pending_team` when `addAgent` mints the id. `resetTeamsForNewMode` (`game_host.cpp:616`) moves every joiner and the playing ego to spectators. `requestLocalTeam` `game_host.hpp:320`, `requestLocalAutoTeam` `:375`. `scores()` `game_host.hpp:648-672`.
- Package edges used: server -> game, server -> rules, net -> game, rules -> game (all in `scripts/dependency_rules.txt`).

## Design

Modules: server, net, rules. No new package edge. Each of `//src/unbound/server:game_server`, `//src/unbound/server:game_host`, `//src/unbound/net:messages`, `//src/unbound/rules:match_stats` that includes `unbound/game/player_role.hpp` directly lists `//unbound/game:player_role` in its deps.

- **Role record** (`GameServer`, private `std::map<std::uint64_t, PlayerRole> m_roles`): a pick is stored only while the mode has roles and the agent is on a numbered team; it is erased (reads as k_flex) whenever `teamOf(id)` changes value by any path, on `removeAgent`, and wholesale on a `setModeRules` whose `rules.kind` differs from the kind before the call. `resetWorld` keeps it (its own `setModeRules(modeRules())` keeps the kind), so a role lasts across map changes, as the developer decided. A `/mode` switch moves every human to spectators through `GameHost::resetTeamsForNewMode` anyway (a team change). The decision "until team change" is the developer's.
- **Wire, team request**: `TeamRequestData::role` (u8 after `team_id`). Every team request carries the funnel's current role (PLAN-role-pick-funnel sends the full team + role each time, so a latest-wins channel never loses a pick). The host applies the team part first, then the role.
- **Wire, stats**: `ScoreEntryData::role` (u8 after `team_id`, before `present`) = `agentRole(id).value_or(k_flex)`.
- **Summary**: `RowIdentity::role`; `matchSummaries` fills it from `agentRole`; `buildSummaryRows` copies it. `roleOf` and its four tests are deleted (the backlog: "not anymore").

### Public API sketch

```cpp
// src/unbound/server/game_server.hpp

/// \brief Records `role` as the role `agent_id` chose.
/// \detail Accepted (true) when modeHasRoles(modeRules().kind) and teamOf(agent_id) is in
///   [1, modeRules().team_count]; otherwise false and nothing changes (a mode without roles, a
///   spectator, a team-0 or unknown agent). The record survives death, respawn and resetWorld,
///   like the team. It is erased, so agentRole reads k_flex again, whenever teamOf(agent_id)
///   changes value by any path (assignTeam or assignAutoTeam onto another team,
///   assignSpectator); assignTeam onto the team it already has keeps it. removeAgent erases it;
///   a setModeRules whose rules.kind differs from the kind before the call erases every record
///   (resetWorld's own setModeRules call keeps the kind, so a map change keeps the records).
/// \pre Between ticks.
[[nodiscard]] bool setAgentRole(std::uint64_t agent_id, PlayerRole role);

/// \brief The role `agent_id` plays: std::nullopt when !modeHasRoles(modeRules().kind); else its
///   recorded role, or k_flex without a record (no pick yet, a bot, an unknown id).
[[nodiscard]] std::optional<PlayerRole> agentRole(std::uint64_t agent_id) const;
```

`matchSummaries`' Doxygen: "... each id's nameOf (truncated ...), teamOf, isPresent and agentRole(id).value_or(PlayerRole::k_flex) ...".

```cpp
// src/unbound/server/game_host.hpp

/// \brief The host's own role pick: GameServer::setAgentRole(k_ego_agent_id, role); returns its
///   result.
/// \pre Between ticks.
[[nodiscard]] bool requestLocalRole(PlayerRole role);
```

`GameHost` class Doxygen, the team-request paragraph gains: "A k_team_request's `role` is applied after its team part: for a joiner with an id, after a k_join_team or k_auto_team request, GameServer::setAgentRole(id, role) (a refusal is silent); a k_spectate request ignores it. A joiner without an id keeps the role beside its pending team (k_spectate resets it to k_flex), and when addAgent mints its id, setAgentRole(id, pending role) runs right after the pending team's assignTeam." `scores()`' Doxygen gains: "Each row's `role` is GameServer::agentRole(id).value_or(PlayerRole::k_flex)." `Joiner` gains `PlayerRole pending_role = PlayerRole::k_flex;`.

```cpp
// src/unbound/net/messages.hpp

struct TeamRequestData {
    TeamRequestKind kind = TeamRequestKind::k_join_team;
    std::uint8_t team_id = 0;
    /// \brief The role chosen with the team (k_flex when none was chosen); the server applies it
    ///   after the team (GameServer::setAgentRole), ignores it for k_spectate.
    PlayerRole role = PlayerRole::k_flex;
};
/// encodeTeamRequest \detail: payload kind byte, team byte, role byte. Decode rejects an unknown
///   kind byte ("net message: bad team request kind"), a team outside [0, k_max_teams] ("net
///   message: bad team id"), a role byte >= k_player_role_count ("net message: bad team request
///   role"), and a payload under 3 bytes ("net message: truncated team request").

struct ScoreEntryData {
    ...
    std::uint8_t team_id = 0;
    /// \brief GameServer::agentRole(agent_id).value_or(PlayerRole::k_flex): the role the
    ///   scoreboard shows in a mode with roles.
    PlayerRole role = PlayerRole::k_flex;
    ...
};
/// encodeStats \detail: each row is its numeric fields, then `role` (u8), then `present` (u8, 0
///   or 1), then `name`. decodeStats throws on a role byte >= k_player_role_count ("net message:
///   stats: bad role") besides its existing cases.
```

```cpp
// src/unbound/rules/match_stats.hpp

/// \brief Who a summary row is: name, team, presence and role (GameServer::nameOf, teamOf,
///   isPresent, agentRole with k_flex for none).
struct RowIdentity {
    std::string name;
    std::uint8_t team_id = 0;
    bool present = true;
    PlayerRole role = PlayerRole::k_flex;
};

/// buildSummaryRows \brief: ... `base` and `stats` from the table (default when only one
///   exists), name, team, presence and role from `identities` (an id missing there reads as
///   RowIdentity{}, so role k_flex); ... (the roleOf clause is removed)
```

`src/unbound/rules/awards.hpp`: `roleOf` removed; the file comment becomes "Awards read from summary rows."

### Blast radius

- `//src/unbound/server:game_server`: 82 dependents. `//src/unbound/server:game_host`: 46. `//src/unbound/net:messages`: 143. `//src/unbound/rules:match_stats`: 84. `//src/unbound/rules:awards`: 86.
- No header the whole tree includes; `unbound/state/match_stats.hpp` is not touched (PLAN-player-role-type did that).
- Size: 13 files (`game_server.hpp/.cpp`, `game_host.hpp/.cpp`, `messages.hpp/.cpp`, `rules/match_stats.hpp/.cpp`, `awards.hpp/.cpp`, `awards_test.cc` (delete `RoleOfTest`), BUILD files of server, net, rules); three modules; about 70 coder turns.

### Derived data

- Wire: `k_team_request` grows one byte, `k_stats` rows one byte each. No protocol version exists (`docs/STATUS.md:24`); old and new builds do not interoperate (dev).
- Replays record `k_stats` and `k_match_summary` verbatim (`replay/stream_memory.hpp:19`): recordings made before this change no longer decode their stats; message changes do not bump `k_replay_format_version` (dev recordings are disposable). Out of scope.
- Snapshot version, kernel hash, maps: none.
- MAP.md's `awards.hpp (:awards: roleOf, pickAwards)` goes stale: the orchestrator updates it.

## Acceptance criteria

1. In CTF (team_count 2) `setAgentRole` accepts a team-1 or team-2 agent and `agentRole` returns the role; it refuses a spectator, an unknown id, and any agent in every mode where `modeHasRoles` is false (`agentRole` is nullopt there).
2. `agentRole` reads k_flex after: a team change by `assignTeam`, an `assignAutoTeam` that changes the team, `assignSpectator`, `removeAgent`, `setModeRules` to another mode kind; it keeps the role through `assignTeam` to the same team, a death and respawn, and `resetWorld`.
3. A joiner's `k_team_request{k_join_team, t, r}` with an id leaves `agentRole(id) == r` (CTF); without an id the role takes effect when its first spawn mints the id; `k_spectate` ignores the role; `k_auto_team` applies it after the auto pick.
4. `requestLocalRole` sets the ego's role through the same rule.
5. `encodeTeamRequest`/`decodeTeamRequest` and `encodeStats`/`decodeStats` round-trip every role and reject the listed bad bytes and the 2-byte team-request payload.
6. Every `GameHost::scores()` row carries `agentRole(id).value_or(k_flex)`.
7. A CTF map summary's rows carry each player's chosen role (k_flex for bots and players who picked none); `roleOf` exists nowhere (`grep -rn roleOf src` is empty).
8. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

- `setAgentRole` / `agentRole` (GameServer with a CTF map fixture, two teams):
  - accept classes: agent on team 1, agent on team 2, each of the five roles.
  - refuse classes: spectator, team 0 in a teamless mode, unknown id, a numbered team in TDM (team mode without roles); `agentRole` is nullopt in TDM and FFA.
  - default: k_flex for an agent that never picked, for a bot.
  - keep: assignTeam to the same team, death and respawn, resetWorld.
  - reset: assignTeam to the other team, assignAutoTeam onto the other team, assignSpectator, removeAgent, setModeRules to TDM.
  - keep across modes rules: setModeRules with the same CTF rules, resetWorld onto another CTF map.
- `GameHost` (loopback joiner, as the existing GameHost tests do): join with id + role; id-less join then first spawn; k_spectate with a role leaves k_flex; k_auto_team with a role; `requestLocalRole`; `scores()` rows' roles.
- Codecs: round trip per role; bad role byte (`k_player_role_count`) rejected with the listed message; team request of 2 payload bytes truncated.
- `buildSummaryRows`: role copied from the identity; an id missing in `identities` reads k_flex.
- Smoke: a CTF `GameHost` with a loopback joiner that sends `k_team_request{k_join_team, 1, k_defense}`, spawns, ticks; the next decoded `k_stats` row of its id carries k_defense; the host ego's `requestLocalRole(k_capper)` shows in its own row.
- Do not test: the private map, the order of rows, anything about scoring.

## Playtest steps

None yet: nothing sends a role until PLAN-role-pick-funnel. The summary's role column now reads FLX for everyone in CTF (no picker yet); that is expected between this plan and the funnel plan.

## Sequencing

1. `RowIdentity::role`, `buildSummaryRows` copies it; delete `roleOf` and `RoleOfTest`. Builds (the summary role becomes k_flex everywhere until step 2).
2. `GameServer::setAgentRole`/`agentRole`, the reset paths, `matchSummaries` identity role. Builds.
3. `TeamRequestData::role` and `ScoreEntryData::role` with codecs. Builds (fields default to k_flex).
4. `GameHost`: `pending_role`, the `k_team_request` role handling, `requestLocalRole`, `scores()` role. Builds.

Cannot run in parallel with PLAN-role-pick-funnel or PLAN-role-scoreboard (they build on it). Runs in parallel with PLAN-map-callouts.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (nothing in the sim changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
