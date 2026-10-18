# Stow heights no longer follow the stow floor

Area: arms/animation
Where: `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows` stow heights), `derivedStowFloor`, `stowFitDeferred`, `suitThrusterStowViolations`, `arm_layout.hpp` `armLayoutStowsAt`, `thruster_layout_check.cpp`

The small and medium stows are literal heights in the tube rows; `armLayoutStowsAt` and the thruster layout check still move the small stows with a candidate stow floor, a dependency the runtime no longer has. The orb-ball-versus-stow check is logged `[measured]` on the medium and heavy (`stowFitDeferred`) and asserted on the light.
Done when the stows derive from one rule that the layout checks share (or the checks stop modelling the floor), and the ball-versus-stow check is asserted on every suit.
