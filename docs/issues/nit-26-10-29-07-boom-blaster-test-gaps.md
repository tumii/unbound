# Boom blaster: push-damage agreement and the light's armor margin untested

Area: physics, tests
Where: `src/unbound/physics/boom_blaster_smoke_test.cc`

- (d) Nothing checks at runtime that a dedicated server and a joined client agree on push damage; it holds by construction (the share is a compiled row, no rule message). Drop the item (recommended) or add an end-to-end loopback test.
- (e) Nothing checks that a full-health standing light hit point-blank by every part keeps armor above 0; the margin is about 3 hitpoints, so a retune can break it silently and P-WPN-77 is the only check. Leave it to the playtest (recommended unless it is a design invariant) or pin it in a test that fails on a retune.

Done when each item is covered or consciously dropped.
