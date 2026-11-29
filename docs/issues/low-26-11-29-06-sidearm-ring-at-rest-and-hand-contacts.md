# Side-arm ring hidden at rest and in the hand; hand contacts left

Area: arms/animation
Where: `src/unbound/render/entity_effects.hpp` (`sidearmHarnessDraw`), `src/unbound/animation/sidearm_hand.hpp` (`sidearmPivot`, `sidearmRing`, the put-away keys)

The ring is drawn only while the side arm is on its arc. Left open:
- a ring that reads at rest: the straight ring from the pin inside the forearm to the grip's lower back corner crosses the gun on every side arm, and no stadium width clears it (a stadium wide enough leaves the forearm from 30 mm and still cuts the thumper at 100 mm); needs a different pin or route, a design question for the developer;
- the held ring crosses the right hand (heavy 15 to 16 mm, medium 2 to 3 mm);
- the open thumb cuts the shotgun and the thumper at the hand-over (up to 12 mm);
- after the put-away the leaving palm brushes the resting gun (up to 6 mm, accepted for now), and the settled small-tube hold overlaps the resting side arm by 4 to 6 mm;
- the wrist crossbows' hand clearance with folded limbs is unmeasured.

Taste for the developer: on the arc the ring reads as a needle or fork at 720p on the light and medium.

Done when the ring reads at rest without crossing the gun and each hand contact is measured and either fixed or accepted in the headers.
