# Side findings (not the physics<->netcode loop)

Collected during the 2026-07 netcode scrutiny; **statuses updated 2026-07-03
after the cleanup pass** (most items are now DONE). Each open item is
self-contained so a smaller agent can pick it up cold. Check
`netcode_fix_plan.md` first if a finding smells netcode-adjacent.

## Security / robustness (transport edges)

1. **DONE — unvalidated sizes in deserialization.** `checkedCount` in
   `sync/serialization.cpp` rejects any element count > remaining bytes / 8
   before `reserve()`. Regression:
   `serialization_test` `ImplausibleElementCountThrowsInsteadOfAllocating`.

2. **PARTLY DONE — UDP peer re-latch hijack.** `UdpChannel::setLatchFilter`
   (used by the host with `MessageType::k_hello`): only a Hello-typed datagram
   can (re)latch the served peer, all other stranger datagrams are dropped at
   the transport, and the client side now drops datagrams not from its fixed
   peer. The socket also binds `INADDR_ANY` now (it was `INADDR_LOOPBACK`,
   which silently broke real cross-machine LAN play). Regression:
   `udp_session_test` `StrangerDatagramsCannotStealTheSession`.
   **Remaining gap:** a *forged Hello* can still displace the peer — the full
   fix is a per-session token carried in every datagram, checked server-side.

3. **DONE — SpawnRequest coordinates validated.** `GameHost::poll` clamps the
   requested x/y to the map's ±half-extent (grids are centered on world (0,0))
   before the spawn factory runs.

## Correctness

4. **DONE — enum bytes range-checked on decode.** `checkedSuit/Weapon/Kind`
   in `sync/serialization.cpp` (counts: `k_suit_type_count`,
   `k_weapon_type_count`, `k_projectile_kind_count` next to their enums).
   Regression: `serialization_test` `OutOfRangeEnumByteThrows`.

5. **OPEN — explosion age vs client clock on the remote client.**
   `runClientThread` renders authoritative explosions (server ticks) against
   the *predicted* ego's timestamp (client tick = server + lead), so ages are
   overstated by the lead (~30-60 ms of the 350 ms fade). Minor visual error;
   fold into snapshot interpolation when that lands (or re-base ages on
   receipt time).

6. **DONE — input-map entries pruned for dead agents.** `GameServer::tick`
   sweeps `m_inputs`/`m_queued` whenever stepWorld shrank the roster;
   `resetAgent` also clears its agent's entries (a stale held-fire no longer
   drives a fresh spawn).

7. **DONE — "no body" is explicit.** `publishWorld` publishes a
   `LocalPlayerView { state, has_body }`; the app's death/picker logic keys on
   `has_body` instead of a forced armor 0 (armor is still zeroed for HUD
   display parity only). Related: the zero-armor-invincibility threshold bug
   remains deferred until after the mp-units refactor (see memory).

## Performance / hygiene

8. **DONE — SnapshotBuffer no longer deep-copies under the lock.** The slot is
   an immutable `shared_ptr`; `publish` builds outside the lock and swaps,
   `readShared()` is an O(1) pointer copy (the render loop uses it for the
   bots/projectiles/explosions vectors; `read()` remains for small Ts).

9. **DONE — trails are deques.** `main.cpp` ego + projectile trails
   `pop_front()` instead of `vector::erase(begin())`;
   `drawTrail`/`drawProjectileTrail` take `std::deque<TrailEntry> const&`.

10. **DONE (with 9)** — trail pruning no longer shuffles vector tails.

11. **DONE — snapshot serialization pre-reserves** an approximate byte count
    (one allocation instead of log(n) regrowths at 20 Hz). Scratch-buffer reuse
    can wait for the delta-compression rewrite.

12. **DONE — shared net test fixtures.** `testing/net_test_util.hpp`
    (`makeFlatMap`, `makeAgent`, `egoInput`, `botInput`, `hasAgent`,
    `worldSignature`, `k_test_tick_ns`) replaces the per-file copies in the
    client/server/host/session suites. Add new shared fixtures there.

13. **OPEN — main.cpp is ~1100 lines and owns three thread mains.** The three
    net-mode thread functions share most of their structure; extract into
    `app/session_*.{hpp,cpp}` (also the natural seam for Phase 5
    config-as-data). Do it as its own mechanical PR — no behavior change.

14. **DONE — TEMP client diagnostic removed** (playtest confirmed the fix).

15. **OPEN — `k_simulated_ping_ms` / `k_snapshot_hz` / `k_client_lead_ticks`
    are compile-time constants.** Move into the Phase 5 `GameConfig` with
    keybindings/resolution/map path. The lead constant should eventually come
    from a measured RTT (see netcode plan follow-ups).

## New since the cleanup pass

16. **NEW (needs playtest) — render-side correction smoothing.**
    `CorrectionSmoother` in `main.cpp`: a reconcile that moves the predicted
    ego no longer snaps — the delta decays exponentially (~60 ms half-life,
    >2 m treated as teleport and snapped). Applied in both networked paths at
    publish time only; the sim is untouched. Tune `k_decay_per_tick` /
    `k_snap_mm` by feel.
