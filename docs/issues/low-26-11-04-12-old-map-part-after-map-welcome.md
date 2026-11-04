# An old-map snapshot part reordered past the map-change Welcome is applied to the new map

Area: net
Where: `src/unbound/app/session.cpp` (Welcome case, the `was_reconnect || was_map_change` intake clear; batch-end `takeNewest`)

A map change clears the session's `SnapshotIntake` and sets `last_applied_snapshot_ns = -1` at the Welcome. A `k_snapshot_part` of the old map that UDP delivers after that Welcome is held and, with part 0 and its base (or an empty base), applied: its tick is far above the new world's, so `last_applied_snapshot_ns` jumps past the new map's ticks and no new-map snapshot is applied until the new clock passes it. Parts carry no map generation to reject it by. Rare (needs reordering across the reliable Welcome); the per-datagram path had the same hole.

- [ ] Reject parts of the previous map generation, or accept after a map change only ticks at or above the Welcome's world.
