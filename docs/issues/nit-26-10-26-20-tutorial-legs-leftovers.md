# Tutorial legs: leftovers from review

Area: tutorial/server
Where: `src/unbound/server/game_server.cpp` (`setAgentArm`); `src/unbound/tutorial/map_test.cc`, `director_test.cc` (wall-lock setup)

- (a) Wall lock: an airborne body 1 m off a leg A wall with the side key held and no sideways speed never locks (the side key gives an airborne body no sideways speed); the committed tests and the director recipe add a 2 m/s drift toward the wall. No test shows a lock reached with jet plus side key; P-MOD-14 step 2 checks it by hand.
- (b) `setAgentArm` does not reset `live.slots.magazine_rounds[k_arm]` when the arm slot changes from empty to a k_weapon arm; its doc is silent. Unused today (the tutorial grants only grapple and rubber grenade, after `setAgentWeapons`).
- (c) The rubber-bounce and wall-ride recipes teleport the ego into the zone on the tick of use; only leg B has an end-to-end latch test through a real technique.

Done when each item is fixed or consciously dropped.
