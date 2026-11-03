# Armory booths: leftovers from review

Area: tutorial/render
Where: `src/unbound/tutorial/director.{hpp,cpp}` (`advancePhase` `keep_on_anchor_move`, booth props), `src/unbound/render/course_prop.hpp`, `src/unbound/render/entity_effects.cpp` (`addCourseProp`), `maps/tutorial_source/gen_tutorial.py` (booth labels)

- (a) "Booth tools survive an anchor move" has no test: booths are live only from k_booths on and nothing after k_booths moves the anchor; test it when the finale adds phases after the armory.
- (b) Suit capsule props are centred 1.2 m above the booth floor, so the light and medium capsules float 0.2 and 0.1 m above it instead of standing on it.
- (c) `coursePropParts` (parts posed on the held envelope, then scaled x2 about the centre) has no test; a behavioural "every part lies within the scaled envelope" test is possible.
- (d) No director-level test covers an armour downgrade emptying positions, a large weapon refused on light, or mines/grapple/railgun/marker going to the arm (the pure functions and `setAgentSuit` are covered).
- (e) Stepping onto the armour booth of the suit already worn reapplies it and refills armour and energy (a free heal), as "equips on every entry" implies.
- (f) Overlapping translucent capsule cylinder and spheres blend twice where they meet.
- (g) Seen from the south at about 15 m, the grenade and mine labels behind the melee row merge into one illegible orange band; the MELEE label is overprinted by an EXPLOSIVE sub-line behind it, and SPEED LANCE nearly touches BOUNCY GRENADE.

Done when each item is fixed or consciously dropped.
