# Capsule wrap entry and skiLockFaceNear normal untested

Area: physics tests
Where: `src/unbound/physics/grapple_step.cpp` `wrapAnchorStructure` (rule 5 of `updateRopePivots`); `src/unbound/physics/ski_field_test.cc` `SkiLockFaceNearTest`

(a) Every capsule rope test enters through rule 3 (an owner leg sweep); none anchors the hook on a capsule and moves the owner behind the anchor's face, which rule 5 covers.
(b) The structured-wall case of `skiLockFaceNear` asserts only that a normal is returned, not that it is the wall's normal.
Done when both cases have a test.
