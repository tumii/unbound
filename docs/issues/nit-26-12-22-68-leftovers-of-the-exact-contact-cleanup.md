# Leftovers in the tests and comments of the exact contacts

Area: physics
Where: `src/unbound/physics/surface_contact_test.cc`, `src/unbound/physics/grapple_step.hpp`

- `ABodySphereTouchingAGridBoxFaceAndOneMillimetreFartherMatch` can hardly fail: a structure's grid box lies at least 2 mm outside it, so a sphere at the box face touches nothing, and a grid that drops the structure gives the same empty result. `ContactsAndSupportMatchTheGridlessSetAroundTheMap` covers real contacts.
- `applyGrappleTethers`: "a blast that reaches the rope cuts it" holds for explosive, impulse and shock payloads with a clear line only, as `cutRopesByDamage` says.
- `updateRopePivots`: "over hundreds of mm along the pipe" is up to 1909 mm on a rounded lip; "26 degrees at a flat rim" stands twice.
- `updateRopePivots`, step 4: that a leg leaving a round pivot along a tangent cannot cross its structure is not checked for a tapering frustum.
Done when the test compares a contact that exists and the sentences are right.
