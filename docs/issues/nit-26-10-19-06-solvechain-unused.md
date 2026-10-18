# solveChain has no runtime user

Area: animation
Where: `src/unbound/animation/arm_chain.hpp` (`solveChain`)

The bounded FABRIK solver lost its last runtime caller with the carrier pairs; only tests use it. Done when it is removed or gets a user.
