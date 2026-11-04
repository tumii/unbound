# Net series (2026-11-04)

Next: D1, O1

Plans: `PLAN-net-1-record-delta-codec.md`, then `PLAN-net-2-delta-every-snapshot.md` (sequential: net-2 needs net-1's codec). Neither is visible; no art critic.

## Decisions (taken without the developer)

## Open points (for the developer)

## Plans

### PLAN-net-1-record-delta-codec

`sync` gained `snapshotRecords` (a serialized `WorldState` cut into keyed records; `serializeWorldState` now joins them) and a keyed XOR run-length record delta codec with hostile-input checks and a fixed per-record allocation charge (`k_record_object_charge = 32`). Nothing on the wire changed; snapshot format stays 75 and the kernel hash is unchanged. One fix round (decoder Doxygen claim, record objects counted against the rebuild bound) plus one gap-closing header round (two-way pad-aware decode contract, platform-independent charge).

MERGED cabb4be, 550 unit + 2 smoke tests.

- STATUS: unchanged: nothing reaches the wire yet.
- issues: unchanged: no leftovers; all review findings fixed or dismissed as nits (inline comments in tests match repo practice; the smoke's every-agent-moves premise guard stays).
- PLAYTEST: unchanged: none in the plan.
- KEYS: unchanged: no bindings.
- MAP: touched: sync entry lists `:snapshot_records`, `:record_delta`, `snapshotRecords`.
- plan file: deleted.
- worktree and branch: removed.
- journals: none.
