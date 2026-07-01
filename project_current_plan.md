# Current plan — browser-served config, native game (Option 2.2)

Concrete steps toward the target in `project_summary.md`. The client stays a native,
multithreaded binary; the binary embeds a local HTTP server that serves a browser config UI
and receives the chosen config back, then opens the native game window.

**Baseline assumption:** the mp-units strong-typing migration is complete; treat typed
physics (`core/units.hpp`) as the status quo.

## Architecture being built

```
run ./play  ─►  native binary starts
                 ├─ embeds HTTP server on 127.0.0.1:<port>
                 ├─ opens the user's browser to that URL
                 ├─ serves config UI (HTML/JS): keybindings, resolution, loadout, map
                 ├─ browser POSTs config JSON back to the SAME process
                 └─ process parses config ─► opens native SDL window (threads/GPU as now)
```

The config also round-trips through a file on disk (browser → config file → game reads on
launch), so the two halves stay decoupled and a config can be reused/inspected without the UI.

## Step 1 — Config as data (pure C++ refactor, no browser yet)

Goal: make everything the UI will eventually set into a single serializable config, read at
launch. This is valuable on its own and de-risks the rest.

- Define a `GameConfig` struct: keybindings (action → scancode table), resolution, starting
  suit/loadout, map path. Give it JSON load/save (pick a small header-only JSON lib; add via
  `MODULE.bazel` http_archive, mirror the mp-units/imgui pattern).
- Replace hardcoded inputs with config lookups:
  - keybindings out of `input/input_sampler.cpp` and the inline weapon/suit key handling in
    `app/main.cpp` → an action→scancode map from `GameConfig`.
  - `k_window_width/height`, `k_map_path`, the `k_light` starting suit → `GameConfig` fields.
- `main()` reads a config file at a known path on launch (fall back to defaults if absent).
- Tests: JSON round-trip; default config validity.

## Step 2 — Embed the HTTP server + serve a static UI

- Add a small embeddable HTTP server dependency (e.g. a single-header C++ server) via
  `MODULE.bazel`. Keep it in a new `src/fpsz/serve/` module.
- On startup (before opening the game window), bind `127.0.0.1:<port>`, serve a static
  `index.html` + JS, and open the default browser at that URL (SDL/OS "open URL").
- Endpoints: `GET /` (the UI), `POST /start` (receives config JSON → writes the config file
  → signals main to proceed), plus `GET /defaults` and any lookup data (map list, weapon/suit
  metadata) the UI needs to render choices.
- Main-loop control flow: "serving menu" state → on `/start`, transition to "running game"
  (open the native window). Keep it single-process; the server can keep running in a
  background thread for later mid-session config.

## Step 3 — Build the browser config UI

- Static HTML/JS (vanilla is enough for the prototype; no build toolchain needed). Forms for
  keybindings (capture keypress → scancode), resolution, suit/loadout, map select.
- Populate choices from the `GET /defaults` + metadata endpoints so the UI never hardcodes
  game data. Submit via `POST /start`.
- Keep in-game HUD/menus as ImGui for now; only pre-game config is browser-side.

## Step 4 — Packaging / "ship to another PC"

- Bundle the static UI assets with the binary (embed as resources, or ship alongside).
- Static-link everything except the GPU/windowing driver layer; produce a self-contained
  x86-64 binary. Verify on a clean machine (no dev toolchain, no SDL install).
- Deliverable: user runs one binary → browser opens → configure → play, native window.

## Later (not now, but shape decisions around it)

- **Multiplayer:** native UDP filter-based netcode (`csvs/unbound - netcode.csv`); the same
  server/UI seam becomes lobby/matchmaking. The `serve/` module + config endpoints generalize
  into the lobby API.
- **3D engine swap:** replace the 2D `render/` layer; physics/netcode/config are unaffected
  by design (render stays untyped and behind its own boundary).

## Working notes for agents

- Follow the conventions in `project_summary.md` (naming, mp-units aliases, call-site
  dispatch, render/physics boundary).
- Don't hand-run clang-format/clang-tidy (pre-commit hook does it). Don't self-verify
  gameplay by launching the binary — ask the user; rely on gtest for logic.
- Sub-tasks are specified separately; this file is the framing, not a spec.
