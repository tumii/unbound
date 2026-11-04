# Snapshot tick bound leaves no room for part headers

Area: net
Where: `src/unbound/net/snapshot_intake.hpp` (`k_max_snapshot_tick_bytes`)

Done when the per-tick bound is the record delta's rebuild cap plus the headers of the most parts a tick can have (255 × `k_snapshot_part_header_bytes`), or a test shows a tick at the cap is accepted.

`k_max_snapshot_tick_bytes` counts whole datagrams, headers included, but equals the record delta's 1 MiB rebuild cap exactly, so a legitimate tick whose delta is near the cap is rejected by up to 255 × 32 bytes. Real ticks are far below 1 MiB; no practical effect today.
