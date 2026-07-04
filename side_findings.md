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

5. **DONE — explosion age skew + choppy remote projectiles (needs playtest).**
   `client/snapshot_interpolator.{hpp,cpp}`: remote entities play back on a
   remote clock trailing the newest snapshot by 1.5 periods (75 ms at 20 Hz),
   projectiles lerp by id between bracketing frames (no extrapolation — they
   freeze if snapshots stop), and all timestamps are re-based onto the
   predicted local clock so explosion fades read true remote ages. Wired into
   `runClientThread`; 6 unit tests. Tune `k_remote_interp_delay_ns` in
   `app/session.cpp`. Follow-up unchanged: own-shot prediction (your own
   projectiles still display ~RTT+delay late).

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

13. **DONE — main.cpp split.** The three thread mains + session types/helpers
    moved to `app/session.{hpp,cpp}` (SDL-free `:session` cc_library; the
    render dep is only hud.hpp's PhysicsTickTiming header). main.cpp is the
    app shell (SDL/ImGui window, input sampling, render loop), ~490 lines.
    NOTE: the hand-edited tuning constants (`k_simulated_ping_ms`,
    `k_snapshot_hz`, spawn height, tick-budget warn) now live at the TOP of
    `app/session.cpp`.

14. **DONE — TEMP client diagnostic removed** (playtest confirmed the fix).

15. **OPEN — `k_simulated_ping_ms` / `k_snapshot_hz` / `k_client_lead_ticks`
    are compile-time constants.** Move into the Phase 5 `GameConfig` with
    keybindings/resolution/map path. The lead constant should eventually come
    from a measured RTT (see netcode plan follow-ups).

## New since the cleanup pass

17. **DONE — host's dead ego no longer lingers as a corpse.** stepWorld used
    to retain the `k_ego_agent_id` agent through death (pre-`has_body` the app
    detected death via the retained body's armor); found in the 2026-07-04
    playtest as "bodyless works for client, not for host's ego". Every dead
    agent is pruned now; respawn re-adds by stable id. Regression:
    `game_server_test` `DeadEgoIsPrunedAndRespawnsById`.

16. **NEW (needs playtest) — render-side correction smoothing.**
    `CorrectionSmoother` in `main.cpp`: a reconcile that moves the predicted
    ego no longer snaps — the delta decays exponentially (~60 ms half-life,
    >2 m treated as teleport and snapped). Applied in both networked paths at
    publish time only; the sim is untouched. Tune `k_decay_per_tick` /
    `k_snap_mm` by feel.
