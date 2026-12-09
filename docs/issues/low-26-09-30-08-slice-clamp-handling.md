# Slice and circle clamp edge cases

Area: physics
Where: structure push-out in `resolveBodyContacts` (src/unbound/physics/body_contacts.cpp); clamped slice handling in src/unbound/physics (`Slice`); slice chord-end clamp in src/unbound/physics

Clamp behaviour in the physics slice/push-out code; done when each is contained or bounded, with tests.
- [ ] (a) Structure push-out after the circle clamp is not re-clamped: A structure push-out applied after the circle clamp is not re-clamped: the body can end up to 17.4 mm outside the play circle at the corner-tower wedges (documented, no bound promised). Done when the final position is re-clamped or a bound is promised in the header and tested. Decided (plan-sized): re-clamp after the structure push-outs (sim change).
- [ ] (b) Caller-supplied clamped slice missing the play area is not contained: A caller-supplied clamped slice that misses the play area is not contained. Unreachable in play (networked sessions use `Slice{}` through the map origin, inside every shipped map), so only fixtures and tools can hit it. Done when the case is contained or its precondition is asserted/documented.
- [ ] (c) Chord-end clamp counts full along-line speed as head-on impact: A chord-end clamp counts the full along-line speed as head-on impact, so oblique side-view slices take more damage than the geometry warrants. Done when the impact speed uses the normal component of the clamp, with a test.
