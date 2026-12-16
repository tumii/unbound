# A body resting on an arc or bend top tunnels through a wall later in the tick

Area: physics
Where: `src/unbound/physics/body_contacts.cpp`, `isConvexSolid` and the overlap path of `resolveBodyContacts` step (4)

A start touching a floor face counts as a start touch (and slides, sweeping on) only on convex solids. On an arc or bend (a pipe walkway) the same start is an overlap: the body takes the end pose and only the contacts found there, so a thin wall standing on the walkway between start and end is passed through at full speed. Documented in `body_contacts.hpp` and pinned by `StartTouchOnAnArcFloorIsAnOverlapThatTakesTheEndPose`. Done when a body resting on an arc or bend top is stopped by a wall later in the same tick, pinned by a test.
