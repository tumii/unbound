# Low round solids still launch a walking suit

Area: physics step-up
Where: `physics/step_up.hpp` `classifyLedgeContact`

Done when the developer has decided whether low round solids step, and the code follows.

- [ ] Decide: a lying pipe, a sphere or a frustum side within step height classifies as a face and launches like a ramp (probe step-height-4 `pipe150`: max z 894–1076 mm for a 150 mm pipe); the step rule only covers edges with a flat top above.

Decided (plan-sized): a walking suit steps over curved faces under step height (extend `classifyLedgeContact`).
