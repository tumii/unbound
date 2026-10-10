# Client-side sound lead and hum input across machines

Area: audio
Where: lookAheadExplosions (src/unbound/app/session.cpp); src/unbound/app/sound_feed.cpp carveWork, LoopSource::carve_work, PlayerState

Client-side sound lead and hum input across machines. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Look-ahead explosion sound lead runs on authoritative paths only: The ~3-tick explosion sound lead (`lookAheadExplosions`) runs where `events()` exists (local, host); the networked client plays a remote sound when its event arrives (~RTT). Deterministic terrain-impact despawns could be led a few ticks client-side by forward-simulating the reconstructed trajectory; agent-hit despawns inherently arrive at RTT.
- [ ] (b) Attach hum pitch input is an app-side guess (carveWork): The hum's pitch input `LoopSource::carve_work` is derived app-side from consecutive velocities (`carveWork`: speed dissipation + turn rate over a reference constant), computed from interpolated remote state, so the same ride sounds different on every machine. Have the physics publish the real metric, energy dissipation rate at the attachment (friction/edge-hold/impact work per tick), as a `PlayerState` field carried by the snapshot (like `jetting`/`structure_supported`), derive the hum from it for every agent, and delete `carveWork`.
