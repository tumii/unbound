# Medium side arm: eight airborne cases outside the right-arm joint limits (recorded deviation)

Area: animation
Where: `src/unbound/animation/held_arm_model.hpp` `heldArmRecordedDeviation`; `unbound/modelling/suit/hold_table.hpp` (medium `k_side_arm` keys); `tools/arm_layout/hold_search.cpp` `searchHold`

- [ ] (a) Eight cases of the full settled-hold set break the A4/A7 promise: medium, side-arm carrier, pistol or wrist crossbow, airborne at pitch -45, 40000 mm/s, directions 135 and 225, laser shown or not. The right arm is outside its joint-limit table (`k_limits`, depth 0); two of them (laser not shown, direction 225) also put the right upper arm 2.34 mm into the abdomen. A4 and A7 skip them through `heldArmRecordedDeviation`; the report still lists them. Searches of grip and pole shifts of every middle key found no row change that clears them without breaking a hold rule or another case.
Done when a search that measures driven states (airborne lean) inside `searchHold` finds medium rows that clear all eight, and the predicate and its skips are removed.
