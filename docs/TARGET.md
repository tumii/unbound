# Target picture

The end state we are building toward. **Change this file only with explicit
user confirmation** — it is the north star, not a running log.

## The game

`fpsz` — a **jetpack shooter in the Starsiege: Tribes lineage** (fast skiing +
jetting movement, projectile combat, suits). Two render paths share one
unchanged simulation: the original **2D slice view** (permanent — the
movement/gunplay/netcode test bench, not a scaffold to delete) and a
**custom 3D renderer on SDL_GPU** (terrain, entities, chase/fly cameras;
engine decision resolved 2026-07: no external engine). Movement is
slice-constrained today; **free-heading first/third-person play** is the
active plan ([PLAN-first-person.md](PLAN-first-person.md)) — the clamp
becomes session state (server-decided in networked play), the view a client
choice.

- **Deterministic simulation.** From an initial state + timestamped inputs the
  sim forward-computes to an identical result on one binary. Authoritative
  state is fixed-point (integer millimetres, mm/s), rounded every tick; time is
  an affine tick index (ns since round start), never wall-clock inside the sim.
- **Server-authoritative multiplayer with snapshot correction** (not P2P
  lockstep). Clients predict locally and reconcile to server snapshots. Cross-
  machine bit-determinism is deliberately *not* required — snapshots are truth.
- **Client / server split.** The same core compiles into a native multithreaded
  client and a headless dedicated server. A server can run unattended; clients
  discover and join it.
- **Multiple game modes.** A server runs a *game mode* — a named preset of one
  general rule set (team count incl. none, scoring, round-based vs continuous
  lives, limits, phases), with mode-specific spawn zones and objects described
  by the map. The mode set and their design intent are the CSVs' business, not
  this file's: see [`csvs/unbound - gametypes.csv`]
  (../csvs/unbound%20-%20gametypes.csv) (ctf as the bread-and-butter mode,
  arena/duel/shootout, tdm, control, roughball) and
  [`csvs/unbound - spectating.csv`](../csvs/unbound%20-%20spectating.csv).

## Deployment shape

- **Native multithreaded client.** Needs real threads, native GPU (SDL_GPU /
  Vulkan today), and real UDP — none of which a browser sandbox offers. Stays
  a native binary.
- **Browser-served front end.** The binary embeds a local HTTP server and
  serves its own config/lobby UI; the browser is the control panel and
  launcher (a web page cannot launch a native process, so the relationship is
  inverted: run binary → it serves the UI → UI launches game/server processes).
  This same seam grows into lobby/matchmaking and HUD customization.
- **Transports.** Native UDP for LAN/desktop; a WebSocket transport behind the
  same interface for a future browser client. Both carry the same tiny message
  protocol.
- **Config as data.** All user settings (bindings, resolution, identity,
  loadouts, HUD layout, server settings) are plain `key = value` data, editable
  by hand or through the browser UI, which round-trips the same text.
- **Self-contained packaging.** Ship one binary (static-link everything but the
  GPU/windowing driver layer).

## Feature horizon (roughly ordered, far items intentionally vague)

1. **Custom loadouts** — 10 slots, suit + weapon per slot; suit/weapon stats
   shown in the UI pulled from the game's *own* data tables (one source of
   truth, no duplicated numbers).
2. **Sound effects** — a separate sound thread plays events with a local
   (predicted) vs remote (server-confirmed) origin distinction. *(Foundation +
   fire/explosion sounds are in; kill/death sounds and richer sound design
   remain; asset-based samples instead of synthesized tones later.)*
3. **Player stats & scoreboard** — per-player kills, damage done/received, top
   speed, …; persisted server-side, shown on a client scoreboard and
   summarized in the server browser. Derived from sim events (the same stream
   sounds consume), never tallied in the hot path. *(Event stream, server-side
   accumulation, `k_stats` broadcast and the Tab scoreboard overlay are in; only
   the server-browser summary remains.)*
4. **Parameterizable HUD + web GUI to configure it** — HUD elements positioned
   by a small layout language (anchor top/bottom/left/right/center ± px,
   width/height, orientation, per-element on/off), later drag-and-drop on a
   live preview.
5. **3D renderer** — *done* (custom SDL_GPU path, feature-parity with the 2D
   view; both permanent). Successors on the horizon: **first/third-person
   free-heading play** (active plan), then **primitive structures beyond the
   heightmap** (buildings/half-pipes/caves; needs the map-representation
   review — see ISSUES backlog) to experience in first person.
6. **Game modes** — the general construct (modes + options, teams, scoring,
   phases, spectators, chat, map-side mode data), landing `roam` and `duel`
   first; see [PLAN-game-modes.md](PLAN-game-modes.md) and the gametypes CSV
   above.
7. **More weapons / suits** — explicitly last; the current set suffices for
   testing until then.

## Simulation/threading target

- Physics on its own fixed **100 Hz** thread, independent of rendering and
  input (portable to any renderer). A dedicated input thread and separate
  render thread remain on the roadmap; today input is sampled and rendering is
  driven from the main thread.
- Strong typing of physical quantities via **mp-units** (SI, fixed-point mm);
  the render/camera layer stays untyped and crosses the boundary through
  explicit helpers.
