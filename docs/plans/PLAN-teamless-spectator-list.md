# PLAN-teamless-spectator-list: one PLAYERS list for teamless spectating and replays

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-12-02.md, "spectator hud does not populate players when using from game (rabbit replay, reproducible)"
Concept sources: none (HUD presentation; no CSV row covers the spectator player list).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A spectator or replay viewer of a teamless session (rabbit and every other ffa session: `team_count == 0`; ftdm is tdm with numbered teams and is not one) sees every player in the spectator HUD's player list and can click a row to follow that player.
Today both lists of the default spectator layout stay empty in those modes, so the spectator HUD is useless for the presets the playtests run most.

## Scope

- In: in a teamless session the spectator layout shows one list, the last enabled `player_list` of the layout (the default layout's right-hand `team2` list), titled PLAYERS, with every player, on its plain `bg`; every other `player_list` is not drawn and not hit. Drawing, the HUD pointer and the shell's "press over a HUD action" test all use the same layout.
- In: team sessions (`team_count >= 1`) keep the spectator layout exactly as parsed.
- Out: more rows than the list's capacity (8 at the default font; beyond that the existing "+N" hint), the hard-coded CORE/DEEP titles of team lists in 3- and 4-team games, team-0 (MERC) rows inside a numbered team's list, the player layout, the issue 26-09-30-06 items (name clipping, bar ladder, speed unit, config-menu switch, font rows). No change to `render/view_state.hpp` (`HudState`), `config/game_config.hpp` or the hud file grammar.

## Current state

- Root cause: `config/game_config.hpp:750-755` defaults `spectator_element_2` to `type=player_list name=team1 anchor=left ... team=1 ... team_border=1 team_bg=1` and `spectator_element_3` to `name=team2 anchor=right ... team=2 ...`. `render::rowsForTeam` (`render/spectator_hud_geometry.cpp:243`) keeps every row only for a list of team 0, else the rows whose `team` equals the list's. In a teamless session every row's team is 0 (`configs/rabbit.server.cfg`: `game_mode = ffa`, `team_count = 0`; `ui::buildSpectatorRows` takes the stats row's `team_id`, else the agent's), so both lists are empty, live and in a replay alike.
- `ui::buildSpectatorRows` (`ui/spectator_rows.hpp:48`) already lists team-0 players; `shell/frame_assembly.cpp:309-320` builds them into `AssemblyState::spectator_rows` while the spectator layout is drawn.
- `drawPlayerListElement` (`render/hud.cpp:2407`) titles a team-0 list "PLAYERS" in white. Its backdrop takes `hudElementBgColor(e, palette, e.team)` (`render/hud_element_style.cpp:16`): with `team_bg` on, team 0's fill is the light MERC fill on which white text nearly vanishes (ISSUE 26-10-30-00); with `team_bg` off it is `e.bg` (default `#00000080`). `hudElementBorderColor` with `team_border` off is `e.color`.
- The spectator layout lives in `shell::HotReloadState::spectator_hud_layout` (`shell/hot_reload.hpp:28`), parsed in `makeHotReloadState` (`hot_reload.cpp:146`) and re-parsed in `reparseLayouts` (`hot_reload.cpp:101-106`).
- Three readers pick it: `shell::activeHudLayout` (`frame_assembly.cpp:132`, used for `hud.layout` at line 309), `updateHudPointer` through `activeHudLayout` (line 144), and `Shell`'s press routing, which hit-tests `m_s.reload.spectator_hud_layout` directly (`shell/shell.cpp:341`).
- `SessionView::team_count` (`shell/session_datums.hpp:394`) is the server's team count, set from every match state live and in a replay (`session/session_feed.cpp:222` and `:281-283`; the replay publisher resets it to 0 and re-applies the convergent match state each publish, `session_feed.cpp:351`).
- `shell::beginAssemblyFrame` (`frame_assembly.cpp:105`) runs once per frame with the view, before the HUD pointer and `assembleFrame`.
- Existing tests that pin the current choice: `shell/frame_assembly_test.cc:265` and `:1254` expect `&activeHudLayout(...) == &m_reload.spectator_hud_layout` with a default view (`team_count == 0`).

## Design

- Modules: `render` (one pure function in the existing `spectator_hud_geometry` target) and `shell` (`hot_reload`, `frame_assembly`, `shell.cpp`). New edge: `//src/unbound/shell:hot_reload` -> `//src/unbound/render:spectator_hud_geometry` (shell -> render, the allowed direction; `frame_assembly` and `shell` already have it).
- `render::teamlessSpectatorLayout` derives the teamless layout from the parsed one. It keeps element order and count, so element indices (timeline and speed-bar scrubs) stay valid.
- `HotReloadState` gains `teamless_spectator_hud_layout`, recomputed every time `spectator_hud_layout` is assigned (both places), so it is computed once per parse, not per frame.
- `AssemblyState` gains `teamless`, set by `beginAssemblyFrame` from `view.team_count == 0`.
- `shell::spectatorHudLayout(state, reload)` picks between the two; `activeHudLayout` returns it where it returned `reload.spectator_hud_layout`; `shell.cpp:341` calls it instead of reading `m_s.reload.spectator_hud_layout`.
- Why the last enabled list and why `team_bg`/`team_border` off: the developer chose the right-hand slot; the plain `bg` keeps white rows legible (ISSUE 26-10-30-00 is the light team-0 fill).
- No numbers, config keys, bindings, wire or map changes.

### Public API sketch

`src/unbound/render/spectator_hud_geometry.hpp`:

```cpp
/// \brief The spectator layout of a teamless session (every player on team 0): `layout` with its
///   `player_list` elements reduced to one list of every player.
/// \detail Let L be the last element of `layout.elements` (in order) with `type ==
///   HudElementType::k_player_list` and `enabled == true`. In the result, L has `team = 0`,
///   `team_bg = false` and `team_border = false`, every other field as in `layout`; every other
///   `k_player_list` element has `enabled = false`, every other field as in `layout`; every other
///   element is equal to its input. The result has the same number of elements in the same order,
///   and `errors` equal to `layout.errors`. With no enabled `k_player_list` the result equals
///   `layout`. Pure.
[[nodiscard]] HudLayout teamlessSpectatorLayout(HudLayout const& layout);
```

`src/unbound/shell/hot_reload.hpp`, `HotReloadState`, after `spectator_hud_layout`:

```cpp
    /// `render::teamlessSpectatorLayout(spectator_hud_layout)`, kept in step with it: set by
    /// `makeHotReloadState` and every re-parse of `spectator_hud_layout` in `updateHotReload`.
    render::HudLayout teamless_spectator_hud_layout;
```

`makeHotReloadState`'s `\brief` adds: "and `teamless_spectator_hud_layout` derived from the spectator layout"; `updateHotReload`'s `\detail` item "changed spectator lines re-parse `spectator_hud_layout` ..." adds: "and re-derive `teamless_spectator_hud_layout` from it".

`src/unbound/shell/frame_assembly.hpp`, `AssemblyState`, after `spectator_hud_active`:

```cpp
    /// This frame: the session has no numbered teams (`view.team_count == 0`), so the spectator
    /// layout is the teamless one (set by beginAssemblyFrame).
    bool teamless = false;
```

`beginAssemblyFrame`'s `\detail` adds: "teamless becomes `view.team_count == 0`."

```cpp
/// \brief The spectator layout this frame: `reload.teamless_spectator_hud_layout` while
///   `state.teamless`, else `reload.spectator_hud_layout`.
[[nodiscard]] render::HudLayout const& spectatorHudLayout(AssemblyState const& state,
                                                          HotReloadState const& reload);

/// \brief The HUD layout this frame draws: an empty layout while hud_hidden and
///   spectator_hud_active; else `spectatorHudLayout(state, reload)` while spectator_hud_active and
///   not follow_hud_active; else the player layout.
[[nodiscard]] render::HudLayout const& activeHudLayout(AssemblyState const& state,
                                                       HotReloadState const& reload);
```

`updateHudPointer`'s `\detail` is unchanged in substance (it hit-tests the active layout).

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/spectator_hud_geometry.hpp` | `//src/unbound/render:spectator_hud_geometry` | 34 |
| `shell/hot_reload.hpp` | `//src/unbound/shell:hot_reload` | 25 |
| `shell/frame_assembly.hpp` | `//src/unbound/shell:frame_assembly` | 16 |

No header the whole tree includes (`render:api` with 286 rdeps is untouched). Size: 8 changed files (`spectator_hud_geometry.{hpp,cpp}`, `hot_reload.{hpp,cpp}`, `shell/BUILD.bazel`, `frame_assembly.{hpp,cpp}`, `shell.cpp`), 2 modules, about 30 coder turns.

### Derived data

None: no sim, wire, snapshot, kernel hash, map or hud file change; replays stay valid.

## Acceptance criteria

- `render::teamlessSpectatorLayout` is declared and documented in `render/spectator_hud_geometry.hpp` as in the sketch and implemented in its `.cpp`.
- `HotReloadState::teamless_spectator_hud_layout` equals `teamlessSpectatorLayout(spectator_hud_layout)` after `makeHotReloadState` and after every `updateHotReload` (both assignment sites in `hot_reload.cpp` set it).
- `beginAssemblyFrame` sets `AssemblyState::teamless` to `view.team_count == 0`.
- `activeHudLayout` returns `&reload.teamless_spectator_hud_layout` while spectating in a teamless session and `&reload.spectator_hud_layout` with `team_count >= 1`; its empty-layout and player-layout cases are unchanged.
- `shell/shell.cpp` no longer names `reload.spectator_hud_layout`; its press test uses `spectatorHudLayout(m_s.assembly, m_s.reload)`.
- `//src/unbound/shell:hot_reload` lists `//src/unbound/render:spectator_hud_geometry`; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
- `tools/run_tests.sh` passes.

## Test contract

- `teamlessSpectatorLayout` (build `HudLayout`s by hand or with `render::parseHudLayout` on lines like the default spectator lines):
  - The default-like layout (score, a team=1 list, a team=2 list, other types): same size and order; the team=2 list enabled with team 0, `team_bg` and `team_border` false, its anchor, offset, size, font, `bg` and name unchanged; the team=1 list `enabled == false`, its other fields unchanged; every non-list element unchanged.
  - One enabled list: it is the one promoted.
  - The last list disabled, an earlier one enabled: the earlier one is promoted, the disabled one stays disabled.
  - Three lists (teams 1, 2, 3): only the last is promoted, the first two disabled.
  - No `player_list`, and only disabled ones: result equals input element by element.
  - A list that already has team 0: promoted as any other (team 0, `team_bg`/`team_border` false).
  - `errors` copied.
  - Through `spectatorHudHit` with a `HudState` whose `spectator_rows` hold team-0 rows: a press on the promoted list's first row returns `k_follow` with the first row's agent; a press inside the disabled list's rect returns no action.
- `beginAssemblyFrame`: `teamless` is true for `team_count == 0`, false for 2 (and for 4).
- `spectatorHudLayout` / `activeHudLayout`: teamless spectating -> the teamless layout's address; `team_count == 2` spectating -> `spectator_hud_layout`'s; hidden HUD -> the empty layout; follow HUD and not spectating -> `hud_layout`. The existing cases at `frame_assembly_test.cc:265` and `:1254` set `team_count = 2` in their view to keep asserting the parsed layout, and gain a teamless twin.
- `makeHotReloadState` / `updateHotReload`: after each, the teamless layout's elements compare equal (field by field, `HudLayout` has no `operator==`) to `teamlessSpectatorLayout(spectator_hud_layout)`; after a changed spectator line it follows the new parse; with unchanged lines it is untouched.
- Smoke (in `frame_assembly_test.cc`, through the app's entry points): a replay view (`ShellSession::replay_mode`), `team_count == 0`, two team-0 agents in `view.others` with present stats rows; `beginAssemblyFrame` then `assembleFrame` with a `HotReloadState` from `makeHotReloadState(GameConfig{}, ...)`: `hud.layout` is the teamless layout, `hud.spectator_rows` has both agents, and `rowsForTeam(*hud.spectator_rows, e.team)` for the layout's only enabled `player_list` lists both. With `team_count == 2` and the agents on teams 1 and 2, `hud.layout` is the parsed layout.
- Not tested: the default layout's pixel geometry, row capacity, colours, title text (drawing).

## Playtest steps

- P-REP-89 Teamless spectator list (1280x720 and 1920x1080, default HUD; unphotographed: the scene viewer cannot stage a spectator HUD). `./play --host`, chat `/force map ubd_rabbit_hole rabbit`, `/bot spawn 0 3`, then `/spec`. Correct: on the right a dark list titled PLAYERS in white lists the three bots, each name and bars legible; no list on the left; clicking a row follows that bot. Stop after a minute and open the newest file in `replays/` with `./play --replay replays/<file>`: the same PLAYERS list with every player. Wrong: no list, an empty list, a light beige list with unreadable white text, or a list on the left. Then `/force map ubd_rabbit_hole tdm` with `/bot spawn 1 1` and `/bot spawn 2 1`, `/spec`: the CORE list left and the DEEP list right, as before.
- Supersedes: none.

## Sequencing

1. `render/spectator_hud_geometry.{hpp,cpp}`: add `teamlessSpectatorLayout`. Builds alone.
2. `shell/BUILD.bazel` (`hot_reload` dep), `shell/hot_reload.{hpp,cpp}`: the field and both assignment sites.
3. `shell/frame_assembly.{hpp,cpp}`: `AssemblyState::teamless`, set in `beginAssemblyFrame`; `spectatorHudLayout`; `activeHudLayout` through it.
4. `shell/shell.cpp:341`: hit-test `spectatorHudLayout(m_s.assembly, m_s.reload)`.

Disjoint from PLAN-neutral-flag-marker; the two can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none here); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
