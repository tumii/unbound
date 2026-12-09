# Melee swing during a weapon switch overrides outgoing left-hand hold

Area: arms/animation
Where: physics/action_gate.cpp:meleeGate

A melee swing started mid-switch takes the left hand and overrides the left-hand hold of the outgoing gun (small gun on the normal path, medium gun on its own-flank path), so the gun floats for up to t < 1/2 of the switch. `meleeGate` does not check for a switch in progress. Done when a swing during a switch either is gated or does not release the outgoing gun's left-hand hold, with a test.

Decided: animation only: the outgoing gun keeps its left-hand hold until the switch reaches t >= 1/2, then the melee grab takes the left hand. No sim change; `meleeGate` stays as it is.
