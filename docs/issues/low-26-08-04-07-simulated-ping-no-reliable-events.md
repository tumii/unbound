# Simulated-ping local mode lacks the reliable event channel

Area: netcode
Where: `runPhysicsThread` in src/unbound/session/local_session.cpp, `LoopbackLink`

`runPhysicsThread` with `simulated_ping_ms > 0` (`GameConfig::simulated_ping_ms`; the default) carries only inputs, actions and full `k_snapshot` datagrams over its `LoopbackLink`: no `ReliableStream` and no `k_game_events` batches. So remote-projectile reconstruction (`RemoteProjectileReconstructor`) and event-derived sounds exist only in networked play; that mode samples remote projectiles from snapshots, with their round-density display artefact. Done when the loopback carries a reliable stream with the `k_game_events` batches, as a `GameHost` joiner gets them.
