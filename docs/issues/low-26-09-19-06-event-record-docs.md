# Document DeathEvent attribution and FireEvent rounding

Area: docs
Where: DeathEvent; src/unbound/physics/events.hpp FireEvent

Done when both event headers state the rules below and tests pin them.

- [ ] (a) `DeathEvent`'s doc does not state the same-tick attribution rule (last event with amount > 0), so no test pins that a zero-amount event never wins attribution. Document it and add the test.
- [ ] (b) No header states how `FireEvent::position` / `velocity` round the muzzle point and launch velocity to integer mm, so round-vs-aim tolerances in smokes are borrowed (1 mm). Document the rounding.
