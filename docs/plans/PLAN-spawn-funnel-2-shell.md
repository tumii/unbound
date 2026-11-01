# PLAN-spawn-funnel-2-shell: the funnel's panel state, auto-close and map gating in the shell

Status: ready
Pair: normal
Backlog source: none; the developer's request quoted in `docs/plans/PLAN-spawn-funnel-1-model.md` ("Source request"), part 2 of 5 (series table and the developer's decisions there).
Concept sources: as plan 1.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Needs plan 1 (`ui/funnel_panels.hpp`, `GameConfig::auto_close_spawn_screen`) merged. Plan 3's veil comment should land first (this plan sets the veil to 0.8).

## Goal

The shell carries the new spawn-screen behaviour: SELECT TEAM can be reopened and closes on a pick, map presses and loadout keys only act on the panel that is active, a hovered team lights its zones on the dimmed map, a team change forgets the old spot, and a spawn screen reopened by M with a complete funnel closes on a loadout or spawn pick unless `auto_close_spawn_screen` is off. Plan 4 then only draws it.

## Scope

- In: `FunnelState` fields `team_panel_open`, `reopen_with_spot`, `hovered_team`; `PanelActions::open_team_panel` and `::hovered_team`; `shell::funnelPanelsOf`; the close rule on loadout and spawn picks; `publishRespawn`/`confirmRespawn` taking the after-pick screen choice; the same-team pick; the team-change reset of the spot; the map-press and loadout-key gates; the overlay fields (zone team, own-dimmed, veil) on the spawn screen; the scoreboard rows while SELECT TEAM is active.
- Out: drawing anything (plan 4); removing `PanelActions::confirm_remembered_spawn` and the old join prompt (plan 5); the death flow (when the screen opens after a death, the kill-cam, SPAWN NOW) beyond the one `publishRespawn` argument; the M key's opening behaviour; issue 26-08-04-04 (a) (re-pick during a countdown).

## Current state

- `shell/funnel_state.hpp`: `FunnelState` (join funnel, picks, `remembered_spawn`, `map_edit_mode`, `spawn_exit_refused_at_ns`, `spawn_veil_at_ns`, ...), `publishRespawn` (reserve-only in `map_edit_mode` or a tutorial: issues the request, clears `map_edit_mode`, sets `app_mode = k_playing`, returns false; else publishes and returns true), `leaveSpawnPicks`, `noteSpawnScreenOpened`, `pickingTeam`.
- `shell/funnel.hpp/.cpp`: `beginFunnelFrame` (mode reset, tutorial team), `confirmRespawn` (out-of-lives and suit-cap refusals, then `publishRespawn`; a real publish -> `noteRespawnPublished`, `app_mode = k_playing`), `chooseLoadout`, `chooseSavedLoadout`, `applyFunnelCommand` (PickTeam, AutoTeam, Spectate, RespawnKey, MapKey, SpawnScreenExit, ConfirmRememberedSpawn, MapPress, MapRelease), `applyFunnelPanelActions`, `syncFunnelFromView`, `startWatching`, `endFunnelFrame`. The file-local `pickTeam` issues a `TeamRequest` for every accepted pick, the same team included.
- `shell/death.cpp`: `publishHeldRespawn` calls `publishRespawn`; `enterPlay` and `openSpawnScreen` call `leaveSpawnPicks`.
- `shell/shell.cpp` ~291: `RouteContext::can_request_spawn = ui::canRequestSpawn(...)`; ~422: the `ChooseLoadout` command calls `chooseSavedLoadout` (keys 1-9). `shell/routing.cpp` ~667: a left press on the spawn screen becomes `MapPress` only with `context.can_request_spawn`.
- `shell/frame_inputs.hpp`: `PanelActions` (`pick_team`, `auto_team`, `spectate`, `funnel_loadout`, `loadout_screen_select`, `confirm_remembered_spawn`, ...).
- `shell/frame_assembly.cpp` ~426-434: `show_spawn_zones`, `spawn_zone_team = pickingTeam(funnel)`, `spawn_zone_own_dimmed` (exit-nag blink), `spawn_zone_veil` (refused-pick veil).
- Open issues in the area, not closed here: 26-10-17-16 (funnel interim shape; this plan adds to `FunnelState` and must keep the `\todo` links), 26-10-18-00 (local agent id), 26-10-17-14 (F3 while watching).

## Design

All in `//src/unbound/shell` (targets `:funnel_state`, `:funnel`, `:frame_inputs`, `:frame_assembly`, `:routing`, `:shell`, `:death`), plus a dep on `//src/unbound/ui:funnel_panels` for `:funnel` and `:frame_assembly` (and `:funnel_state` if the coder puts `funnelPanelsOf` there). `shell -> ui` exists; no new package edge.

### State

`FunnelState` gains:
- `bool team_panel_open = false;` the player reopened SELECT TEAM on the spawn screen.
- `bool reopen_with_spot = false;` the spawn screen on screen was opened by M while `ui::reopenWithSpot(join_funnel, remembered_spawn.has_value())`; the only screen `auto_close_spawn_screen` governs.
- `std::optional<std::uint8_t> hovered_team;` the team button under the mouse as the last frame's panel reported it.

`leaveSpawnPicks` also clears `team_panel_open` and `reopen_with_spot` (it runs on every way back to play and on every opening of the screen). `hovered_team` is overwritten by every `applyFunnelPanelActions` call.

### Rules

1. **Panels.** `funnelPanelsOf(state, session)` = `ui::funnelPanels({state.join_funnel, state.team_panel_open, !session.tutorial_active})`.
2. **Reopen.** `PanelActions::open_team_panel` sets `team_panel_open` when `funnelPanelsOf(...).team == k_done`; otherwise ignored.
3. **Team pick** (F1-F4 key or team button): if the funnel has that team already, is not watching and has no `auto_pending`, no `TeamRequest` is issued and only `team_panel_open` clears. Otherwise as today (`ui::pickTeam`, `TeamRequest` for an accepted pick), and an accepted pick clears `team_panel_open`. AUTO and SPECTATE clear `team_panel_open` too. `syncFunnelFromView` clears it when `adoptServerTeam` returns true or `adoptForcedTeam` changes the funnel.
4. **Team change forgets the spot.** Wherever `join_funnel.team` ends a call with a value different from the one it started with (pickTeam switching, `adoptServerTeam`, `adoptForcedTeam`, `resetFunnelForMode` in `beginFunnelFrame`, `syncTeamCount` dropping it), `remembered_spawn` and `reopen_with_spot` reset. One file-local helper does it from the before value; the tutorial's per-frame team write keeps the same team and resets nothing.
5. **Map press gate.** `RouteContext::can_request_spawn` is renamed `map_active` and set to `funnelPanelsOf(...).map_active` (routing.hpp field, its Doxygen at ~250 and ~494, routing.cpp ~667, shell.cpp ~291, the routing tests that set it). `map_active` implies `ui::canRequestSpawn`, so no spawn the old gate allowed is lost except while SELECT TEAM is open.
6. **Loadout keys gate.** On the spawn screen (`app_mode == k_birds_eye_select_spawn`) the `ChooseLoadout` command does nothing while `funnelPanelsOf(...).team == k_active`. Elsewhere unchanged.
7. **M opens a reopen.** In `applyFunnelCommand`'s `MapKey` branch, after `openSpawnScreen` and the `map_edit_mode` line: `reopen_with_spot = ui::reopenWithSpot(join_funnel, remembered_spawn.has_value())`.
8. **Loadout pick closes.** `chooseSavedLoadout` gains `ScreenState& screen` and `bool auto_close` (callers pass `in.config->auto_close_spawn_screen` / `m_config.auto_close_spawn_screen`) and `bool tutorial`. After an accepted pick, on the spawn screen, when `ui::spawnScreenClosesOnPick(k_loadout, reopen_with_spot, auto_close, tutorial)`: `spawn_exit_refused_at_ns` resets, `leaveSpawnPicks`, `app_mode = k_playing`. A held body already re-spawns with the new loadout through `loadout_repick_pending`, so the player lands in the spawn hold; a live body keeps playing with the loadout queued. The L editor's pick (`loadout_screen_select` -> `chooseLoadout`) never closes (developer decision).
9. **Spawn pick closes.** New `enum class AfterPick : std::uint8_t { k_close, k_keep_open };` in `funnel_state.hpp`. `publishRespawn` gains a trailing `AfterPick after`: in the reserve-only branch, with `k_keep_open`, the request is issued and `map_edit_mode` and `app_mode` are left as they are; with `k_close` it behaves as today. The publishing branch never touched the screen and is unchanged. `confirmRespawn` gains the same trailing argument, passes it on, and after a real publish runs `noteRespawnPublished` always but sets `app_mode = k_playing` only for `k_close`. `MapRelease` passes `spawnScreenClosesOnPick(k_spawn, reopen_with_spot, auto_close, tutorial) ? k_close : k_keep_open`; every other caller (`confirmRemembered` for RespawnKey, `SpawnScreenExit::k_confirm`, `ConfirmRememberedSpawn`, the panel's `confirm_remembered_spawn`, `death.cpp`'s `publishHeldRespawn`) passes `k_close`, so their behaviour is unchanged.
10. **Overlays.** In `frame_assembly`, while `show_spawn_zones`, with `panels = funnelPanelsOf(funnel, session)`: when `panels.team == k_active`, `spawn_zone_team = hovered_team.value_or(pickingTeam(funnel))` and `spawn_zone_own_dimmed = !hovered_team.has_value()`; when `!panels.map_active`, `spawn_zone_own_dimmed` is true unless set by the hover rule just stated, and `spawn_zone_veil = ui::k_map_inactive_veil_alpha`; when `panels.map_active`, today's values (exit-nag blink, refused-pick veil). The hover only counts while the team panel is active.
11. **Scoreboard rows.** `frame_assembly` today builds `overlays.scoreboard` (`ui::scoreRowsFrom`, frame_assembly.cpp ~485) only while Tab is held. It also builds them while the spawn screen shows and `funnelPanelsOf(...).scoreboard_over_lower`; `show_scoreboard` stays Tab-only, so the backends' centred board does not appear. Plan 4 draws these rows in the column.

### Public API sketch

```cpp
// funnel_state.hpp
/// \brief Whether a pick leaves the spawn screen on screen.
enum class AfterPick : std::uint8_t {
    k_close,      ///< the pick returns to play (today's behaviour)
    k_keep_open,  ///< the spawn screen stays; a reserve-only pick keeps map_edit_mode
};

/// \brief Publishes a spawn at `point` facing `direction`; returns whether a (not reserve-only)
///   respawn was published.
/// \pre `in.view`, `in.config`, `in.session`, `context.map` and `context.make_body` are non-null.
/// \detail As today, except the reserve-only branch (map_edit_mode, or a tutorial session): with
///   `after` k_close map_edit_mode ends and app_mode becomes k_playing; with k_keep_open both are
///   left as they are. Nothing (false) when canRequestSpawn refuses the funnel or acceptSpawnPick
///   refuses `point`.
[[nodiscard]] bool publishRespawn(FunnelState& state, ScreenState& screen, FrameInputs const& in,
                                  FunnelContext const& context, bool had_real_spawn,
                                  Vec3d const& point, Vec3d const& direction, RequestState& ids,
                                  ShellRequests& requests, AfterPick after);

/// \brief Leaves the spawn screen's picks: the live pick, the pan, map_edit_mode, the spawn veil,
///   team_panel_open and reopen_with_spot end.
void leaveSpawnPicks(FunnelState& state);

// funnel.hpp
/// \brief The spawn screen's panel states for this frame:
///   ui::funnelPanels({state.join_funnel, state.team_panel_open, !session.tutorial_active}).
[[nodiscard]] ui::FunnelPanels funnelPanelsOf(FunnelState const& state,
                                              ShellSession const& session);

/// \brief confirmRespawn as today, passing `after` to publishRespawn; after a real publish
///   noteRespawnPublished runs and app_mode becomes k_playing only for AfterPick::k_close.
/// \pre As publishRespawn.
void confirmRespawn(FunnelState& state, ScreenState& screen, DeathState& death,
                    FrameInputs const& in, FunnelContext const& context, Vec3d const& point,
                    Vec3d const& direction, RequestState& ids, ShellRequests& requests,
                    AfterPick after);

/// \brief Takes saved loadout row `index` as today; then, when it was taken, app_mode is
///   k_birds_eye_select_spawn and ui::spawnScreenClosesOnPick(k_loadout, state.reopen_with_spot,
///   `auto_close`, `tutorial`): the exit nag ends, leaveSpawnPicks, app_mode becomes k_playing.
void chooseSavedLoadout(FunnelState& state, ScreenState& screen, DeathState& death,
                        SessionView const& view, int index, Loadout const& loadout,
                        std::string_view name, std::int64_t now_ns, bool auto_close,
                        bool tutorial);
```

`applyFunnelCommand`'s and `applyFunnelPanelActions`'s Doxygen gain rules 2, 3, 4, 7, 8 and 9 in the same "- Command: effect" style; `syncFunnelFromView`'s gains rules 3 and 4; `beginFunnelFrame`'s gains rule 4. `PanelActions` gains, with one-line Doxygen each: `bool open_team_panel = false;` (a click on the done SELECT TEAM panel) and `std::optional<std::uint8_t> hovered_team;` (the team button under the mouse while the last frame drew; nullopt over anything else). `RouteContext::map_active` replaces `can_request_spawn` with Doxygen "ui::FunnelPanels::map_active of the funnel: a left press on the spawn screen picks a spawn". `frame_assembly.hpp`'s overlay paragraph gains rule 10.

### Blast radius

Counted from the BUILD files (the orchestrator re-runs `bazel query` before dispatch):
- `//src/unbound/shell:frame_inputs`: 19 direct, 23 transitive. Two new `PanelActions` fields, step 1 on its own.
- `//src/unbound/shell:funnel_state`: 8 / 12. `//src/unbound/shell:funnel`: 2 / 7. `//src/unbound/shell:routing`: 11 / 17. `//src/unbound/shell:frame_assembly`: 4 / 7. `//src/unbound/shell:shell`: 3 / 5.
- All inside `shell`; `app` and `tools/scene_viewer` rebuild but need no edit (`chooseSavedLoadout` and `publishRespawn` are called only inside `shell`; check with `grep -rn` before step 3).

Expected size: about 11 files (`frame_inputs.hpp`, `funnel_state.{hpp,cpp}`, `funnel.{hpp,cpp}`, `death.cpp`, `routing.{hpp,cpp}`, `shell.cpp`, `frame_assembly.{hpp,cpp}`, BUILD, tests), 1 module, about 110 coder turns.

## Acceptance criteria

- Fresh join, team panel active: a left press on the map issues no `MapPress`; keys 1-9 on the spawn screen change nothing; `spawn_zone_veil == ui::k_map_inactive_veil_alpha`; with `hovered_team = 2` the overlays' `spawn_zone_team == 2` and own zones not dimmed; without a hover own zones dimmed.
- Team picked, no loadout: map presses still ignored, veil 0.8, zones dimmed; keys 1-9 pick a loadout and the screen stays.
- Loadout picked: a press and release in the own zone publishes a spawn and the screen closes (first walk), whatever `auto_close_spawn_screen` says.
- Alive, M pressed with a remembered spot: `reopen_with_spot` true. With the setting on, a loadout pick (key or panel) returns to play with the body kept and the loadout queued; a spawn pick reserves and returns to play. With it off, both leave the screen open; a reserve-only spawn pick keeps `map_edit_mode`; M then leaves as `ui::spawnScreenExit` says.
- Dead, held body, M pressed with a spot: with the setting on a loadout pick returns to the hold with `loadout_repick_pending` set; a spawn pick publishes the held re-spawn and returns to play.
- The L editor's pick never leaves the screen.
- A spawn screen not opened by M (the join, a map change, a death landing on it) is never a reopen: a spawn pick closes, a loadout pick does not.
- Reopened SELECT TEAM: the same team closes the panel without a `TeamRequest`, keeping loadout and spot; another team issues `TeamRequest`, lands on the loadout step and forgets the spot (`remembered_spawn` empty).
- SPECTATE (developer: closes the screen at once) parks watching as today, and the spawn screen ends through the existing watch start (`updateWatching`'s `watch_started` -> `startWatching`, `shell.cpp` ~580). The coder confirms this path fires for a bodiless non-duelist on the spawn screen; if it does not, `requestSpectate` itself ends the screen (`leaveSpawnPicks`, `app_mode = k_playing`) for a non-duelist. A duelist's forfeit stays on the screen until the server's promotion, as today.
- A forced team move or mode change to another team forgets the spot; the tutorial's team write never does.
- In a tutorial session the setting has no effect and `open_team_panel` is ignored.
- Every caller of `publishRespawn` other than `MapRelease` behaves as before (existing `funnel_test`, `death_test`, `shell_test` cases unchanged except for the added argument).
- `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

Through the public headers `shell/funnel.hpp`, `shell/funnel_state.hpp`, `shell/routing.hpp`, `shell/frame_assembly.hpp`, `shell/shell.hpp`, in the existing `funnel_test.cc`, `routing_test.cc`, `frame_assembly_test.cc` and `shell_test.cc` (or the files those tests live in today).

- `funnelPanelsOf`: equals `ui::funnelPanels` of the state's fields with `team_choice = !tutorial_active` (two cases).
- `applyFunnelPanelActions`: `open_team_panel` accepted only when the team panel is done (done; active; tutorial); `hovered_team` copied and cleared by an action set without it.
- Team pick classes: same team (not watching, no auto) -> no `TeamRequest`, panel closes, `remembered_spawn` kept; same team while watching -> `TeamRequest`; other team -> `TeamRequest`, `loadout_confirmed` false, `remembered_spawn` empty, `team_panel_open` false; AUTO and SPECTATE clear the panel.
- `syncFunnelFromView`: an auto answer and a forced move clear `team_panel_open`; a forced move to another team clears the spot; to the same team keeps it.
- `beginFunnelFrame`: a mode change clears the spot; a tutorial frame with an unchanged team keeps it.
- `publishRespawn` with `k_keep_open` in `map_edit_mode`: request reserve-only, `map_edit_mode` still true, `app_mode` unchanged; with `k_close` as today. Non-reserve publish: identical for both values.
- `confirmRespawn`: real publish with `k_keep_open` -> `noteRespawnPublished` effects present, `app_mode` unchanged; refusals (out of lives, suit full) unchanged for both.
- `chooseSavedLoadout`: the 2 x 2 x 2 table of (`reopen_with_spot`, `auto_close`, `tutorial`) on the spawn screen; off the spawn screen it never touches `app_mode`; a refused pick never closes.
- `MapKey`: `reopen_with_spot` follows `ui::reopenWithSpot` (complete funnel + spot; no spot; watching).
- `leaveSpawnPicks`: clears the two new flags.
- Routing: a left press on the spawn screen yields `MapPress` iff `map_active`.
- Frame assembly: rule 10 per class (team active with and without hover; loadout step; map active with and without a refused-pick veil); rule 11: rows present and `show_scoreboard` false on the spawn screen with the team panel active and Tab up; rows absent with the team panel done and Tab up; Tab behaviour unchanged.
- Smoke (`shell_smoke_test.cc`, through `stepShell` with a fake view as the existing smoke cases do): join -> team key -> loadout key -> map press + release in the own zone -> `app_mode == k_playing` and a `RespawnRequest`; view with a body; M -> `reopen_with_spot`; loadout key -> back in play; M again with `auto_close_spawn_screen = false` -> loadout key -> still on the spawn screen; Escape -> play. A second scenario: fresh join -> F8 -> within the frames the watch start takes, `app_mode == k_playing`.
- Do not test: the veil's literal value (use the constant), pixel coordinates, the order of fields in `PanelActions`.

## Playtest steps

None of its own; plan 4 carries the series' steps (the behaviour is only visible with the new column).

## Sequencing

1. `frame_inputs.hpp`: the two `PanelActions` fields (unused yet). Green alone.
2. `funnel_state.{hpp,cpp}`: the three fields, `AfterPick`, `publishRespawn`'s argument (all callers pass `k_close`), `leaveSpawnPicks`. Green alone (behaviour unchanged).
3. `funnel.{hpp,cpp}`: `funnelPanelsOf`, `confirmRespawn`/`chooseSavedLoadout` arguments (callers in `funnel.cpp`, `shell.cpp`), rules 2-4 and 7-9. Tests.
4. `routing` rename and `shell.cpp` gates (rules 5, 6). Tests.
5. `frame_assembly` rules 10 and 11. Tests and the smoke cases.

Cannot run in parallel with plan 4 (plan 4 reads `PanelActions` and `funnelPanelsOf`) or plan 5.

## Open questions

None.

## Out of scope / follow-ups

- Issue 26-10-17-16 (e): `FunnelContext`'s raw pointers and `ShellSession`'s three bools stay as they are.
- `publishRespawn`'s two outcomes (reserved, published) folded into a bool return are a candidate for an enum; not needed here.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the veil and alphas come from plan 1's constants).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (shell only, no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
