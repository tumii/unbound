# PLAN-quit-flow: quitting the game and the panel, and the tutorial's end

Status: draft (cluster from the 10-28 playtest; needs its own planning session)
Pair: normal (expected)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "tutorial flag completed not set -> how do we quit the tutorial anyway? or the game for that matter, there is no "close game" -> should be a button in ESC menu" and "tutorial shall get a popup message once it is done, asking to roam on or quit, that is where the completed flag should be set"
Concept sources: to find in guidance/unbound - menus.csv (quit/exit rows) in the session.
Owner of the plan: planner + developer.

## Goal (draft)

A player can always leave: the game has a Quit in the Escape menu, the tutorial ends with a "roam on / quit" popup that records completion, and the browser panel has a quit control players actually find. Quitting the game lands in the browser panel, never in a dead or disconnected tab.

## Decided so far (with the developer, 10-29)

- Quit from the game (Escape menu "Quit game", and the tutorial completion popup's Quit) exits the game process and ends in the browser panel. The Escape-menu Quit asks for confirmation first; the completion popup's Quit does not.
- `tutorial_completed` is set when the completion popup appears (both of its answers keep it set).
- The panel's existing quit (bottom of the page) was not found by testers. The developer proposes a red X to the right of the nameplate that shuts down the panel backend and closes or blanks the tab.

## Facts found in planning

- Panel lifecycle (`serve/config_server.hpp` `servePanel`, `POST /start`): every start is an independent child; the panel keeps serving until its quit action (`POST /start` body "quit") or a broken socket. Closing the tab stops nothing: neither the panel process nor any game, host or server it started.
- A game not started by the panel: a bare `./play` with `active.cfg` (or `--play`, `--host`, `--connect`) and the first-launch tutorial auto-start (`app/main.cpp` ~570) run without any panel. "End in the browser" then means spawning a `--configure` child the way the HUD tab's "Edit in browser" does (`app/main.cpp` `self_path`). The game does not know today whether a panel launched it; that needs deciding (a CLI flag on the child, a probe of the panel port, or always spawning a new one).
- Browsers refuse `window.close()` on tabs that a script did not open (the OS opened the panel tab), so "close the tab" can only become "show a 'panel closed, you can close this tab' page".
- Tutorial end today: `tutorial/director` enters `k_done` after `k_capture`; `TutorialShell::update` raises `write_completion` once (`tutorial/shell_state.cpp` ~85); `app/tutorial_front.cpp` ~76 writes `tutorial_completed = 1` and saves the player domain only when the run has its own config set (`m_config_name`). The playtest's "flag not set" is most likely the course not being finished; confirm in the session whether a run without its own set (default config) is the case to fix.
- Popups: `ui::TutorialPopup` and `TutorialPopupKind` have title and body only, with dismiss after `k_tutorial_popup_min_open_ns`. A two-button popup is new UI.
- Escape menu: `app/config_menu.{hpp,cpp}` `drawConfigMenu` (buttons "save as", "Save", "Open loadout screen", ...).

## Open questions

- How does a quitting game find or open the panel: flag from the launcher, probe, or always spawn?
- Panel quit control: the red X beside the nameplate, what it shows after shutdown, and whether it also stops children it started (a dedicated server started from the panel keeps running today; ISSUE 26-08-04-06 tracks a server status tab).
- Completion popup: wording, and whether "roam on" changes anything (free play is the `k_done` unlock set already).
- Does Quit in a hosted session warn that joiners will be dropped?
- Must land after PLAN-tutorial-course-tweaks (shared `tutorial_front`, `director`).
