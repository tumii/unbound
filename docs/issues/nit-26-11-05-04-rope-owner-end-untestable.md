# The grapple rope's owner end has no public seam, so its plane-aware formula is untested

Area: physics, tests
Where: `src/unbound/physics/grapple_step.cpp` `ropeOwnerEnd` (file-local); documented in `grapple_step.hpp` (file comment and `advanceGrappleHook`) as `grappleMuzzlePoint(owner, weaponAimOf(owner, effectiveConstraint(world).plane).frame)`

From the tester (high confidence): the owner end only shows indirectly, as the owner-leg sweep start in `updateRopePivots`, a pivot insertion or the range retract. Telling the plane-aimed owner end from the unclamped one in a test would need a structure placed within centimetres of a pivot insertion, with undocumented geometry, so the header's formula is not pinned.

Done when the owner end is reachable from a public, documented function (for example `grappleOwnerEnd(WorldState const&, std::size_t owner_index)`) and a test pins it in a clamped world with a steep aim behind the slice, or when a test pins it through an existing observable.
