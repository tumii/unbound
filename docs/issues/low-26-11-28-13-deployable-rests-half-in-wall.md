# A fallen deployable can rest half inside a wall or fall past a ledge

Area: physics
Where: `src/unbound/physics/deployable_fall.cpp` (`stepDeployableFall`: walls and floors tested at the centre point and centre column only)

- [ ] (a) After a head-on stop at a wall the centre is just short of the face, so half of the deployable's box sits inside the wall; a protector shows this plainly. P-MOD-85 d ("never inside the rock") may fail on it.
- [ ] (b) A deployable whose centre column is over a void but whose box overlaps a ledge falls past the ledge.
A rope hooked to a deployable that stops half inside a wall snaps, because its hook is then in the wall.
Both follow the plan as specified (criterion: the centre never ends inside solid). Done when the fall tests the box against walls and floors, or the developer accepts the centre rule.

Decided (plan-sized): test the deployable's box against walls and floors, via a plan.
