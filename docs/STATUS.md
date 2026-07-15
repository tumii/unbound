# Status quo

Where the code *is* — no history, no rationale beyond what explains the current
shape. For the destination see [TARGET.md](TARGET.md); for open defects see
[ISSUES.md](ISSUES.md); for style see [GUIDELINES.md](GUIDELINES.md).

## Build & run

- **C++20, Bazel (bzlmod), clang-21** pinned in `.bazelrc` (clang-22 has an open
  mp-units regression — do not unpin without checking upstream).
- SDL3 (system `-lSDL3`) + Dear ImGui (`SDL_Renderer` backend); mp-units
  (http_archive) for typed physics.
- `bazel build //...`, `bazel test //...`. Run the client via `./play` from the
  repo root (map paths are relative). Lint/format run via the pre-commit hook —
  do not run clang-format/clang-tidy by hand.
- Modes: `./play` (local), `--host`, `--connect IP [--port N]`, `--serve`
  (dedicated headless server), `--configure` (browser launcher).

## What works today

**Simulation core** (`src/fpsz/physics`, `sync`)
- Pure `stepWorld(WorldState, WorldInput, map) -> WorldState` at 100 Hz;
  deterministic and replayable on one binary (`replay_test`). Multi-agent: ego
  + bots + one joiner, all through the same kernel.
- **Game-event stream** (`physics/events.hpp`): `stepWorld` optionally emits
  `WorldStepEvents` (damage {source, target, amount} + deaths {killer, victim})
  — a deterministic side-channel (never in snapshots, nullptr on the client/
  replay path). `applyDamage` returns health removed; the collision/explosion
  resolvers report attributed damage; `stepWorld` attributes kills at the
  prune. The reusable stream sounds and the remote-round-density fix will share.
- Suits (light/medium/heavy, CRTP `step<Suit>`, no vtables) and weapons (melee,
  chaingun, disc, grenade, mortar). Shield + armor + damage (shield-first),
  death = agent removed from the world.
- Fixed-point authoritative state (int mm / mm-s), affine `TickPoint` time.
  Collision has a sweep-and-prune broad-phase for ball-vs-ball.
- `StateHistory` ring (rollback), versioned little-endian serialization with
  bounds-checked, range-checked decode.

**Netcode** (`src/fpsz/net`, `server`, `client`, `app/session`)
- Server-authoritative + client prediction/reconciliation. **Tick-tagged
  input**: the client stamps each input with the tick it produces, the server
  applies it at exactly that tick — a correct prediction reconciles as a
  bit-identical no-op (`net_session_test`).
- **Adaptive client lead** from a ping/pong-measured RTT. **Render-side
  correction smoothing** (mispredictions ease out, teleports snap).
- **Remote-entity interpolation** (delayed-clock snapshot playback) + **own-shot
  prediction** (own projectiles from the predicted world, instant + full rate).
- **Delta-compressed snapshots** vs the client-acked baseline (`sync/byte_delta`),
  loss-safe (deltas name their base; no ack ⇒ fulls).
- **Latched input hand-off** (`sync/latched_input_buffer`) — sub-tick clicks
  never lost between the 240 fps sampler and the 100 Hz sim.
- **Liveness**: client reconnects forever (incl. host restart); host drops
  timed-out joiners (no ghost bodies).
- **Transports behind one `Channel` interface**: `UdpChannel` (Hello-latch
  admission, INADDR_ANY, out-of-band server-info query responder) and
  `WebSocketChannel` (full RFC 6455 server+client, non-blocking, own
  SHA-1/base64). `ws_session_test` drives a full session over WebSockets
  unchanged. `LoopbackLink` is the deterministic in-process test/sim link.
- **Identity**: name + color are join metadata (`k_player_info`/`k_roster`,
  never in snapshots); rendered as nameplates above health bars, bots derive
  `bot_<suit>` locally.
- **Server browser query**: `k_server_info_request`/`k_server_info` answered
  out-of-band (name/map/player-count/max) without disturbing the session.
- **Player stats + scoreboard.** `GameServer::stats()` accumulates per-agent
  kills/deaths/damage dealt/taken/top-speed authoritatively from the event
  stream (keyed by stable id, persist across respawn). The host broadcasts them
  as `k_stats` on the roster cadence; every client renders a **Tab-held
  scoreboard** overlay (stats joined with the roster for names, bots named
  locally). Still not folded into the server-browser summary.

**Sound** (`src/fpsz/audio`)
- Sounds "render" on their own thread (`runSoundThread`, SDL audio), fed a
  `SoundQueue` the session threads push into — the audio counterpart of the
  render loop. Tones are synthesized (no asset files); `synthesize()` is a pure
  kind/origin→ToneSpec map (unit-tested). Events carry an **origin** (your own
  predicted shots sound **local** and instant; others' shots + explosions get a
  **remote** confirmation) and a **`play_at_ns`** target on the shared
  steady_clock.
- A pure, unit-tested **`SoundMixer`** schedules each tone at its `play_at_ns`
  and **mixes** overlapping ones into one stream (a hit and its remote
  confirmation sound at once) — replacing the old concatenate-and-drop-bursts.
- Producers split by authority: the host and local non-networked path push
  straight from the once-per-tick `stepWorld` **event stream** (`events()` /
  `pushEventSounds`, typed `FireEvent`/`ExplosionEvent`); the predicted client /
  local-networked path keeps the idempotent `SoundDiffer` (replay-safe). No
  device ⇒ silent, still playable. Kinds: fire, explosion. Not yet: the
  look-ahead lead (schedule impacts a few ticks early), kill/death sounds.

**App & front end** (`src/fpsz/app`, `render`, `config`, `serve`, `input`)
- `main.cpp` is the app shell (SDL/ImGui window, input sampling, render loop);
  the three per-role sim thread mains + the dedicated server live in
  `app/session.{hpp,cpp}` (SDL-free).
- **Config as data** (`config/GameConfig`, `fpsz.cfg` seeded on first run):
  key bindings (2 slots each, keyboard + mouse), resolution, render-fps cap,
  player name/color, map, net port, server name, max players. Bad values
  warn-and-default, never block launch.
- **Browser panel** (`serve/ConfigServer`, `--configure`): loopback-only HTTP
  server, tabbed UI (player / settings / hud placeholder / key bindings with
  in-browser key capture / loadouts placeholder / play with live server query /
  serve). It is a **launcher** — each start action spawns an independent
  game/server child (`posix_spawn` of this binary with flags) and keeps
  serving, so one window can run a server and join it repeatedly.
- **Dedicated server** (`--serve`): headless, no window, no local ego — bots +
  one joiner slot over UDP. First step of the client/server split.

## Known non-obvious constraints

- Networked play currently uses **one fixed shared slice at y=0** (the 2D
  reduction of a 3D plane); per-player slice selection stays in single-player.
- `max_players` is carried in server info but **not yet enforced** — the host
  serves a **single joiner** today.
- The **WebSocket transport has no app consumer yet** (no browser JS client);
  it is proven by tests and ready for one.
- mp-units migration: time/mass/durations are typed; **the Vec3 space-affine
  pass (positions/velocities) is still ahead**.
