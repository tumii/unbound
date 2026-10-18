# Large-carrier guns: upper-left view block, hidden claws

Area: render-3d, arms/animation
Where: `src/unbound/animation/carrier_arm_pose.hpp` `carrierArmPoses`; `unbound/modelling/suit/hold_table.hpp` heavy `k_large` rows

Seen in scene-viewer shots at 1280x720 (heavy). Done when fixed or accepted by the developer.

- [ ] (a) In first person the chaingun L (15-20 % of the frame) and the mortar sit above eye level and blank out the upper-left quadrant, where airborne enemies are; the rule (cover <= 30 %) passes. The mortar shows as a flat green slab with no visible muzzle. A corrected picture keeps the upper half clear, the barrels coming in from the left edge at or below the crosshair. Developer's call (taste).
- [ ] (b) The large carrier's segments are hidden behind the head in every shot; only a claw shows under the barrels, so the L gun reads as floating above the shoulder.
