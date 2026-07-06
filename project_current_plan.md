> **Superseded (2026-07-05).** Canonical docs are in [`docs/`](docs/)
> ([TARGET](docs/TARGET.md) / [STATUS](docs/STATUS.md) / [ISSUES](docs/ISSUES.md)
> / [GUIDELINES](docs/GUIDELINES.md)). Kept as historical detail of how we got
> here. **Next work item: the sim game-event stream → player stats/scoreboard**
> (see TARGET.md feature horizon; the same stream feeds sounds and fixes the
> remote-round-density display gap).

# Current plan — deterministic multiplayer prototype (unified)

One ordered plan across all workstreams (sim core, netcode, collision performance, browser
config). North star from the brief: **a deterministic, multi-agent simulation where a client
consumes (a) other agents' inputs and (b) periodic full-gamestate snapshots** — snapshots
both prevent desync (authoritative correction) and enable rewind / fast-forward / spectating
/ simplified tactical rendering. Configuration/menus are browser-served (Option 2.2); the
game renders natively.

Baseline assumption: the mp-units strong-typing migration is complete (treat typed physics
as status quo).

**Status:** Phases 0 and 1 done.
- Phase 0: `-ffp-contract=off` set; `WorldState`/`WorldInput`/`stepWorld` landed
  (`physics/world_state.hpp`, `physics/world_step.cpp`); `main.cpp`'s `runPhysicsThread` is a
  thin driver over `stepWorld`; replay determinism test passes (`physics/replay_test.cc`).
- Phase 1: stable `PlayerState::agent_id` + owner-scoped deterministic projectile ids
  (`(agent_id << 32) | projectiles_spawned`); `ProjectileState::owner` is now a stable id, not
  a vector index, so removing a dead agent never invalidates it; `WorldState::next_projectile_id`
  removed; `k_ego_agent_id` added. N-agents-local was already satisfied (bots are agents).
- Phase 2: `StateHistory` ring buffer (`sync/state_history.hpp`) — bounded (tick, WorldState,
  WorldInput) window; tests cover the capacity bound and the rollback property (rewind to a
  retained tick, replay recorded inputs, reproduce recorded states exactly). Versioned
  little-endian serialization (`sync/serialization.{hpp,cpp}`) for WorldState/WorldInput with
  round-trip + truncation/magic tests. Both are substrate — not yet wired into the running app
  (no consumer until the testbench/transport); wire when Phase 3/4 needs live recording.
- Phase 3: sweep-and-prune broad-phase (`collision.hpp`: `Aabb`, `sweptSphereAabb`,
  `sweptAabbOverlapPairs`) now backs the ball-vs-ball resolution — candidate pairs processed in
  ascending (i,j) order, so results stay byte-identical to the old O(n²) loop (replay + 2-ball
  tests confirm). The `collision_performance_test` was repointed at the *real*
  `resolveProjectileCollisions` path: ball-vs-ball over 1024 projectiles dropped from ~28-34ms
  to ~0.14ms (~200×), well under the 10ms budget. **Whole suite is green (12/12).** Ball-vs-agent
  and agent-agent stay brute-force (few agents in practice; 64×1024 ball-vs-capsule measures
  ~4.7ms, under budget) — broad-phase them later only if agent counts grow.

- Phase 4 (in progress): **canonical input done** — `PlayerInputState::aim_world_position`
  (resolution-derived `Vec3d`) replaced by fixed-point `aim_target` (`Vec3Point<ExactLength>`),
  the world point the crosshair is on. Aim is now a `{base = ego, target = aim_target}` pair:
  direction = `normalize(aim_target − ego_center)` (one subtraction + one sqrt, no trig), the
  target serializes exactly and is identical client/server (pixel-perfect). `sampleInput`
  rounds the cursor-world point to mm; `spawnFiredProjectile`/serialization updated.

- Phase 4 cont: **headless server runner done** — `GameServer` (`src/fpsz/server`) owns the
  authoritative `WorldState` and advances it via `stepWorld` with **no SDL/render dep**
  (`ldd` confirms; ~0.9 µs/tick over 1000 ticks). Server-assigned agent ids from 1 (0 reserved
  for a client's local ego), latest-wins per-agent input buffering, records to `StateHistory`,
  emits serialized snapshots — consuming the Phase 2 substrate. Tests: two servers with
  identical inputs produce byte-identical snapshots; id assignment + per-agent input routing;
  snapshot decodes to authoritative state. **Fixed a real bug** en route: `stepProjectile`
  dropped `ProjectileState::owner` each tick (masked while only the ego/id-0 fired; the server's
  ids-from-1 exposed it) — now preserved, with a regression test.

- Phase 4 cont: **client prediction + reconciliation done** — `GameClient` (`src/fpsz/client`,
  headless) runs the same `stepWorld` kernel to predict ahead of the server (local agent uses
  its real input, others predicted no-input), logs its inputs, and `applySnapshot` reconciles:
  adopt the authoritative snapshot, replay the logged inputs for ticks after it (rollback +
  replay). Added `serializePlayerInput`/`deserializePlayerInput` for the input channel. Tests:
  (1) reconciling to a *current* snapshot keeps the client authoritative-equal to the server
  (corrects a mispredicted server-driven bot), over both serialized channels; (2) reconciling
  to a *lagging* snapshot rolls back + replays to exactly an independent forward-sim, and
  actually changed the raw prediction. The in-process serialized byte-passing in the test IS
  the loopback transport seam.

- Phase 4 cont: **app wired onto the server core** — `runPhysicsThread` now hosts an
  authoritative `GameServer` (listen-server host) instead of calling `stepWorld` directly:
  `server.setInput(k_ego_agent_id, input); server.tick(&timing)` and it renders `server.state()`.
  Behavior-preserving (ego stays id 0 / never-removed via the pre-composed-world constructor, so
  the existing death/respawn flow is unchanged); the app now also retains history + can snapshot.
  The host renders authoritative (zero latency → no local prediction); `GameClient` prediction is
  the *remote* path, activated with sockets.

- Phase 4 cont: **transport seam done (loopback stage)** — `src/fpsz/net` adds a datagram
  `Channel` interface (unreliable/unordered/message-framed, carrying exactly the bytes
  `sync/serialization` produces) and `LoopbackLink`, a deterministic in-process implementation
  with tunable `LinkConditions` (latency/jitter/loss) whose clock is the sim tick (explicit
  `advance()`, no wall clock, seeded splitmix64 → whole sessions reproduce bit-for-bit). Tests:
  `loopback_link_test` (latency delays by exactly N ticks, full drop delivers nothing, jitter
  reorders, fixed-seed determinism); `net_session_test` runs a full `GameServer`↔`GameClient`
  session exchanging serialized snapshots + inputs across the link — perfect link applies every
  snapshot, a lossy/jittery link (25% drop) still survives 600 ticks applying snapshots in
  strictly increasing order (reordered stale ones ignored, never rolling the client back), and
  the whole lossy session is reproducible. A real UDP/WebSocket socket now just implements
  `Channel`; this loop drives it unchanged. **Suite green (16/16).**

- Phase 4 cont: **real UDP `Channel` + simulated-ping local playtest** — `net/udp_channel.{hpp,cpp}`
  is a non-blocking connected-UDP socket behind the same `Channel` interface (ephemeral bind,
  `connectTo` peer, drain-on-`receive`, best-effort `send`), with `udp_channel_test` (loopback
  round-trip, message-boundary preservation, idle non-blocking; `GTEST_SKIP` if the sandbox has no
  loopback — passes here). `main.cpp` now has a `k_simulated_ping_ms` knob: at 0 the host renders
  authoritative as before; at > 0 `runPhysicsThread` runs the *remote-client* path in-process — a
  `GameClient` predicts the ego and reconciles against the `GameServer`'s snapshots across a
  `LoopbackLink` carrying `ping/2` one-way latency (snapshot cadence `k_snapshot_hz`, default
  20 Hz), and renders the *predicted* world. Same reconcile loop as `net_session_test` (newest-only
  snapshot application, monotonic). Rebuilt on respawn. **Corrections currently snap** (no
  render-side interpolation yet — that's the slerp step). **Suite green (17/17).**

Doctrine locked in this session (see the netcode-design note): **server-authoritative +
snapshot correction** (not P2P lockstep — the double-based sim is only same-binary
deterministic, and we don't need cross-machine bit-equality under this model). Input is
**quantized to the fixed tick** it first affects (high-rate polling buys latency/edge-accuracy,
not sub-tick sim state — the sim is only defined at tick boundaries, by design); smoothness is
a render-side interpolation concern. Snapshot cadence should be **10–20 Hz** (1 Hz drifts a
mispredicted peer up to a second → large slerp snaps), **delta-compressed** against the last
client-acked baseline using the existing serialization + history. Slerp/interpolation lives on
the render edge only, never in `stepWorld`.

- Phase 4 cont: **two-machine play over UDP done** — a tiny type-tagged wire protocol
  (`net/messages.{hpp,cpp}`: Hello / Welcome{agent_id, world} / Input / Snapshot, over the
  serialization payloads) + `net/udp_channel` extended so the **server side auto-accepts** the
  first sender's address (a listen-server can't know the joiner's ephemeral port up front;
  `recvfrom` latches + `connect`s to it). `server/game_host.{hpp,cpp}` (`GameHost`) is a headless
  listen-server that plays locally (ego = `k_ego_agent_id`) *and* serves one joiner: `poll()`
  handles Hello→`addAgent`+Welcome and routes Input; `tick()` steps + broadcasts a Snapshot on
  cadence. `main.cpp` gained `--host` / `--connect IP [--port N]` modes (default = local): a host
  thread renders authoritative (zero self-latency) while serving, a client thread does the
  Hello→Welcome handshake then predict/reconcile and renders its predicted world (local agent
  found by server-assigned id, not vector-front, via the generalized `publishWorld`). Tests:
  `messages_test` (round-trips + rejects), `udp_session_test` (full handshake + a 200-tick
  session over two real `UdpChannel`s, joiner converges — `requires-network`, GTEST_SKIPs without
  loopback). **Suite green (19/19).** Known gaps (documented in code): single joiner only;
  **joiner death/respawn** isn't handled (a joiner is a normal agent, pruned on death — needs a
  respawn message); the ego-wobble input-ack fix (below) still applies to the client path.

- Phase 4 cont: **server-authoritative spawn + rejoin (from two-machine playtest bugs).**
  `net/messages` gained `SpawnRequest` (suit + x/y) and an unspawned-agent sentinel. `GameHost`
  no longer spawns on Hello — it replies Welcome{sentinel, world} so the joiner renders the world
  in the bird's-eye picker, then spawns/respawns server-side on a `SpawnRequest` via a spawn
  factory that resolves ground height (`makeSpawnState`); respawns keep the client's id
  (`GameServer::resetAgent`). `UdpChannel` reworked to `sendto`/`recvfrom` with peer tracking that
  **re-latches to a new sender** — fixes rejoin (the `connect()`ed socket dropped a reconnecting
  client's packets). `main.cpp`: the `--connect` client starts in the bird's-eye picker
  (publishWorld reports armor 0 with no body → the app's death check opens the picker), sends a
  `SpawnRequest` on pick, adopts (re)spawn Welcomes mid-session; the host respawns its ego in
  place (keeping the joiner); networked spawns snap to y=0 on one fixed shared slice (temporary).
  Tests: `SpawnRequest` round-trip, the udp session updated to Hello→Welcome(unspawned)→
  SpawnRequest→Welcome, and a **rejoin** regression. **Suite green (19/19).** Ack **reverted** —
  naive rewind-to-ack overshoots the tick count (see netcode-design note); correct fix =
  tick-aligned input server + world-at-ack snapshots + sim-tick-tagged inputs, done as its own
  piece. Explosions-not-rendered + ego-self-hit from the playtest are likely downstream of the
  spawn-in-ground / respawn issues just fixed (a body in the ground detonates its own shot
  underground: invisible burst + self-damage) — pending re-test before any separate fix.

**Status 2026-07-04 — the netcode workstream above is DONE and playtest-confirmed** (see
`netcode_fix_plan.md` for the full trail): tick-tagged input applied at exactly its tick +
client lead (adaptive from a ping/pong-measured RTT) replaced the jitter buffer; world clock
self-advances (respawn desync fixed); death = absence (`LocalPlayerView::has_body`, host ego
included); render-side correction smoothing; remote-entity snapshot interpolation
(`client/snapshot_interpolator`) + own-shot prediction; delta-compressed snapshots vs the
acked baseline (`sync/byte_delta`); latched input hand-off (`sync/latched_input_buffer`, no
sub-tick click loss); server/client liveness (client reconnects forever incl. host restart,
host drops timed-out joiners); transport hardening (Hello-only latch, INADDR_ANY, malformed
datagrams dropped). `main.cpp` split into app shell + `app/session.{hpp,cpp}`.

Phase 5 has STARTED: **item 13 config-as-data is in** — `src/fpsz/config` (`GameConfig`,
`fpsz.cfg` seeded on first run: key bindings ×2 slots, resolution, render-fps cap, player
name/color, map path, net port; scancodes pulled out of `input_sampler`/`main.cpp`). Still
in-code: the session tuning knobs (session.cpp top) and loadout/suit default — fold in as
they become player-facing. Identity is on the wire (2026-07-04: `k_player_info`/`k_roster`
join metadata, never snapshots; nameplates render above health bars, bots derive
"bot_<suit>" locally). Liveness is handled both ways (client reconnects forever incl. host
restart; host drops timed-out joiners). The **WebSocket `Channel` is DONE** (2026-07-05:
`net/websocket_channel`, RFC 6455 server+client, fully non-blocking, own SHA-1/base64, junk
connections rejected; `ws_session_test` drives the complete GameHost↔GameClient
join/spawn/session flow over it unchanged — the browser leg needs only a JS client now).
**Phase 5 item 14 is IN and has grown into the front door** (2026-07-05): `src/fpsz/serve`
— loopback-only embedded HTTP panel behind `./play --configure`, now TABBED: player
(name/color), settings (resolution + everything not claimed elsewhere, so future keys are
never lost), hud (placeholder describing the coming layout language: top/bottom/left/right/
center ± px, width/height, horizontal/vertical, per-element on/off; later drag & drop),
key bindings (click a field, PRESS the real key or mouse button — browser capture maps
KeyboardEvent.code/mouse buttons to SDL scancode names; Esc cancels, Backspace clears),
loadouts (placeholder: 10 slots suit+weapon, stats to come from the game's own data tables
via an API — one source of truth), play (address field + live server query + Play local /
Host & play / Connect), serve (server_name/net_port/max_players + Run dedicated server).
The panel's start action drives the binary: local | host | connect ip[:port] | serve.

**Client/server separation step 1 is IN**: `./play --serve` (or the Serve tab) runs the
DEDICATED headless server — no window, no ego, bots + the joiner slot, Ctrl-C stops. New
`k_server_info_request`/`k_server_info` protocol answered OUT-OF-BAND at the transport
(UdpChannel::setQueryResponder: never latches, can't disturb a live session) carries
server_name/map/player_count/max_players — the Play tab's query and the future server
browser both ride it. `max_players` is carried but not yet enforced (single-joiner host).

**NEXT: per-player stats** (kills, damage done/received, top speed …) persisted
server-side, broadcast for a client scoreboard, and summarized in the server browser —
pulled forward from roadmap item 19; needs damage/kill attribution flowing out of stepWorld
(events, not render code), which is the same event stream sounds (item 17) will consume.
Remaining in Phase 5 proper: item 15 (self-contained packaging).

---

## Decisions already taken

- **Determinism policy:** accept small floating-point drift and rely on **snapshot
  correction** (the CSV's filter-based, probabilistic netcode doctrine), with **one
  authoritative reference build**. Not pursuing full integer/fixed-point now — but keep it on
  the radar as *both* a determinism and a performance lever (see Perf note). Action (pending):
  add `build --copt=-ffp-contract=off` to `.bazelrc` to stop FMA fusion diverging replays.
- **Slice is a prototype device, not a multiplayer contradiction.** The per-player `Slice`
  (`core/types.hpp`) exists only because the PoC has no 3D visualization. The mini-multiplayer
  demo uses **one fixed, shared slice as the level** — all agents on the same plane. This is
  *not* throwaway: constraining physics to a 1D plane is exactly what 3D skiing along a chosen
  direction reduces to. So: `WorldState` carries a single world-level slice; per-player slice
  selection stays only in the single-player prototype's respawn flow.

## Perf note (keep visible across every step)

We already run near the 100Hz tick budget (`main.cpp`'s tick-budget warning fires at 50% of
the 10ms tick; agent/projectile collision is O(n²) with no broad-phase). `-O2` is on and
`-ffp-contract=off` may cost some throughput. So performance is not a "later" concern bolted
on at the end — it gets a **dedicated workstream with a real testbench** (Phase 3), placed
right after the state buffers exist so the bench can replay recorded gameplay.

---

## Current reality (what the codebase scrutiny found)

- **The sim kernel is already multi-agent-ready.** `step<Suit>()` is pure
  (`physics_world.hpp`); collision, projectile, *and* explosion resolution all already take
  `std::vector<PlayerState>* agents` + `std::vector<ProjectileState>*`
  (`resolveAgentCollisions`, `resolveProjectileCollisions`, `applyExplosionForce`).
  `ProjectileState::owner` reserves per-firer identity. The hard "many agents in one world"
  physics is done.
- **Orchestration + transport are still single-agent.** `app/main.cpp`'s `runPhysicsThread`
  simulates one ego; `SnapshotBuffer<T>` (`sync/`) is a single-slot latest-wins slot with no
  history. This is the real gap.
- **Determinism is good but not portable.** No RNG, no wall-clock in the sim (timestamps come
  from tick index); all math is `double`, rounded to int-mm every tick → deterministic for
  replay on one binary, not bit-identical across compilers/archs.
- **No serialization exists** for game state or input (only maps, `world/map_data`). There is
  no `WorldState` type yet.

---

## The unified ordered plan

### Phase 0 — Foundations
1. **Add `-ffp-contract=off`** to `.bazelrc` (determinism policy above). *(pending)*
2. **Define `WorldState` + extract pure `stepWorld`.** The single most enabling change.
   - New `physics/world_state.hpp`: `TickPoint tick`, one world-level `Slice`,
     `std::vector<PlayerState> agents`, `std::vector<ProjectileState> projectiles`,
     `std::vector<Explosion> explosions`, and the (now deterministic) projectile-id counter.
   - `WorldInput` = per-agent `PlayerInputState` for a tick (keyed by agent id).
   - Extract `WorldState stepWorld(WorldState const&, WorldInput const&, GameMap const&)` from
     `runPhysicsThread` (`app/main.cpp` ~157-327): step each agent by its suit, spawn fired
     projectiles, step projectiles, resolve collisions, spawn/apply/prune explosions. Keep the
     per-suit `switch` dispatch (call-site-dispatch convention). Fold the duplicated
     `roundToMm`/`toLengthVec`/`toExactLengthPoint`/`toExactSpeedVec` converters into one place
     near `core/units.hpp` while touching this.
   - `main.cpp` becomes a thin driver: sample local input → `stepWorld` → publish.
3. **Lock determinism in with a replay test.** `physics/replay_test.cc`: run a recorded
   `WorldInput` stream through `stepWorld` twice, assert bit-identical `WorldState`; include a
   2-3 agent scenario firing at each other. This must pass before building anything on top.

### Phase 1 — Multi-agent shared world
4. **Network-safe identity.** Replace the local `next_projectile_id` counter with a
   deterministic scheme owned by `stepWorld` (e.g. `(owner_id << 32) | per_owner_counter`).
   Formalize stable agent ids (not vector positions); `ProjectileState::owner` already
   reserves 0 = ego.
5. **Drive N agents locally.** Wire `main.cpp` to run several agents through `stepWorld` on
   one shared fixed slice (bots with scripted/dumb inputs are fine). This gives a real
   multi-agent sim to serialize, benchmark, and later network — all before sockets exist.

### Phase 2 — State plumbing (unblocks the testbench and the netcode)
6. **Serialization (versioned).** `sync/serialization.{hpp,cpp}`: deterministic binary
   encode/decode for `WorldState`, `WorldInput`, `PlayerInputState` (explicit widths, stable
   field order, handle `std::optional<TickPoint>`). Round-trip tests. Transport-independent.
7. **State history ring buffer.** `sync/state_history.hpp`: a bounded ring of
   `(tick, WorldState)` + the `WorldInput` per tick, so the sim can be rewound to a retained
   tick and re-simulated forward (rollback) or scrubbed (spectator). `SnapshotBuffer` stays as
   the render thread's latest-wins hand-off; history is a separate sim/net-owned structure.

### Phase 3 — Collision performance + testbench  ← the merge point
8. **Meaningful testbench.** Build on Phases 2's serialization + history: record real
   multi-agent gameplay to a `WorldInput` stream, replay it headlessly through `stepWorld`,
   and measure per-phase tick cost (extend the existing `collision_performance_test.cc` and
   `PhysicsTickTiming`). This is why collision perf is scheduled *here* — the buffers make the
   bench representative instead of synthetic.
9. **Broad-phase collision.** Replace the O(n²) agent/agent, projectile/agent, projectile/
   projectile scans (`resolveAgentCollisions`, `resolveProjectileCollisions`) with a
   broad-phase (uniform grid / sweep-and-prune fits the single-slice layout well). Quantify
   the `-ffp-contract=off` cost here too; decide whether any hot-path fixed-point is warranted.

### Phase 4 — Networked input + transport
10. **Canonical, device-independent input.** `PlayerInputState::aim_world_position` is a
    `Vec3d` from camera+screen (resolution-dependent, `screenToWorld`). Define a canonical
    aim representation (fixed-point direction/angle) that is what gets serialized; keep the
    screen→world projection on the client edge only.
11. **Headless server runner.** A `//src/fpsz/server` binary running `stepWorld` at fixed
    tick with **no SDL/render dep** (the sim already has zero SDL dependency). Same kernel,
    authoritative side.
12. **Transport + correction.** Start with an in-process/loopback channel, then a socket
    (native UDP is the eventual target per `csvs/unbound - netcode.csv`). Client forward-sims
    from the latest snapshot using local + received inputs; on each server snapshot, rewind
    (Phase 2's history) and replay forward. This realizes the "played forward locally,
    corrected by server ground-truth" doctrine.

### Phase 5 — Browser-served config (Option 2.2)
13. **Config as data.** A serializable `GameConfig`, read at launch — pull the hardcoded
    scancodes out of `input/input_sampler.cpp` and the inline weapon/suit key handling in
    `app/main.cpp`; pull `k_window_width/height`, `k_map_path`, the `k_light` default out to
    config. **Item priority (2026-07-04): key bindings, resolution, player name, player
    color** — then custom loadouts (see the roadmap below). Name/color are join-time METADATA,
    not 100 Hz sim state: they'll ride the join handshake (a Hello/Welcome extension), never
    the snapshot; design GameConfig with them from day one so the wire work later is additive.
14. **Embedded HTTP server + UI.** New `src/fpsz/serve/`: serve a static HTML/JS config UI,
    receive the chosen config back (POST → config file → sim reads it). Binary opens the
    browser; "Start" transitions to the native game window.
15. **Package** as one self-contained binary for another PC (static-link all but the GPU/
    windowing driver layer).

### Roadmap after Phase 5 (noted 2026-07-04 so current work doesn't hinder it)
16. **Custom loadouts** (config item once name/color/bindings/resolution exist): per-player
    suit/weapon presets. Config side is just more `GameConfig` data; the join handshake
    carries the chosen loadout the same way it will carry name/color.
17. **Simple sound effects** (just BEFORE HUD customization): fire/impact/explosion/jet.
    Design note: sounds are EVENTS, not state — the clean source is a fire/impact event
    stream, which is the SAME mechanism already flagged for the remote-round-density gap
    (netcode_fix_plan follow-ups). When sounds land, build the event stream once, feed both.
18. **Parameterizable HUD + web GUI to configure it** (after everything currently planned).
    Direction to keep in mind now: HUD draw calls should keep flowing through plain data
    structs (`HudState` today) rather than reaching into app internals, so parameterization
    is a data change; the config web UI (item 14) is the seam the HUD GUI extends.
19. **Server stats-keeping** (far down the list): remember per-session events — damage
    done/received, kills, top speed, etc. Design note: the deterministic sim + `StateHistory`
    means stats can be DERIVED from a recorded (initial state + WorldInput stream) replay, so
    nothing needs to be tallied in the hot path now; just keep damage/kill/speed changes
    flowing through stepWorld (they do) and avoid burying game events in render-only code.

---

## Remaining open TODOs (smaller, decide when reached)

- **Wire form of networked fields must be fixed-point**, not the render/physics-boundary raw
  `Vec3d`s (aim, normals). Confirm during Phase 2/Phase 4 serialization.
- **Agent lifecycle** (join/leave/respawn) semantics in `WorldState` — define stable-id
  add/remove when Phase 1 formalizes agent ids.
- **Fixed-point hot path** — revisit only if Phase 3 shows `-ffp-contract=off` costs too much
  or if cross-build divergence ever bites despite snapshot correction.

## Low-hanging fruit (opportunistic)

- Hoist the duplicated `roundToMm`/`toLengthVec`/`toExactLengthPoint`/`toExactSpeedVec`
  converters (in `physics_world.cpp` and `projectile.cpp`) — do it inside step 2. (The suit
  `switch`es stay duplicated by convention; these plain converters aren't intentional.)
- `SnapshotBuffer` deep-copies whole vectors under lock every publish/read — once `WorldState`
  carries many entities, a double/triple-buffer pointer swap avoids it. Revisit after step 2.
- `trail.erase(trail.begin())` in a loop (`main.cpp`) is O(n) front-erase per tick — a
  `std::deque`/ring buffer is cheaper. Render-side, trivial.

## Order at a glance

`ffp-contract → WorldState/stepWorld → replay test → deterministic ids → N agents local →
serialization → state history → [collision testbench → broad-phase] → canonical input →
headless server → transport/correction → browser config`.

Sub-tasks get their own specs; this file is the framing and the sequence.
