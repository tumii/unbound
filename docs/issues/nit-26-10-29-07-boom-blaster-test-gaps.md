# Boom blaster: test gaps around reach, suits and the kernel scenario

Area: physics, tests
Where: `src/unbound/physics/boom_blaster_smoke_test.cc` (`BoomBlasterRangeTest`), `src/unbound/physics/shockwave_test.cc`, `src/unbound/physics/kernel_identity_test.cc`

- (a) No test pushes a target beyond 25 m: the range test checks the flight against the row's own `range`, and the far target sits at 24 m. A target between 25 m and the row's range being pushed would pin the longer reach without naming the number.
- (b) The damage share is tested on the medium (unit) and the light (smoke), not the heavy; the formula is suit-independent, so this is cheap insurance only.
- (c) `kernel_identity_test`'s scenario never fires the boom blaster, so a change to the shockwave rows or push leaves the kernel hash unchanged.
- (d) Nothing checks at runtime that a dedicated server and a joined client agree on push damage; it holds by construction (the share is a compiled row, no rule message).
- (e) Nothing checks that a full-health standing light hit point-blank by every part keeps armor above 0; the margin is about 3 hitpoints, so a retune can break it silently and P-WPN-77 is the only check.

Done when each item is covered or consciously dropped.
