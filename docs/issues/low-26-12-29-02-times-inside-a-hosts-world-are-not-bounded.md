# Times inside a host's world are not bounded

Area: sync, session
Where: `src/unbound/sync/serialization.cpp` (`getTick`, `getOptTick`, `getNanos`), `src/unbound/net/messages.cpp` (`decodeSessionInfo`), `src/unbound/shell/spawn_hold.hpp` (`spawnHoldFromDelay`)

The world's own tick is refused outside [0, 2^62] ns, but the times inside its entities (`spawn_timestamp`, `last_damage`, `left_map_at`, ...) take any 64-bit value.
The client's prediction subtracts them from the world tick, for example in `physics/projectile.cpp` (`contactRule`, the age of a round) and `physics/vitals_step.cpp` (the time since the last damage).
`decodeSessionInfo` takes any double as `respawn_delay_s`, and `spawnHoldFromDelay` rounds it to nanoseconds.
A server that sends extreme values causes a signed overflow or an out-of-range conversion, which is undefined behaviour or an unspecified value; an honest one never does.
Found by reading; not reproduced.
The world reader is shared with recordings, so the bound must keep every valid recording loading.
Done when these times and the respawn delay are refused outside a range the client's arithmetic can hold, with decoder tests at the bounds and a recording that still loads.
