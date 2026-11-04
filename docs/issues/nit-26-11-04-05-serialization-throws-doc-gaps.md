# deserializeWorldState contract gaps

Area: sync
Where: `src/unbound/sync/serialization.hpp` (`deserializeWorldState` `@throws`), `src/unbound/sync/serialization.cpp` (`checkedNonNegativeNanos`)

From review of the expiry-ticks snapshot bit. Done when each item is fixed or accepted.

- [ ] (a) The `@throws` list does not name the deployable check that rejects any `half_extents` component <= 0 (`serialization.cpp`, `getDeployable`); a test writer learns it only from the error.
- [ ] (b) The header never says multi-byte fields are little-endian (only `snapshot_records.hpp` says so for the u32 counts); tests that patch an i64 in place rely on it.
- [ ] (c) `checkedNonNegativeNanos` throws "negative spawn_hold_remaining_ns" for every field it reads, including jump cooldown, overcharge and the flag return timer.
- [ ] (d) The `k_expiry_ticks` clause sits mid-list with its own inner "or", so where it ends and the suit_type item begins is unclear.
