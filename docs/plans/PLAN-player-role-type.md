# PLAN-player-role-type: the five CTF roles as one data leaf

Status: ready
Pair: low
Backlog source: docs/backlog/spotting-and-roles.md ("options: capper, offense, defense, on flag, AUTO/FLEX"; "Role: Capper, Offense, Defense, On Flag, Flex"; "for CTF only")
Concept sources: guidance/unbound - gameplay.csv rows "general,scoring in game should teach score-affine players to fullfill their respective role rather than only reflect k/d ratio" and "role dependent,in objective-based game modes scores might differ per role per task"; guidance/unbound - progression.csv row "role tutorials" (names the default CTF roles defense, offense, cap).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: plan 2 of the spotting-and-roles series (after or beside PLAN-map-callouts). It is the shared-header step: it moves `PlayerRole` out of `unbound/state/match_stats.hpp` (295 dependents) into a new leaf and widens it, with no behaviour change, so the plans after it (PLAN-role-pick-server, PLAN-role-pick-funnel, PLAN-role-scoreboard, PLAN-spot-callout-chat, PLAN-role-scoring) name roles without touching `match_stats.hpp` again.

## Goal

A chosen role (capper, offense, defense, on flag, flex) is going to be known on the server, sent on the wire, shown on the scoreboard, said in spot lines and used for scoring. This plan gives all of those one data leaf: the enum, its names and abbreviations, and the rule which modes have roles (CTF only), and keeps today's behaviour (the post-match guess `roleOf` still decides the summary's role).

## Scope

- In: `unbound/game/player_role.hpp` (enum with five values, count, display name, upper-case label, abbreviation, `modeHasRoles`); `PlayerRole` removed from `unbound/state/match_stats.hpp` (it includes the leaf); the summary decoder's role range; the summary role cell reads the abbreviation.
- Out: choosing a role, storing it on the server, the wire request (PLAN-role-pick-server); funnel UI (PLAN-role-pick-funnel); scoreboard column (PLAN-role-scoreboard); removing `roleOf` (PLAN-role-pick-server); role colours in the HUD (guidance/unbound - hud.csv "colors" row: "enemy cappers cyan, enemy offenders yellow" - a follow-up, not in this series).

## Current state

- `unbound/state/match_stats.hpp:174`: `enum class PlayerRole : std::uint8_t { k_flex, k_offense, k_defense };` ("A player's role read from its role stats (rules/awards.hpp roleOf)"). Target `//unbound/state:match_stats` (deps include `//unbound/game:game_mode`).
- `src/unbound/rules/awards.hpp:19` `roleOf(MatchStatsRow const&)` returns k_offense / k_defense / k_flex; `rules/match_stats.cpp:521` sets `SummaryRow::role = roleOf(row.stats)`.
- `src/unbound/net/messages.cpp:625` writes `u8 role`; `:685-687` decodes it with `requireSummary(role < 3)`; `messages.hpp:648` documents "a role byte >= 3".
- `src/unbound/ui/match_summary_layout.cpp:161-170` maps the role to "OFF" / "DEF" / "FLX"; `match_summary_layout.hpp:113` documents it. The role column is CTF-only (`match_summary_layout.hpp:101`).
- `unbound/game/` targets are one header each with `inline namespace game` (`unbound/game/arm_item.hpp:8`); `//unbound/game:game_mode` is header-only with dep `//unbound/common:suit` (`unbound/game/BUILD.bazel:475`).

## Design

- New header-only target `//unbound/game:player_role` (`unbound/game/player_role.hpp`, dep `:game_mode`), namespace `unbound` with `inline namespace game` like its siblings.
- Enum order (wire byte = enumerator value): `k_flex = 0` (the default and AUTO/FLEX), `k_capper`, `k_offense`, `k_defense`, `k_on_flag`; `k_player_role_count = 5`. Re-numbering `k_offense`/`k_defense` is fine: no back-compat on the wire.
- Strings (decided with the developer; the backlog's spellings): display name "Flex", "Capper", "Offense", "Defense", "On Flag" (the spot line's role word); picker label "AUTO/FLEX", "CAPPER", "OFFENSE", "DEFENSE", "ON FLAG" (the funnel buttons); abbreviation "FLX", "CAP", "OFF", "DEF", "FLG" (scoreboard and summary cells, three characters so no column widens).
- `modeHasRoles(ModeKind)`: true for `k_ctf` only (backlog: "for CTF only"; roughball also scores captures but has no role pick).
- `unbound/state/match_stats.hpp`: delete the enum, include `unbound/game/player_role.hpp`, add `//unbound/game:player_role` to `//unbound/state:match_stats` deps. `state -> game` is an existing edge.
- `messages.cpp`: `requireSummary(role < k_player_role_count)`; Doxygen "a role byte >= k_player_role_count".
- `match_summary_layout.cpp`: the role cell is `std::string(playerRoleAbbreviation(row.role))`; Doxygen "role playerRoleAbbreviation(row.role) ("FLX", "CAP", "OFF", "DEF", "FLG")". Add `//unbound/game:player_role` to that target's deps.
- `roleOf` keeps its contract (it can only return k_flex, k_offense, k_defense); its Doxygen stays.

### Public API sketch

```cpp
// unbound/game/player_role.hpp  (target //unbound/game:player_role, header-only, dep :game_mode)

/// \brief A player's role in a mode with roles (modeHasRoles): chosen in the spawn funnel, used
///   by scoring, the scoreboard and spot lines. k_flex is the default (the AUTO/FLEX choice).
/// \detail The enumerator value is the wire byte; values >= k_player_role_count are invalid.
enum class PlayerRole : std::uint8_t { k_flex, k_capper, k_offense, k_defense, k_on_flag };

/// \brief Number of PlayerRole values (decoders reject bytes at or past it).
inline constexpr std::size_t k_player_role_count = 5;

/// \brief The role's name in prose: "Flex", "Capper", "Offense", "Defense", "On Flag".
/// \pre role < k_player_role_count.
[[nodiscard]] constexpr std::string_view playerRoleName(PlayerRole role);

/// \brief The role's label on a picker button: "AUTO/FLEX", "CAPPER", "OFFENSE", "DEFENSE",
///   "ON FLAG".
/// \pre role < k_player_role_count.
[[nodiscard]] constexpr std::string_view playerRoleLabel(PlayerRole role);

/// \brief The role's three-letter cell text: "FLX", "CAP", "OFF", "DEF", "FLG".
/// \pre role < k_player_role_count.
[[nodiscard]] constexpr std::string_view playerRoleAbbreviation(PlayerRole role);

/// \brief Whether players pick a role in `mode`: true for ModeKind::k_ctf only. Pure.
[[nodiscard]] constexpr bool modeHasRoles(ModeKind mode);
```

Implement the three string functions over one `constexpr std::array` per kind indexed by the enumerator (data, one source), so a sixth role is one row each.

### Blast radius

- `//unbound/state:match_stats`: 295 dependents. One include swap, enum removed; no other declaration changes.
- `//src/unbound/net:messages`: 143 dependents; `.cpp` change only (plus one Doxygen line in the header).
- `//src/unbound/ui:match_summary_layout`: 33 dependents.
- `//unbound/game:player_role`: new.
- Size: 10 files (`player_role.hpp`, `unbound/game/BUILD.bazel`, `match_stats.hpp`, `unbound/state/BUILD.bazel`, `messages.hpp/.cpp`, `match_summary_layout.hpp/.cpp`, `src/unbound/ui/BUILD.bazel`); modules game, state, net, ui with one-line edits each; about 25 coder turns.

### Derived data

- Wire: the summary's role byte now admits 0..4; the byte values of offense and defense change (1 -> 2, 2 -> 3). The wire has no protocol version (`docs/STATUS.md:24`). No snapshot version (the summary is a reliable message, not snapshot state), no kernel hash, no map.
- Replays record `k_match_summary` datagrams verbatim (`replay/stream_memory.hpp:19`); an older recording's offense/defense bytes now read as capper/offense. Message changes do not bump `k_replay_format_version` (the score-after-role change did not either); dev recordings are disposable. Out of scope.

## Acceptance criteria

1. `unbound/game/player_role.hpp` declares the API above; `PlayerRole` is declared nowhere else (`grep -rn 'enum class PlayerRole' src unbound` finds one line).
2. The three string functions return the listed strings for each of the five roles; `modeHasRoles` is true for `k_ctf` and false for every other `ModeKind`.
3. `decodeMatchSummary` accepts role bytes 0..4 and throws "net message: bad match summary" on 5; `decode(encode(s)) == s` for a summary holding each role.
4. The CTF summary's role cell for each role is its abbreviation.
5. `roleOf`, `buildSummaryRows` and every summary still behave as before (no test outside the role-range and cell tests changes its expectation).
6. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` pass.

## Test contract

- `playerRoleName`, `playerRoleLabel`, `playerRoleAbbreviation`: one case per role (these strings are the documented contract: UI and chat text). Out-of-range roles are a precondition violation; do not test.
- `modeHasRoles`: every `ModeKind` (iterate `k_all_mode_kinds`): true only for k_ctf.
- `decodeMatchSummary`: role byte 4 accepted (k_on_flag), 5 rejected; round trip with each role.
- `summaryCell(k_role, row)`: each role's abbreviation.
- Smoke: none beyond the round trip (no new behaviour reaches the app).
- Do not test: enumerator numeric values other than through the wire round trip and the range bound.

## Playtest steps

None (no visible change: the summary still shows OFF/DEF/FLX from `roleOf`).

## Sequencing

1. `player_role.hpp` + BUILD target. Builds alone.
2. `match_stats.hpp`: drop the enum, include the leaf, BUILD dep. Builds (295 dependents rebuild once).
3. `messages.cpp/.hpp` range; `match_summary_layout.cpp/.hpp` cell + BUILD dep. Builds.

Runs in parallel with PLAN-map-callouts (disjoint files). PLAN-role-pick-server starts after this plan merges.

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
