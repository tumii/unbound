# Snapshot intake holds unbounded part bytes and re-creates forgotten ticks

Area: net
Where: `src/unbound/net/snapshot_intake.cpp` (`SnapshotIntake::add`, `rememberComplete`), `src/unbound/net/messages.cpp` (`decodeSnapshotPartHeader`)

Open (parts are on the wire):
- [ ] (a) `add` bounds ticks (`k_max_ticks`) and parts per tick (255) but not bytes: a part datagram may be a reassembled fragmented payload of about 75 KB, so a hostile or buggy server can make the intake hold about 150 MB. A per-part size limit (the host's part budget) closes it.
- [ ] (b) A late duplicate part of a tick `rememberComplete` already forgot is held again as a new tick; a single-part tick is then re-remembered and re-acked, a multi-part one occupies a slot until evicted.
- [ ] (c) `decodeSnapshotPartHeader` ignores `base_tick_ns` when `has_base` is 0 instead of rejecting a nonzero value the layout says is 0.
