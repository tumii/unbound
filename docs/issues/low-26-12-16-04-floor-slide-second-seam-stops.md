# A second flush seam in one tick can stop a body sliding along structure tops

Area: physics
Where: `src/unbound/physics/body_contacts.cpp`, `resolveBodyContacts` step (4), `mid_slide_left`

Step (4) allows one mid-sweep floor slide per tick. Gliding onto a flush neighbouring top registers as a hit only when rounding leaves the capsule a hair inside it, and each box rounds in its own local frame, so boxes with the same top but different centres differ. A pressed body crossing two such seams in one tick (tiles narrower than about 0.5 m at 50 m/s) stops at the second and loses the rest of the tick, against the header's promise that it keeps its whole move along a floor. Reasoned from the code, not reproduced. Done when a body sliding across two flush seams of differently centred boxes in one tick keeps its whole move, pinned by a test.
