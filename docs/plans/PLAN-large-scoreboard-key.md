# PLAN-large-scoreboard-key: Shift+Tab opens the large scoreboard in play

Status: ready
Pair: normal
Backlog source: docs/plans/PLAN-RUNWAY-spectating.md "The large scoreboard during the game"
Concept sources: none (no CSV row covers the scoreboard)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Last of three plans. Needs `PLAN-live-match-counts.md` and `PLAN-large-scoreboard-view.md` merged.

## Goal

Shift+Tab opens the large scoreboard while the match runs and frees the mouse, so a player can read every number and click the spectators line. The body keeps moving: a player can go on skiing while reading.

Developer decisions (2026-12-31): Shift+Tab opens; Tab or Escape closes; the mouse is free while it is open; no aiming and no firing, movement keys keep working.

## Scope

- In: the key combination, closing, the free cursor, the input that stays off, the rules for when the board closes by itself, the interplay with the Tab board and the match-end summary, KEYS.md.
- Follow-up, not here: by reading, `updateCameraLook` lets the free cursor turn the view behind the focused match-end summary too (`match_summary_focused` is not among its conditions).
- Out: a rebindable key (Tab is hard-coded too, ISSUE 26-08-03-03); the board on the map and spawn screen; the tutorial; what a player's action keys do beyond the three named below.

## Current state

- `src/unbound/shell/routing.{hpp,cpp}` `routeEventStep` walks `RouteStage`s; `k_binding_capture` hands over to `k_killcam`. An open chat field takes every key and press in `k_start`; an open voice menu takes Escape in `k_voice_menu`; both come before `k_binding_capture`. `k_open_menu` opens the settings on Escape.
- `PanelFlags` (`shell/frame_inputs.hpp`) carries `match_summary_focused`, which the shell fills from its own state in `frameTop`, `perform` and `afterEvents` (`shell/shell.cpp`).
- `wantsRelativeMouse(MouseOwners)` (`shell/mouse_mode.hpp`) releases the mouse for every modal.
- `updateControls` (`shell/controls.cpp`): `input_live` false drops every action level; `dropWeaponSelect` shows how single levels are dropped. Levels are polled from the held keys and buttons, not from routed events.
- `updateCameraLook` (`shell/cameras.cpp`) turns the player's view by `mouse_dx` / `mouse_dy` without asking for `relative_mouse`; only the settings, the loadout screen, the chat field and the app mode stop it. `frame_pump.cpp` fills the motion from `SDL_GetRelativeMouseState`, which also reports a free cursor's motion. `stepSpectatorCamera` does ask for `relative_mouse`.
- `assembleFrame` (`shell/frame_assembly.cpp`): `show_scoreboard` = Tab held with the chat closed, or `track_scoreboard`; the rows and `spectators` are filled only when shown.
- `matchSummaryDrawn` (`shell/match_summary.hpp`) hides the summary while `tab_held`.
- `app/main.cpp` draws `drawMatchSummaryScreen` from `FrameLabels` right after `beginFrame`.

## Design

- **State**: new leaf `src/unbound/shell/large_scoreboard.hpp` (header only), target `//src/unbound/shell:large_scoreboard`, deps `//src/unbound/render:api`. `ShellState` gets `LargeScoreboardState large_scoreboard`.
- **Routing**: new stage `RouteStage::k_large_scoreboard` between `k_binding_capture` and `k_killcam`; new command `ToggleLargeScoreboard`. `PanelFlags` gets `large_scoreboard_open`, filled by the shell like `match_summary_focused`.
  - Closed: a non-repeat Tab down with Shift, without Alt and without a GUI key, opens it and ends the event, when: `app_mode` is `k_playing`, not in the tutorial, settings and loadout screen closed, the summary not focused, no tutorial dialog, no highlight running. Alt is excluded because Alt+Shift+Tab switches windows. Ctrl is allowed because Left Ctrl is jet down.
  - Open: a Tab down without Alt closes it (whatever Shift does); an Escape down closes it; a repeat of either is swallowed. Each ends the event, so Escape neither opens the settings nor leaves a kill-cam.
  - Open: a button press and a wheel event end there without a command. ImGui still gets them (`forward_to_imgui` stays true), so clicks and scrolling work on the board, and nothing behind it is picked, zoomed or skipped. Releases, motion and all other keys go on as usual.
- **Controls**: with `panels.large_scoreboard_open`, `updateControls` drops `k_fire`, `k_throw` and `k_melee_attack` right after `input_live` is applied. Everything else stays, the jet on the right mouse button included. Dropping a held throw or grapple reads as its release, as opening the settings does today.
- **Mouse**: `MouseOwners::large_scoreboard_open` counts as a modal. That alone does not stop the view, so `updateCameraLook` also returns the motion untouched while `context.panels.large_scoreboard_open`, and `stepShell` fills that flag into the `LookContext`. The view then holds still in first and third person. In the 2D side view the aim keeps following the cursor, as it does under every board; only firing is off.
- **Closing by itself** (`observeLargeScoreboard`, after the events of a frame, before the relative mouse is decided): leaving `k_playing`, the settings, the loadout screen, a focused summary, a tutorial dialog, a running highlight, or a match-end summary that arrives. The last one makes the final table appear by itself as always. Death, the kill-cam and the chat field do not close it.
- **Tab board**: while the large board is open the Tab board does not show, a camera track's included. The Tab press that opened or closed the large board shows no Tab board until Tab is let go (`tab_spent`).
- **Summary**: while the board is open a passive summary does not draw; it is back when the board closes. The shell passes `tab_held || large_scoreboard.open` as `SummaryDrawGates::tab_held`; with `tab_spent` set and the board closed, `tab_held` counts as false.
- **Data**: `AssemblyContext` gets `large_scoreboard_open` and `tab_spent`; with the board open, `overlays.scoreboard` and `overlays.spectators` are filled. `FrameLabels` gets `large_scoreboard`. `main.cpp` draws, after the summary block: `drawLiveScoreboard(layoutLiveScoreboard(out.frame.overlays.scoreboard, view->match.mode, view->match.team_scores), out.frame.overlays.spectators, false, shell.palette, ui_w, ui_h)`. The layout is built per frame only while the board is open.

Known and accepted: Left Shift is "up + jump" by default, so a standing player hops when pressing Shift+Tab, and in a kill-cam the Shift press already skips it (any other key does). Right Shift does neither.

### Public API sketch

```cpp
// src/unbound/shell/large_scoreboard.hpp
/// \brief The large scoreboard across frames.
struct LargeScoreboardState {
    bool open = false;
    /// The Tab press now held opened or closed the board, so it does not also show the Tab board.
    bool tab_spent = false;
};

/// \brief The frame facts that close the board or end a Tab press.
struct LargeScoreboardGates {
    bool tab_held = false;
    AppMode app_mode = AppMode::k_playing;
    bool settings_open = false;
    bool loadout_screen_open = false;
    bool tutorial_dialog_open = false;
    bool match_summary_focused = false;
    bool highlight_active = false;
    bool summary_arrived = false;  ///< a new match or map summary opened its screen this frame
};

/// \brief Opens the closed board or closes the open one. `by_tab`: a Tab press did it, so
///   tab_spent becomes true; otherwise tab_spent stays.
void toggleLargeScoreboard(LargeScoreboardState& state, bool by_tab);

/// \brief Closes the board when app_mode is not k_playing or any flag of `gates` other than
///   tab_held is true, and clears tab_spent when tab_held is false. Never opens it.
void observeLargeScoreboard(LargeScoreboardState& state, LargeScoreboardGates const& gates);

// src/unbound/shell/routing.hpp
/// \brief Shift+Tab on the closed large scoreboard, Tab or Escape on the open one:
///   toggleLargeScoreboard. `by_tab` is false for Escape.
struct ToggleLargeScoreboard {
    bool by_tab = true;
};
```

`routeEventStep`'s Doxygen gains, before the kill-cam entry:

```
///   - k_large_scoreboard: with panels.large_scoreboard_open: Tab down without Alt, or Escape
///     down, ends the event, giving ToggleLargeScoreboard unless a repeat; a button press or a
///     wheel event ends it without a command (ImGui still gets it). While closed: a non-repeat
///     Tab down with Shift and without Alt or a GUI key, in play, outside the tutorial, with no
///     settings, loadout screen, focused summary, tutorial dialog or running highlight, gives
///     ToggleLargeScoreboard and ends.
```

`routeEvents`: ToggleLargeScoreboard flips `panels.large_scoreboard_open` between steps, like ToggleMatchSummary its flag.
`updateControls`: "With panels.large_scoreboard_open the fire, throw and melee-attack levels are dropped; every other level stays."
`updateCameraLook`: "no settings, loadout screen, large scoreboard or chat open" in the condition that turns the view; otherwise the motion is returned untouched, as today.
`wantsRelativeMouse`: the large scoreboard joins the list of modals that release the mouse.
`FrameLabels::large_scoreboard`: "The large scoreboard draws this frame (LargeScoreboardState::open)."
`assembleFrame`: show_scoreboard is (Tab held, not tab_spent, chat closed, or track_scoreboard) and the large board closed; the rows and spectators are filled also while the large board is open.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `frame_inputs.hpp` | `//src/unbound/shell:frame_inputs` | 43 |
| `routing.hpp` | `//src/unbound/shell:routing` | 37 |
| `cameras.hpp` (comment only) | `//src/unbound/shell:cameras` | 34 |
| `frame_assembly.hpp` | `//src/unbound/shell:frame_assembly` | 22 |
| `mouse_mode.hpp` | `//src/unbound/shell:mouse_mode` | 20 |
| `controls.hpp` | `//src/unbound/shell:controls` | 20 |
| `shell.hpp` | `//src/unbound/shell:shell` | 18 |

All inside `shell`, plus `app/main.cpp` and its BUILD deps. About 15 files, most with a few lines; about 90 coder turns.

### Derived data

None on disk. `docs/KEYS.md` changes in this plan: a row under "Hard-coded" after "Scoreboard (held)": "Large scoreboard: every column of the match-end table, live, and the spectators list; frees the mouse; movement keys keep working, fire, throw and melee are off" | "Shift+Tab opens; Tab or Escape closes; click the "Spectators" line, wheel scrolls" | "in play, watching, replay and kill-cam; not in the tutorial or on the map screen". The row on clicking the "Spectators" line gains "or the large scoreboard open". The orchestrator cuts the game version after this plan (the wire change of the first plan).

## Acceptance criteria

- Shift+Tab in play opens the board and turns relative mouse off in the same frame; Tab, Shift+Tab and Escape each close it and relative mouse is back on in first person with a body.
- Escape on the open board does not open the settings; the next Escape does.
- With the board open and mouse motion arriving every frame, the look heading and pitch do not change; after closing they do.
- With the board open, held fire, throw and melee levels are off in `ControlsOutput::levels`, and move, jet, ski and jump levels are as pressed.
- With Tab still held after opening or closing, `show_scoreboard` is false until Tab was released and pressed again.
- Alt+Shift+Tab does not open it.
- A match-end summary that arrives closes the board and draws in that frame.
- With the board open a left press gives no `SpectatorClick` and no `HudPress`, and a wheel notch no `Wheel`.
- `docs/KEYS.md` has the rows above; the runway's follow-up entry is the orchestrator's to remove.

## Test contract

- `toggleLargeScoreboard`: closed and open, `by_tab` both ways. `observeLargeScoreboard`: each gate alone closes it; none keeps it open; `tab_held` true keeps `tab_spent`, false clears it; a closed board stays closed whatever the gates.
- `routeEventStep` / `routeEvents`: Shift+Tab opens; Tab without Shift does not and still reaches the later stages; repeat; Alt or GUI held; each forbidden context alone (map screen, connecting, tutorial session, settings, loadout screen, focused summary, dialog, highlight); allowed while spectating, in a replay and in a kill-cam; open: Tab, Shift+Tab, Escape, their repeats, button press, wheel, button release, a movement key; the chat field open over the board keeps its Tab and Escape.
- `updateControls`: the three levels dropped with the flag, every other level kept, nothing dropped without it.
- `updateCameraLook`: motion with the flag leaves heading and pitch and is returned whole; without it the view turns.
- `wantsRelativeMouse`: false with the flag in each view and for a spectator holding the look button.
- `assembleFrame`: rows and spectators filled with the board open and `show_scoreboard` false; `tab_spent`; a camera track with the board open and closed.
- Smoke (`stepShell`): a living body in first person, Shift+Tab, fire and forward held for some frames, Tab released, Escape; check the relative mouse, the levels and the labels along the way; then a summary arriving over an open board.
- Not to test: drawing (second plan), the hop from Left Shift.

## Playtest steps

- P-HUD-68 Large scoreboard in play (`./play --host`, default mode and map, `bots 6`, you on a team; a second client `./play --connect 127.0.0.1` that spectates (8 on the spawn screen); 3D, first person, 1280x720, then 1920x1080):
  - Ski down a slope, press Shift+Tab, keep skiing and jetting for ten seconds, then press Tab. Correct: the board appears at once with a cursor, the suit moves on under your keys, the view holds still, no weapon fires on a click; after Tab the mouse turns the view again without a jump. Wrong: the suit stops, the view turns with the cursor or snaps on closing, a click fires. Over-corrected: the right mouse button no longer jets.
  - Read the board while moving. Correct: the numbers are easy to read, and you still see enough of the world to steer. Wrong: the text drowns in the picture, or the board hides everything.
  - Click "Spectators", close, hold Tab. Correct: the group is open on the small board as well.

The orchestrator adjusts P-HUD-67's third bullet when this lands: the group can now be closed in play on the large board.

## Sequencing

1. `large_scoreboard.hpp` and its target; `PanelFlags::large_scoreboard_open`; `MouseOwners::large_scoreboard_open`.
2. Routing stage and command; `followPanelCommand`.
3. `updateControls`; `updateCameraLook`; `AssemblyContext` and `assembleFrame`.
4. `stepShell`: state, command, `observeLargeScoreboard`, gates, `FrameLabels`.
5. `main.cpp` draws it; KEYS.md.

Every step builds; the board is reachable from step 5 on. Not in parallel with another plan that edits `routing.*` or `shell.*`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; none has a real precondition.
- [x] No tuning numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the step they change.
- [x] P-HUD-68 is free; issue IDs exist; no "with tests" in coder steps.
- [x] No new edge between modules; no include cycle.
- [x] Blast radius filled in; everything lies in `shell` and `app/main.cpp`.
- [x] Simulation invariants hold: no simulation code.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
