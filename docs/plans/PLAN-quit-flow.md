# PLAN-quit-flow: quitting the game and the panel, and the tutorial's end

Status: in-progress
Pair: normal
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "tutorial flag completed not set -> how do we quit the tutorial anyway? or the game for that matter, there is no "close game" -> should be a button in ESC menu" and "tutorial shall get a popup message once it is done, asking to roam on or quit, that is where the completed flag should be set"
Concept sources: guidance/unbound - menus.csv row "why web-based?,convenience... first draft of available tabs and content below" (the browser is the front door the player returns to); guidance/unbound - progression.csv row "core tutorials,"all core mechanics (skiing, jetting, inheritance) have dedicated core tutorials that are (kind-of) obligatory ..."" (completion unlocks play). menus.csv has no quit or exit row; no `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The player can always leave. The Escape menu gets a confirmed "Quit game". The finished tutorial asks "Roam on / Quit". The browser panel gets a visible red X that shuts the panel down along with every game and server it started. The panel tab also stops overwriting what a game wrote to disk; that stale save is why the playtest saw `tutorial_completed` "not set" and Play still locked after finishing the course. TARGET.md "Browser-served front end" makes the panel the launcher, so a game the panel launched has to hand control back to an up-to-date panel, and closing the panel has to stop what it started.

## Scope

- In:
  - Escape menu (`app/config_menu`): a "Quit game" button and a confirm modal. "Quit" ends the process through the normal shutdown path; "Cancel" closes the modal. In a `--host` session the confirm has an extra line about joiners being dropped.
  - Tutorial completion popup: a new popup kind raised when the course completes (entering `k_done`), with the buttons "Roam on" (dismiss) and "Quit" (end the process). The completion write already happens on the frame the popup first shows; this plan pins that order and keeps it.
  - Panel red X (`panel-quit`) right of the nameplate. It asks first via `confirm()`, then posts the existing quit and shows a "closed" page. The bottom "quit panel" button is removed.
  - The panel tracks every child it launches (`/start` local, host, connect, serve, tutorial, replay) and stops them all when `servePanel` returns.
  - Panel refresh on focus: when the tab becomes visible or gains focus, a page with no unsaved domain edits reloads its config state from disk. A page with unsaved edits only takes `tutorial_completed` upward from disk.
- Out (non-goals; do not add):
  - Spawning a panel from a quitting game. A game launched from the terminal returns to the terminal: Quit only ends the process, everywhere.
  - Any change to the window close button, which still ends the process without a confirm.
  - Stopping single children, a server status tab, or restarting children (ISSUE 26-08-04-06's remaining scope).
  - Handling the panel process being killed by a signal or by closing its console: children survive that, as today.
  - A warning about unsaved settings on Quit.
  - Changes to the `k_done` checklist message, the name dialog or the "session only" path when the run has no config set.

## Current state

- Panel: `src/unbound/serve/config_server.{hpp,cpp}` `ConfigServer::servePanel`. `POST /start` "quit" answers "panel closed\n" and returns from `servePanel`; every other start goes to the `launch` callback. Page `serve/config_page/config_page.html`:
  - top bar `#topbar` = `nav-home`, `#sections`, `player-plate`, `player-menu`;
  - bottom `#actions` holds `<button class="small" onclick="quitPanel()">quit panel</button>`;
  - `quitPanel()` posts quit and replaces the body with `<h1>panel closed.</h1>`;
  - `start(mode)` calls `save()` first, and `save()` POSTs `/configs/active` and the whole in-memory `/config` blob;
  - `load()` (line ~1275) fetches schema, config and active selection, builds every form, the cfg bars, the crosshair editor (`loadCrosshairSelectors`, `loadCrosshairsList`, `crosshairLoad('default')`, `renderCrosshairCfgBar`, `setupCrosshairPreviewClick`), the loadouts tab and `hookTutorialLock()`;
  - per-domain dirty state is `serializeDomain(d) !== loadedText[d]`;
  - the Play lock is `refreshPlayButtons()`, reading the field `#k_tutorial_completed`.
- The stale-page defect: the page reads `tutorial_completed = 0` when it opens. A tutorial child writes 1 into the player set (`app/tutorial_front.cpp` `update`, `write_completion`), but the open tab never re-reads it. Play stays locked, and the next start or Save POSTs 0 back over the child's 1. The same holds for any domain a child saves (Escape-menu Save, the tutorial's key save, a new player set and `active.cfg` from the name dialog).
- Launcher: `src/unbound/app/main.cpp` `--configure` branch (~line 420) passes `launchGameProcess(self_path, action)` (`app/launch.hpp`) as the callback. That calls `platform::spawnSelf`, which on POSIX sets `SIGCHLD` to `SIG_IGN` once (`process_posix.cpp` `ignoreChildExits`), so children are reaped by the kernel and their pids are not held. Nothing tracks or stops children. `runAndWait` (model shots) resets `SIGCHLD` to the default for its call and then restores it; that is ISSUE 26-10-18-06.
- Tutorial end: `tutorial/steps.hpp` row `Phase::k_done` (no `popup`). `TutorialDirector` raises a row's `Step::popup` on entering it (`director.cpp` ~199) and fills its title and body in `popupFor` (`director.cpp` ~77, a `switch` over every kind). Entering `k_done` sets `view().completed`. `TutorialShell::update` (`tutorial/shell_state.{hpp,cpp}`) fires `write_completion` on the first call that reports `completed`. Popups go through `currentPopup`, `popupDismissible` (`ui::k_tutorial_popup_min_open_ns`) and `ShellEvents::popup_dismissed`. `app/tutorial_front.cpp` applies `write_completion` (sets the field, saves the player domain to `m_config_name`). `app/shell_panels` `drawTutorialPopup` draws one "Got it" button (Enter while dismissible). `ui/tutorial_view.hpp`: `TutorialPopupKind` (8 kinds, last `k_boom_blaster`), `k_tutorial_popup_kind_count = 8`.
- Escape menu: `app/config_menu.{hpp,cpp}` `ConfigMenuState`, `openConfigMenu`, `drawConfigMenu(menu, config, hud_errors, out_open_hud_browser, out_open_loadout_screen, time_scale, time_scale_allowed)`. The window is "Settings (Esc to close)", with the Save button and its wrapped text, then the "advanced options" checkbox, then the sections. main.cpp ~1466 calls it, and the main loop ends on `running = false`. Escape opens the menu even over a tutorial dialog (P-MOD-12).
- STATUS: "Browser panel" (line ~168), "Menus" (~160), "Tutorial" (~105). Issues touched: ISSUE 26-08-04-06 (server status tab; this plan delivers "track children" and "stop all on panel quit"; the orchestrator rewrites it to the remaining scope), ISSUE 26-10-18-06 (zombies; see Design, stays open, and the orchestrator rewrites it), ISSUE 26-10-28-03 (no JS parse; the page tests stay substring checks).

## Design

### Modules and edges

`platform` (process), `app` (launch, config_menu, shell_panels, tutorial_front, main.cpp), `serve` (page and the doc block in `config_server.hpp`; no C++ behaviour change), `ui` (tutorial_view), `tutorial` (steps, director, shell_state). No new dependency edge: `app:launch -> platform:process` and `tutorial -> ui` exist already. No sim, wire, map-format or thread change. Every change is on the main thread or the panel's serving thread.

### Child tracking (platform, app)

- New `platform::TrackedChild` and `platform::spawnTracked` in `process.hpp`, with both OS arms. On POSIX `spawnTracked` never touches `SIGCHLD`. The child stays the caller's own until `running()` or `kill()` reaps it, so its pid cannot be reused while tracked. On Windows the object keeps the `hProcess` handle from `CreateProcessW`, created with the same flags as `spawnSelf` (`CREATE_NEW_CONSOLE | CREATE_NEW_PROCESS_GROUP`, no inherited handles), and closes it in the destructor.
- `app/launch.hpp`: the pure `launchArgs(action)` (the argv that `launchGameProcess` builds today, verbatim per mode) and `PanelChildren` (a vector of `TrackedChild`; `launch`, `runningCount`, `stopAll`). `launchGameProcess` is deleted. Its status strings move unchanged to `PanelChildren::launch`.
- main.cpp `--configure` branch: one `PanelChildren panel_children;`. The launch callback is `panel_children.launch(self_path, action)`. Right after `servePanel` returns (quit or broken socket) it calls `panel_children.stopAll(app::k_panel_child_stop_grace)`, then `return 0`. The quit response reaches the browser before the stop starts, because `servePanel` sends it before returning.
- The panel never calls `spawnSelf` any more, so its `SIGCHLD` stays at the default. A child that exits stays a zombie until the next `launch` or `runningCount` sweep, or until `stopAll`. ISSUE 26-10-18-06 is not closed by this plan; the orchestrator rewrites its text to this behaviour. The game process's own `spawnSelf` (HUD "Edit in browser") is unchanged.
- `k_panel_child_stop_grace = 2000 ms` (engineering choice): SDL turns SIGTERM into `SDL_EVENT_QUIT`, a client shuts down well within it, and it bounds how long the panel takes to exit. On Windows `terminate` is already a hard `TerminateProcess(h, 1)`.

### Panel page (serve)

- Top bar: `<button id="panel-quit" class="panel-quit" title="quit panel" aria-label="quit panel" onclick="quitPanel()">`, placed directly after `player-plate` and before `player-menu`. Its only content is one inline `<svg aria-hidden="true">` drawing an X as two strokes in `#ff4d4d`, the page's existing warning red. The button has no text. `player-menu` keeps `right:0` against the header.
- `#actions` loses the "quit panel" button.
- `quitPanel()`: `if (!confirm('Quit the panel? This also closes every game and server started from it.')) return;`, then `POST /start` "quit", then `document.body.innerHTML = '<h1>Panel closed.</h1><p>You can close this tab.</p>'`. Browsers refuse `window.close()` on a tab no script opened, so the tab is blanked, not closed.
- Split `load()` into:
  - `loadConfigState()`: schema, `/config`, forms, HUD preview setup, `/configs/active`, `loadedText`, `loadConfigsList`, cfg bars, `loadLoadoutTables`, `renderLoadoutsTab`, `hookTutorialLock`;
  - `loadCrosshairEditor()`: the five crosshair calls.
  
  Page start runs both. Every existing caller of `load()` keeps today's behaviour by calling both. That includes `savePlayerEdit`.
- `refreshFromDisk()`, bound to `document` `visibilitychange` (only when `document.visibilityState === 'visible'`) and to `window` `focus`. It does nothing while `#setup-wizard` has class `open` or while a previous refresh is still running (`refreshInFlight`):
  - all nine domains clean (`serializeDomain(d) === loadedText[d]` for every `d` in `domains`): `await loadConfigState(); await loadPlayers();`;
  - otherwise: `GET /configs/player/<activeSelection.player>`. When that text has `tutorial_completed = 1` and `values.tutorial_completed !== '1'`, set `values.tutorial_completed = '1'` and the field `#k_tutorial_completed` to 1, then `refreshPlayButtons()`. A 0 on disk never lowers a 1 on the page. Then `await loadPlayers();`.
  - The crosshair editor is never reloaded by a refresh.

### Tutorial completion popup (ui, tutorial, app)

- `ui::TutorialPopupKind::k_complete` is appended after `k_boom_blaster`, and `k_tutorial_popup_kind_count` becomes 9.
- `ui::tutorialPopupOffersQuit(kind)` is true only for `k_complete`.
- `steps.hpp` row `Phase::k_done` gets `.popup = ui::TutorialPopupKind::k_complete`.
- `popupFor(k_complete)`:
  - title "TUTORIAL COMPLETE";
  - body "You brought the flag home -- free play is unlocked. Roam on to keep practising on this map, or quit the game. Quit is also in the Escape menu." (`ui::TutorialKeyNames` has no menu-key field, so the body names no key; the text still goes through `substituteKeyNames` like every popup).
- Entering `k_done` sets `completed` and raises the popup in the same `afterTick`, so the first view that reports `completed` also reports the popup, and `write_completion` fires on that update. If an earlier popup is still queued, the completion popup shows after it, and the write has already happened by then. Either way the flag is written no later than the frame the popup first shows, and both answers keep it set.
- `ShellEvents::popup_quit`, `TutorialShellActions::quit_game`: see the API sketch.
- `app::drawTutorialPopup` returns `TutorialPopupChoice`.
  - For a kind with `!tutorialPopupOffersQuit`: one "Got it" button, as today.
  - For `k_complete`: "Roam on" and "Quit" on one row, both disabled while not dismissible. Enter while dismissible counts as "Roam on".
- `TutorialFrontEnd::update` returns `TutorialFrameResult{rebind, quit_game}`. main.cpp re-applies bindings on `rebind` as today and sets `running = false` on `quit_game`.

### Escape menu Quit (app)

- `ConfigMenuState` gains `bool hosting = false;` (set once by main.cpp before the loop: `config_menu.hosting = net.mode == NetMode::k_host;`) and `bool quit_confirm_open = false;`. `openConfigMenu` resets `quit_confirm_open` and keeps `hosting`.
- `drawConfigMenu` gains a last parameter, `bool* out_quit_game`. A "Quit game" button sits on its own row directly under the Save row and its wrapped text, above "advanced options". It is drawn with a red button colour (`ImGuiCol_Button` 0.55, 0.12, 0.12, hover 0.70, 0.16, 0.16; engineering choice, the same red family as the panel's X). A click sets `quit_confirm_open`.
- While `quit_confirm_open` and the menu is open, a modal "Quit game" shows `quitConfirmText(menu->hosting)` with the buttons "Quit" and "Cancel". "Quit" sets `*out_quit_game = true` for that frame; "Cancel" clears `quit_confirm_open`. Closing the menu (Escape or the window X) drops the modal with it, because `openConfigMenu` resets the flag on the next open.
- main.cpp: `if (quit_game) running = false;`. The exit takes the same path as the window close button. A joined client disconnects as it does on window close. A host drops its joiners. A replay just ends.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_panel_child_stop_grace` | 2000 ms | engineering choice (above) | `app/launch.hpp` |
| `TrackedChild` stop poll | 5 ms | same as `runAndWait`'s poll | `platform/process_*.cpp` (private) |
| `k_tutorial_popup_kind_count` | 9 | enum size | `ui/tutorial_view.hpp` |
| popup min-open | `ui::k_tutorial_popup_min_open_ns` (unchanged) | existing engineering choice | `ui/tutorial_view.hpp` |
| X and button reds | `#ff4d4d`; ImGui 0.55/0.12/0.12 | page's existing warning red; engineering choice | page CSS; `config_menu.cpp` |

KEYS.md impact (orchestrator): Enter on the completion popup takes "Roam on". No new binding.

### Public API sketch

```cpp
// src/unbound/platform/process.hpp
/// \brief A child process started by spawnTracked that this process still owns: it can be polled
///   and stopped, and its pid is never reused while this object exists.
/// \detail Move-only (copy deleted; a moved-from object reports running() false and stops nothing).
///   Destroying it neither stops nor waits for the child: on Windows the process handle is closed,
///   on POSIX an exited child that was never reaped stays a zombie until this process exits.
class TrackedChild {
   public:
    TrackedChild(TrackedChild&& other) noexcept;
    TrackedChild& operator=(TrackedChild&& other) noexcept;
    TrackedChild(TrackedChild const&) = delete;
    TrackedChild& operator=(TrackedChild const&) = delete;
    ~TrackedChild();

    /// \brief The child's process id as spawnTracked reported it.
    [[nodiscard]] std::uint64_t pid() const;

    /// \brief True while the child has not exited.
    /// \detail POSIX: waitpid(pid, WNOHANG); the first call that sees the exit reaps the child,
    ///   that call and every later one return false (an ECHILD answer also counts as exited).
    ///   Windows: the process handle is not yet signalled. Non-blocking.
    [[nodiscard]] bool running();

    /// \brief Asks the child to stop; returns at once. No-op when !running().
    /// \detail POSIX: SIGTERM (an SDL client turns it into a quit and exits cleanly; a child may
    ///   ignore it). Windows: TerminateProcess(handle, 1), a hard stop.
    void terminate();

    /// \brief Stops the child for certain and reaps it; afterwards running() is false.
    /// \detail No-op when !running(). POSIX: SIGKILL, then a blocking waitpid. Windows:
    ///   TerminateProcess(handle, 1), then a wait for the handle.
    void kill();

   private:
    // pid, OS handle (Windows), reaped flag: implementation-defined.
};

/// \brief Runs `exe_path` with `args` as argv[1..] as a child this process keeps track of; the
///   tracked counterpart of spawnSelf (same Windows creation flags and command line).
/// \pre POSIX: spawnSelf has not been called in this process (it sets SIGCHLD to SIG_IGN, after
///   which the kernel reaps children itself and a tracked pid may be reused). spawnTracked itself
///   never changes the SIGCHLD disposition.
/// \return The tracked child, or nullopt when it could not be started (missing or
///   non-executable file).
[[nodiscard]] std::optional<TrackedChild> spawnTracked(std::string const& exe_path,
                                                       std::vector<std::string> const& args);
```

```cpp
// src/unbound/app/launch.hpp
/// \brief How long PanelChildren::stopAll waits after terminate before it kills what still runs.
inline constexpr std::chrono::milliseconds k_panel_child_stop_grace{2'000};

/// \brief The argv after the executable that a panel start action launches. Pure.
/// \detail k_local {"--play"}; k_host {"--host"}; k_serve {"--serve"}; k_tutorial {"--tutorial"};
///   k_connect {"--connect", <ip>} when `action.address` has no ':', else {"--connect", <text
///   before the last ':'>, "--port", <text after it>}; k_replay {"--replay", <dir>/<replay_file>}
///   with <dir> = platform::resolveRuntimePath("replays") made absolute (left as resolved when
///   that fails). The replay file name is not validated here (the panel does that first).
[[nodiscard]] std::vector<std::string> launchArgs(unbound::StartAction const& action);

/// \brief Every child the configure panel launched, so the panel can stop them when it quits.
class PanelChildren {
   public:
    /// \brief Spawns `self_path` with launchArgs(action) through platform::spawnTracked and keeps
    ///   the child; first drops (reaps) every kept child that is no longer running.
    /// \return The browser's status line: "launch failed" when the spawn fails (nothing kept),
    ///   "watching <action.replay_file>" for k_replay, else "launched <launchArgs joined by ' '>
    ///   (pid <pid>)".
    /// \pre POSIX: platform::spawnSelf is never called in this process (spawnTracked's \pre).
    [[nodiscard]] std::string launch(std::string const& self_path,
                                     unbound::StartAction const& action);

    /// \brief How many kept children are still running; drops (reaps) the exited ones.
    [[nodiscard]] std::size_t runningCount();

    /// \brief Stops every kept child: terminate() on each running one, then polls until none runs
    ///   or `grace` has passed since the first terminate, then kill() on each still running.
    /// \detail Returns after at most about `grace` plus the kills' reaps. Afterwards
    ///   runningCount() == 0 and nothing is kept. With no running child it returns at once.
    void stopAll(std::chrono::milliseconds grace);

   private:
    std::vector<platform::TrackedChild> m_children;
};
// launchGameProcess is removed.
```

```cpp
// src/unbound/serve/config_server.hpp, endpoint doc block (GET / and POST /start entries), added text:
//   GET  /  ... Navigation: the top bar `topbar` holds, in this order, `nav-home`, the five section
//            buttons, `player-plate`, then the button `panel-quit` (title and aria-label
//            "quit panel"; its only content is one inline <svg> with aria-hidden="true", no text).
//            `panel-quit` occurs once, inside `topbar`; the `actions` element holds no quit
//            control. Clicking it asks confirm() with the text "Quit the panel? This also closes
//            every game and server started from it." and only on OK posts "quit" to /start, then
//            replaces the page body with "Panel closed." and "You can close this tab.".
//            Refresh: on a `visibilitychange` to visible and on window `focus` (not while the
//            setup wizard is open, never two at once) the page re-reads its state from disk: with
//            no unsaved domain edits, the config, active selection, cfg bars, loadouts tab, Play
//            lock and nameplate (the crosshair editor is not reloaded); with unsaved edits only
//            the active player set's tutorial_completed, taken when it reads 1 and never lowering
//            a 1, plus the nameplate.
//   POST /start  ... body "quit" answers "panel closed\n" and servePanel returns (main.cpp then
//            stops every child the panel launched, app::PanelChildren::stopAll).
```

```cpp
// src/unbound/ui/tutorial_view.hpp
enum class TutorialPopupKind : std::uint8_t {
    // ... k_shield .. k_boom_blaster unchanged ...
    /// The course's end, raised on entering tutorial::Phase::k_done; titled "TUTORIAL COMPLETE";
    /// offers "Roam on" and "Quit" (tutorialPopupOffersQuit).
    k_complete
};
inline constexpr std::size_t k_tutorial_popup_kind_count = 9;

/// \brief Whether the popup of `kind` offers a Quit answer beside its dismiss: true for
///   k_complete only. Pure.
[[nodiscard]] constexpr bool tutorialPopupOffersQuit(TutorialPopupKind kind);
```

```cpp
// src/unbound/tutorial/shell_state.hpp
struct ShellEvents {
    // ... unchanged ...
    /// The player pressed "Quit" on the popup this frame. Taken only while the current popup's
    /// kind offers quit (ui::tutorialPopupOffersQuit) and popupDismissible(); otherwise ignored.
    bool popup_quit = false;
};

struct TutorialShellActions {
    // ... unchanged ...
    /// Set on the one call a popup_quit is taken: main.cpp ends the process. The popup's kind
    /// counts as dismissed from that call on.
    bool quit_game = false;
};

/// TutorialShell::update \detail, added: a taken `popup_quit` marks the current popup's kind
///   dismissed (as a taken popup_dismissed does) and sets quit_game; when popup_quit and
///   popup_dismissed arrive in the same call and the quit is taken, the quit is what happens
///   (quit_game set, kind dismissed once). An ignored popup_quit (no popup, a kind that does not
///   offer quit, before the min-open time, outside the tutorial) changes nothing. write_completion
///   is decided in the same call before quit_game, so a call that fires both reports both.
///   The k_complete popup is in the same view as the first `completed`, so write_completion fires
///   no later than the first update that reports that popup.
```

```cpp
// src/unbound/tutorial/director.hpp, TutorialDirector detail, added: entering k_done raises
//   ui::TutorialPopupKind::k_complete (its Step::popup) in the same afterTick that sets
//   view().completed; its title is "TUTORIAL COMPLETE" and its body names free play, roaming on
//   and quitting, with key names substituted like the other popups.
```

```cpp
// src/unbound/app/shell_panels.hpp
/// \brief What the player answered on a tutorial popup this frame.
enum class TutorialPopupChoice { k_none, k_dismiss, k_quit };

/// \brief Submits the centred, auto-sized popup: `popup.title`, the body wrapped at 520 px, then
///   "Got it" -- or, when ui::tutorialPopupOffersQuit(popup.kind), "Roam on" and "Quit" on one
///   row; every button disabled while `dismissible` is false.
/// \detail k_dismiss on the frame "Got it" or "Roam on" is clicked, or Enter is pressed while
///   `dismissible`; k_quit on the frame "Quit" is clicked while `dismissible`; else k_none. The
///   caller draws drawModalDim() first. ImGui; not unit-tested.
/// \pre window_width > 0 && window_height > 0.
TutorialPopupChoice drawTutorialPopup(ui::TutorialPopup const& popup, bool dismissible,
                                      int window_width, int window_height);
```

```cpp
// src/unbound/app/tutorial_front.hpp
/// \brief What main.cpp must do after TutorialFrontEnd::update.
struct TutorialFrameResult {
    bool rebind = false;     ///< install_player_config fired: re-apply the bindings
    bool quit_game = false;  ///< the completion popup's Quit was taken: end the process
};

/// \brief One frame (unchanged detail), plus: the last drawDialogs' Quit is forwarded as
///   ShellEvents::popup_quit (consumed once); write_completion is applied (field set, player
///   domain saved to the run's config set) before this call returns, so a quit never skips it.
/// \return rebind iff install_player_config fired this frame; quit_game iff the shell's
///   quit_game fired this frame.
/// \pre begin returned no problem; `config` non-null.
[[nodiscard]] TutorialFrameResult update(SessionView const& view, TutorialFrameFacts const& facts,
                                         std::string const& config_dir, GameConfig* config);
```

```cpp
// src/unbound/app/config_menu.hpp
struct ConfigMenuState {
    // ... unchanged ...
    bool hosting = false;            ///< this process hosts joiners (--host); set once by main.cpp
    bool quit_confirm_open = false;  ///< the "Quit game" confirm is up; openConfigMenu clears it
};

/// \brief The quit confirm's text: "Quit the game?" when !hosting; "Quit the game?\nPlayers
///   connected to you will be dropped." when hosting. Pure.
[[nodiscard]] std::string quitConfirmText(bool hosting);

/// \brief openConfigMenu (unchanged detail), plus: clears quit_confirm_open; hosting is kept.
void openConfigMenu(ConfigMenuState* menu, std::string const& config_dir);

/// \brief drawConfigMenu (unchanged detail), plus: a red "Quit game" button on its own row under
///   the Save row opens a modal "Quit game" with quitConfirmText(menu->hosting), "Quit" and
///   "Cancel". `*out_quit_game` is set true on the frame "Quit" is clicked and false on every
///   other call (including while closed); "Cancel" closes the modal, nothing else changes.
/// \pre out_open_hud_browser, out_open_loadout_screen, time_scale and out_quit_game non-null.
bool drawConfigMenu(ConfigMenuState* menu, GameConfig* config,
                    std::vector<render::HudParseError> const& hud_errors,
                    bool* out_open_hud_browser, bool* out_open_loadout_screen,
                    TimeScale* time_scale, bool time_scale_allowed, bool* out_quit_game);
```

## Acceptance criteria

1. The Escape menu shows "Quit game" in every session kind (local, `--play`, `--host`, `--connect`, `--replay`, tutorial, also with a tutorial dialog open), in the 2D and 3D backends, readable and unclipped at 1280x720 and 1920x1080.
2. "Quit game" opens a confirm. "Cancel" returns to the menu with the session still running; "Quit" ends the process with exit code 0 through the same shutdown as the window close button.
3. In a `--host` session the confirm reads "Quit the game?" plus "Players connected to you will be dropped."; in every other session kind only "Quit the game?".
4. A game started from the terminal that quits leaves only the terminal: no panel process is spawned and no browser tab opens. A game started from the panel ends, and the panel tab stays usable.
5. Finishing the course (capture at `k_capture`) shows the "TUTORIAL COMPLETE" popup with "Roam on" and "Quit", both disabled for the popup min-open time, in 2D and 3D, at 1280x720 and 1920x1080.
6. `tutorial_completed = 1` is in the run's player set on disk no later than the frame the completion popup first shows, whichever button is pressed later.
7. "Roam on" (or Enter) closes the popup for the rest of the run and play continues with the `k_done` unlock set. "Quit" ends the process.
8. Every other tutorial popup still shows only "Got it", with unchanged behaviour.
9. The panel top bar shows a red X directly right of the nameplate, at 1280x720 and 1920x1080, in every section. The bottom "quit panel" button is gone.
10. Clicking the X asks for confirmation. Cancel leaves the panel and its children running. OK shows "Panel closed. You can close this tab.", the panel process exits, and every game, host, server, tutorial and replay it launched that still runs is stopped within about `k_panel_child_stop_grace` plus the kills.
11. After a panel-launched tutorial completes and the player returns to the tab, the Play buttons are unlocked without a manual reload. A following start or Save does not write `tutorial_completed = 0` back.
12. With unsaved edits on the page, returning to the tab keeps the edits and still takes `tutorial_completed` 1 from disk.
13. A model render still works after games were launched (no regression of `/model_view`).
14. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests from the headers above and the served page; nothing here pins tuning values.

- `platform::spawnTracked` / `TrackedChild` (Linux test, beside `process_test.cc`; `target_compatible_with` linux as today):
  - a missing executable gives nullopt;
  - a short child (`/bin/true`): `running()` turns false within a bounded wait, and stays false on later calls;
  - a long child (`/bin/sleep 30`): `running()` true; `terminate()` makes it false within a bounded wait;
  - a child that ignores SIGTERM (`/bin/sh -c 'trap "" TERM; sleep 30'`): still running shortly after `terminate()`; after `kill()`, `running()` is false at once;
  - `terminate()` and `kill()` on an exited child do nothing;
  - a moved-from object reports `running()` false, and the moved-to object tracks the child;
  - `pid()` is positive.
  - Do not test the 5 ms poll or the SIGCHLD disposition directly.
- `app::launchArgs`: one case per `StartAction::Mode`. Connect with and without a port, plus an IPv6-looking address, where the last-colon split is the contract. For a replay, the last argument ends in "/" + the file name and is absolute.
- `app::PanelChildren` (Linux, a TEST_TMPDIR shell script as `self_path`, like `launch_test.cc`):
  - a missing `self_path` gives "launch failed" and `runningCount() == 0`;
  - two launches of a sleeping script give `runningCount() == 2`, and the statuses start "launched --play" / "launched --serve" and end with "(pid <n>)";
  - k_replay status is "watching <file>";
  - `stopAll(grace)` leaves `runningCount() == 0` and returns within a bound relative to `grace`, both for a script that exits on SIGTERM and for one that traps it (the latter takes at least `grace`);
  - a script that exits by itself is dropped by the next `runningCount()`.
  - Do not assert `k_panel_child_stop_grace`'s value.
- `ui::tutorialPopupOffersQuit`: true for `k_complete`, false for every other kind (iterate to `k_tutorial_popup_kind_count`). Do not assert the count's value.
- `TutorialDirector`: driving a run to `k_done` gives the first view with `completed` that also has `popup` of kind `k_complete`, with a non-empty title and body. No earlier phase raises `k_complete`.
- `TutorialShell::update`:
  - outside the tutorial: `popup_quit` gives no action;
  - a `k_complete` popup: `popup_quit` before min-open is ignored (popup stays, `quit_game` false); at or after min-open it is taken (`quit_game` true once, `currentPopup()` nullopt, `appState().popups_dismissed` for `k_complete` true);
  - `popup_quit` on a non-quit kind (e.g. `k_shield`) at or after min-open is ignored, and that popup stays;
  - `popup_quit` and `popup_dismissed` together on `k_complete`: `quit_game` true;
  - a view that is `completed` with the `k_complete` popup: `write_completion` true on that first call;
  - `popup_dismissed` on `k_complete` at or after min-open: dismissed, `quit_game` false.
  - Boundary: exactly `k_tutorial_popup_min_open_ns` after first sight counts as dismissible (relation to the constant, not its value).
- `app::quitConfirmText`: both classes, exact strings (documented UI text); the hosting text starts with the non-hosting text.
- `app::openConfigMenu`: clears `quit_confirm_open` and keeps `hosting`.
- Served page (`config_server_test.cc`, substring and order checks on `GET /`):
  - `id="panel-quit"` occurs exactly once, after `id="player-plate"` and before `</header>`;
  - its tag carries `aria-label="quit panel"` and `title="quit panel"`;
  - the `actions` element contains no `quitPanel(` call;
  - the page contains the confirm text and "You can close this tab.";
  - the page contains a `visibilitychange` listener;
  - no duplicate ids (the existing check covers the new SVG).
  - The refresh logic itself is not testable without a JS engine (ISSUE 26-10-28-03); playtest covers it.
- Not tested: ImGui drawing (`drawConfigMenu`, `drawTutorialPopup`), button colours, popup body wording beyond non-empty, the grace and poll values.
- Smoke scenario (one test, Linux): a `ConfigServer(0)` serves on a thread with `PanelChildren::launch` and a sleeping script as `self_path`. `POST /start local` answers "launched --play (pid n)". `POST /start serve` answers "launched --serve ...". `runningCount() == 2`. `POST /start quit` answers "panel closed" and `servePanel` returns; the thread joins. `stopAll(k_panel_child_stop_grace)` leaves `runningCount() == 0`.

## Playtest steps

The orchestrator copies these as `P-CFG-<NN>` (panel) and `P-MOD-<NN>` (tutorial and menu).

- Escape Quit (`./play`, local, 3D, at 1280x720 and 1920x1080; then `./play --host`; then `--connect` to that host from a second instance; then `./play --tutorial` with the WELCOME dialog open):
  - Escape shows a red "Quit game" under Save.
  - Click: the confirm reads "Quit the game?" (host: plus "Players connected to you will be dropped.").
  - Cancel returns to the menu with the game running. Quit closes the window and the terminal prompt returns; no browser tab opens.
  - On the host, the joiner sees the host end the session.
  - Wrong: no confirm, a confirm that Escape leaves stuck on the next menu open, a browser tab opening.
  - Over-corrected: Quit greyed in some session kind.
- Completion popup (`./play --tutorial` with a fresh `--config-dir $(mktemp -d)` through the wizard; play to the capture):
  - On the capture, "TUTORIAL COMPLETE" shows with "Roam on" and "Quit", disabled for about a second.
  - `grep tutorial_completed <dir>/<player>.player.cfg` already reads 1 before you press either.
  - "Roam on" (and on a second run Enter): the popup is gone for good and you can fly around.
  - "Quit": the game ends, and in the panel tab Play local, Host and Connect are enabled without reloading.
  - Check in 2D (stay in 2D to the end) and in 3D, at 720p and 1080p.
  - Wrong: Play still locked in the tab, the popup back after "Roam on", the flag 0 on disk.
- Panel X (`./play --configure`, at 1280x720 and 1920x1080):
  - A red X sits right of the nameplate in every section, and the nameplate menu still opens under the nameplate.
  - Start a dedicated server, a local game and a replay from the panel, then click X:
    - Cancel: everything keeps running;
    - OK: the tab shows "Panel closed. You can close this tab.", and within about 2 s the game window, the replay window and the server's console close (Linux: `pgrep -f unbound` shows nothing left).
  - Wrong: children left running, a dead page with no message.
  - Over-corrected: X without a confirm.
- Stale tab (`./play --configure`):
  - Change a graphics value without saving, start the tutorial, finish it, quit. Back in the tab: your graphics edit is still there, and Play is unlocked.
  - Then reload nothing, press Save: `tutorial_completed` stays 1 on disk.
  - Repeat without unsaved edits, after changing a key in the game's Escape menu and saving there: back in the tab, the input page shows the new key.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `platform`: `TrackedChild`, `spawnTracked` in `process.hpp`, `process_posix.cpp` and `process_windows.cpp`, plus the tests in `process_test.cc`. No caller yet.
2. `app:launch`: `launchArgs`, `PanelChildren`, `k_panel_child_stop_grace`; delete `launchGameProcess`; migrate `launch_test.cc`. main.cpp `--configure` branch switches to `PanelChildren` and calls `stopAll` after `servePanel`. Add the smoke test (app or serve test target, whichever already links `serve` and `app:launch`; no new first-party edge).
3. `serve` page and doc block: the X, the confirm and closed texts, the bottom button removed, `load()` split, `refreshFromDisk` and its listeners; page tests in `config_server_test.cc`. It doesn't depend on steps 1 and 2 (the doc line naming `PanelChildren::stopAll` is a comment), so it can run in parallel with them.
4. `ui` + `tutorial`, as one commit, since the new enum value breaks `popupFor`'s exhaustive switch otherwise: `k_complete`, count 9, `tutorialPopupOffersQuit`, `steps.hpp` `k_done` popup, `popupFor` case, `ShellEvents::popup_quit`, `TutorialShellActions::quit_game`, `TutorialShell::update`; tests in `shell_state_test.cc` and the director tests.
5. `app`: `TutorialPopupChoice`, `drawTutorialPopup`, `TutorialFrameResult`, `TutorialFrontEnd::update`/`drawDialogs`; main.cpp call site (`rebind`, `quit_game` to `running = false`).
6. `app`: `ConfigMenuState::hosting`/`quit_confirm_open`, `quitConfirmText`, `openConfigMenu`, `drawConfigMenu`'s button, modal and `out_quit_game`; main.cpp sets `hosting` and handles `quit_game`.

Steps 2, 5 and 6 all edit `main.cpp`: run them in order. Step 4 and step 3 touch disjoint files from each other and from steps 1 and 2. This plan shares `app/main.cpp` and `app/config_menu.*` with any plan in flight on them: check `docs/plans/` at start.

## Out of scope / follow-ups

- ISSUE 26-08-04-06: per-child stop, status tab, restart. The orchestrator rewrites it: tracking and stop-all-on-quit now exist.
- ISSUE 26-10-18-06: the panel no longer ignores SIGCHLD. Exited children are zombies until the next launch or the panel's quit; the orchestrator rewrites the issue to that (a per-request sweep would close it).
- Stopping children when the panel is killed by a signal or its console is closed.
- The general stale-page problem for edits the page holds unsaved while a child saves the same domain (the dirty path keeps the page's values; only `tutorial_completed` is reconciled).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change; the director raises a popup from its existing table path).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
