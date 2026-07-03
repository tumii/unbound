# Side findings (not the physics<->netcode loop)

Collected during the 2026-07 netcode scrutiny. Each item is self-contained so a
smaller agent can pick it up cold. None of these block the netcode fix; file
paths are relative to the repo root. Check `netcode_fix_plan.md` first if a
finding smells netcode-adjacent — the loop itself is handled there.

## Security / robustness (transport edges)

1. **Unvalidated sizes in deserialization can allocate gigabytes.**
   `src/fpsz/sync/serialization.cpp` `deserializeWorldState` reads a u32 count
   and calls `reserve(count)` on agents/projectiles/explosions before any
   plausibility check. A malformed/hostile datagram with count=0xFFFFFFFF
   attempts a multi-GB reserve → `bad_alloc`/OOM kill. Fix: clamp each count
   (e.g. ≤ 4096) or validate `count * min_encoded_size <= bytes.size()` before
   reserving. Add a test with a forged header.

2. **UDP peer re-latch = trivial session hijack.**
   `src/fpsz/net/udp_channel.cpp` `receive()` re-latches the peer to *every*
   sender when `!m_peer_fixed`. Any third party that sends one datagram to the
   host port steals the session (snapshots + input routing). Acceptable for
   the LAN prototype, must not survive past it. Fix direction: latch on Hello
   only, require a per-session token in every datagram, drop non-matching
   senders. (Note: the "re-latch enables rejoin" behavior is a feature today —
   keep rejoin working via a fresh Hello, not via arbitrary datagrams.)

3. **`SpawnRequestData` coordinates are not validated server-side.**
   `GameHost::poll` feeds client-supplied x/y straight into the spawn factory.
   A hostile client can spawn at NaN-adjacent extremes / outside the map.
   Clamp to map bounds server-side.

## Correctness (small, real)

4. **`WeaponType`/`SuitType`/`ProjectileKind` deserialize without range check.**
   `serialization.cpp` casts raw u8 → enum. Out-of-range values flow into
   `static_cast<size_t>(weapon)` array indexing (`weapon_cooldown_remaining`,
   weapon tables) → UB on hostile/corrupt input. Validate on decode, reject the
   datagram.

5. **Explosion age vs client clock on the remote client.**
   `runClientThread` renders authoritative explosions (server ticks) against
   `snapshot_ns` from the *predicted* ego (client tick = server + lead). Ages
   are overstated by the lead (~30-60 ms of the 350 ms fade). Minor visual
   error; fix when render interpolation lands (or re-base ages on receipt).

6. **`GameServer::m_inputs` entries leak for dead/removed agents** (map only
   ever erased in `removeAgent`; stepWorld prunes dead agents directly).
   Harmless at prototype scale; tidy when agent lifecycle is formalized.

7. **`publishWorld` reports "no body" as `armor = 0` only.** The rest of the
   default `PlayerState` (position origin, light suit) still flows to HUD/
   camera. Works because the app checks armor first, but it's a trap — a
   proper `optional<PlayerState>`/flag in the publish struct would be safer.
   Related memory: the zero-armor-invincibility threshold bug (deferred until
   after the mp-units refactor).

## Performance / hygiene (mostly known, kept visible)

8. **`SnapshotBuffer` deep-copies whole vectors under lock** every publish AND
   every read, now ×4 buffers ×100 Hz ×both threads. Already flagged in the
   plan ("double/triple-buffer pointer swap"); worth doing before agent counts
   grow.

9. **O(n) front-erase loops on trails** in `app/main.cpp` (`trail.erase(begin)`
   and per-projectile trail vectors). Known low-hanging fruit; `std::deque` or
   ring buffer.

10. **Per-frame `std::map` lookups + per-frame vector copies for projectile
    trails** (`projectile_trails[projectile.id]`) — fine now, revisit with
    projectile counts.

11. **`serializeWorldState` re-allocates the byte buffer per snapshot**
    (20 Hz × world size). Reuse a scratch buffer when bandwidth work starts
    (delta compression will rewrite this path anyway).

12. **Duplicate flat-map/agent/worldSignature test helpers** are copy-pasted
    across `game_client_test.cc`, `net_session_test.cc`, `udp_session_test.cc`,
    `game_host_test.cc`, `game_server_test.cc`. Extract a small
    `src/fpsz/testing/net_test_util.hpp` (the `testing/` dir already exists).

13. **`main.cpp` is 1000+ lines and owns three thread mains + all input/UI
    orchestration.** The three net-mode thread functions share ~80% structure;
    after the netcode fix stabilizes, extract them into `app/session_*.{hpp,
    cpp}` (also unblocks Phase 5 config-as-data cleanly).

14. **TEMP client-mode diagnostic block** in `main.cpp` (`[client] playing=...`
    stderr spam, ~1/s) — remove once the netcode fix is playtest-confirmed.

15. **`k_simulated_ping_ms` / `k_snapshot_hz` are compile-time constants** —
    should move into the Phase 5 `GameConfig` with the rest (keybindings,
    resolution, map path).
