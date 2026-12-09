# Ballistic aim solver reachability, pick, cost and loadout

Area: weapons
Where: src/unbound/physics/ballistic_aim.hpp; `closest_mm` in src/unbound/physics/ballistic_aim.hpp; ballistic aim solver; reuse cache for the laser tilt; `ballisticAimApplies`, `capacityHolds`

Ballistic aim solver reachability, pick, cost and loadout. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Ballistic aim solver ignores fuse and lifetime: The solver ignores fuse and lifetime: grenade launcher L marks beyond ~190-200 m count as reachable but the grenade bursts in the air short of them. Done when reachability accounts for fuse/lifetime, with a test.
- [ ] (b) Out-of-reach ballistic pick counts travel below the floor: The out-of-reach pick counts travel below the floor (`closest_mm` over the whole flight), so the chosen arc is not necessarily the one that lands nearest. Done when only flight above the floor counts, or the behaviour is documented as intended. Decided: count only flight above the floor (sim-side solver: kernel hash may move).
- [ ] (c) Ballistic solve cost: up to ~180k flight steps per heavy per tick: A far out-of-reach mark costs the mortar, grenade launcher L or impaler L up to ~178k flight steps (~2-3 ms) in one tick. A heavy moving faster than ~2 m/s defeats the reuse cache and is solved every tick. Fine for one heavy, but several bot heavies lobbing in one tick add up. No timing probe exists. Done when the worst case is measured (several heavies, far marks) and either bounded or accepted in a comment with the number.
- [ ] (d) ballisticAimApplies true for an over-capacity loadout: `ballisticAimApplies` returns true for an over-capacity loadout (a large weapon on a light/medium suit). Admission (`capacityHolds`) keeps it out of play, but fixtures and tools can reach it. Done when it returns false there or the precondition is documented/asserted.
