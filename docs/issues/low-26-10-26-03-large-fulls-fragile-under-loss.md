# Large full snapshots are fragile under packet loss

Area: net
Where: `src/unbound/server/game_host.cpp` full snapshot send (`serializeWorldState(..., k_full)`)

A full snapshot that needs about 9 fragments arrives whole only about 63 % of the time at 5 % loss. Deltas keep play going, but a lossy link can wait several full periods for a baseline.

Done when large fulls are sent less often, split into independently useful parts, or otherwise survive 5 % loss at 16 agents most of the time (P-NET-13 on a lossy link).
