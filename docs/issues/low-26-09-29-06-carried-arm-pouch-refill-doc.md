# carriedArmPouch Doxygen overstates the refill rule of step()

Area: physics
Where: carriedArmPouch (game/arm.hpp or physics)

`carriedArmPouch`'s Doxygen claims "the refill rule of `step()`", but `step()` spends one tick starting each refill, so dead refills are ~1 tick per item faster (about 1/600). Fix the wording or the rule.
