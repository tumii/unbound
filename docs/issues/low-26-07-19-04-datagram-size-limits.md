# Keep snapshot, stats and game-event datagrams within one MTU

Area: netcode
Where: UdpChannel; k_stats message (net/messages), GameHost stats broadcast; k_game_events encoding

Keep snapshot, stats and game-event datagrams within one MTU. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) UDP snapshot fragmentation/chunking missing: `UdpChannel` assumes one message fits one datagram (<=64 KiB, realistically path MTU). A serialized snapshot that outgrows this is silently undeliverable; add chunking/fragmentation or bound snapshot size when worlds grow.
- [ ] (b) k_stats is one datagram and exceeds 1200 B from ~12 players: `k_stats` is one datagram: 107 bytes per row worst case, 858 B at the default 8 players, above 1200 B from about 12 players, 6850 B at the config maximum of 64. Split the batch so each datagram stays within one MTU.
- [ ] (c) k_game_events batch of 255 events is ~27 KB per datagram: A `k_game_events` batch of 255 events is about 27 KB in one datagram; fragmentation is out of scope. Cap the batch size to fit the MTU or split batches.
