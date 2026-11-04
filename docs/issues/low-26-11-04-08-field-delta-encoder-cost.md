# Field-residual delta encoder doubles the host tick at 64 clients

Area: server, sync
Where: `src/unbound/server/game_host.cpp` (`GameHost::sendSnapshotTo`), `src/unbound/sync/record_delta.cpp` (the `k_fields` encode path), `src/unbound/sync/serialization.cpp` (`agentRecordLayout`)

Stress harness, 64 clients, 15 s, `drop`, `--tally`: average tick 7.9 ms and Budget 78.7 % with `k_fields` against 3.6 ms and 35.7 % with byte-coded agent entries, for about 6 % less server out (84.1 against 89.3 MB); max tick up to 71 ms. At 32 clients the Budget is about 11.6 %.

For every changed agent entry and every joiner, the encoder decodes the base and the target record in full to lay them out (`agentRecordLayout` builds a `PlayerState` and an unreserved field vector), then builds a byte body and a field body in temporary vectors. A public target record is the same for every joiner with the same base tick, so 63 of 64 of those layouts and bodies are repeated work; the base layout memo lives for one `encodeRecordDelta` call only.

Done when the 64-client Budget is back near the byte-coded figure, by one or both of:
- a host memo of public entry bodies per (target tick, base tick, record kind);
- codec-local savings with no wire change: a reserved field vector, a layout pass that does not build a `PlayerState`, bodies written without temporaries, layouts computed once per ring record.
