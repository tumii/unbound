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

Next: Phase 4 (canonical device-independent input → headless server runner → transport +
snapshot correction). State-history/serialization from Phase 2 are the substrate; wire them
into the app when the server/testbench consumes them.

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
13. **Config as data.** A serializable `GameConfig` (keybindings, resolution, loadout, map),
    read at launch — pull the hardcoded scancodes out of `input/input_sampler.cpp` and the
    inline weapon/suit key handling in `app/main.cpp`; pull `k_window_width/height`,
    `k_map_path`, the `k_light` default out to config. *(Independent of the sim/net work — may
    be pulled earlier if convenient, but it lives in the one plan here.)*
14. **Embedded HTTP server + UI.** New `src/fpsz/serve/`: serve a static HTML/JS config UI,
    receive the chosen config back (POST → config file → sim reads it). Binary opens the
    browser; "Start" transitions to the native game window.
15. **Package** as one self-contained binary for another PC (static-link all but the GPU/
    windowing driver layer).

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
