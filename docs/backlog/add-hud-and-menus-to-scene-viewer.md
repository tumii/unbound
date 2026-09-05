# add-hud-and-menus-to-scene-viewer

Developer's decision 2026-09-05, saved here on his request (first in the
queue, together with `add-png-screenshots`): the orchestration docs and the
art critic already assume this is done.

- The scene viewer shall draw the HUD and the menus on request, so the art
  critic can judge HUD and menu changes from a scripted batch instead of
  waiting for in-game screenshots from the developer.
- What exists: `tools/scene_viewer/scene_viewer.cpp` already calls
  `renderer->drawFrame(scene, hud)` through the same path as `main.cpp`, but
  with a `HudState` that has `has_player_state = false`, no `layout`, no key
  levels, no weapon key labels, and `app_mode = k_playing`; only the optional
  Player Debug panel (`--debug-panel`) shows. `main.cpp` assembles the real
  `HudState` from the session (parses the `hud_element_N` config lines into a
  `HudLayout`, fills keys, ping, fps, the followed player's snapshot), and the
  menus are driven by `AppMode` plus `app/config_menu`.
- Shape of the change: move the `HudState` assembly out of `main.cpp` into
  `app/` next to `buildFrameScene` so the viewer and the game share it ("what
  the viewer renders is what the game renders"), then let the viewer fill it
  from its own sim: the scripted agent's snapshot, a layout parsed from the
  default hud config or a `--hud <file>` argument, key levels from the
  script's `inputForTick`. Add a script switch for the HUD and one for each
  menu the game has (every `AppMode`), so a batch can show the main menu, the
  config menu and the loadout screen at the default window size.
- Deterministic like the rest of the viewer: fps and ping shown as fixed
  scripted values, not measured.
- On landing, the orchestrator updates `STATUS.md` ("Scene viewer") and the
  interim note in `docs/ORCHESTRATION.md`.
