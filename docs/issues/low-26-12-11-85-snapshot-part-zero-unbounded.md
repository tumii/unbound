# Snapshot part 0 holds every frame entry unsplit

Area: network (snapshot encoding)
Where: `src/unbound/sync/delta_parts.cpp` (`packDeltaParts`)

Deployables, flags and rubber patches always go into part 0, unsplit; only agents and rounds spill into further parts. A snapshot against an acknowledged base carries only the changed entries, so part 0 stays small. A snapshot without a base (after a join, a reconnect or a map change, until the first acknowledged tick) carries all of them. With 40 deployables part 0 is then estimated at about 3 KB, which `UdpChannel` sends as three fragments. One lost fragment loses the part: at 5 % loss about 86 % of such parts arrive (computed).
A tick without part 0 is not applied (`SnapshotIntake::takeNewest`), so the joiner waits for the next snapshot, 50 ms later, and that one is as large until a complete tick is acknowledged (by reading). The cost grows with the number of deployables and with the loss.

Fix candidates: spill these entries into further parts with a flag that says the frame is incomplete, or give the frame sections a part kind of their own. Either changes the snapshot layout and needs a new game version.
Done when no snapshot part exceeds one datagram whatever the number of deployables and rubber patches, or a measurement of joins at 5 % loss on a map full of deployables shows that the wait does not matter and that is recorded as a decision.
