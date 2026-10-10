# Predict own shots client-side and roll back rejected placements

Area: netcode
Where: src/unbound/client/snapshot_interpolator.cpp, `k_remote_interp_delay_ns` in app/session.cpp; client prediction of placements

Predict own shots client-side and roll back rejected placements. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Own projectiles display about RTT plus interpolation delay late: Your own projectiles are drawn from snapshots, so they appear ~RTT + interpolation delay (75 ms at 20 Hz) late. Predict own shots client-side. Done when an own shot appears at fire time and reconciles without a visible jump.
- [ ] (b) Rejected predicted placement stays on client until next full snapshot: A rejected predicted placement stays on the client until the next full snapshot. Roll it back on rejection.
