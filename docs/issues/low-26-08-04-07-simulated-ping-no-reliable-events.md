# Simulated-ping local mode lacks the reliable event channel

Area: netcode
Where: `runPhysicsThread` in src/unbound/session/local_session.cpp, `LoopbackLink`

`runPhysicsThread` with `k_simulated_ping_ms > 0` does not carry `k_events` (`LoopbackLink` needs a `ReliableEventSender` on the in-process host side), so remote-projectile reconstruction and event-derived sounds exist only in real play; that mode still samples remote projectiles from snapshots (the old round-density display artifact persists there only). Done when the loopback carries the reliable event channel.
