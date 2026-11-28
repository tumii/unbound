# The pistol's loose reload magazine hovers ahead of the left fist

Area: animation
Where: `src/unbound/animation/weapon_motion.hpp` (`pistolMagazinePose`), `src/unbound/animation/reload_hand.hpp` (`k_pistol_magazine_out_mm`)

- [ ] (a) During a light pistol reload (scene viewer, 400 ms after the reload starts) the magazine floats about 45 mm in front of the left fist and hangs well below it: the stand-off ahead of the fist uses the magazine's half diagonal, and the seated magazine grew to 126 mm tall (half height 30 to 63 mm), so the gap grew from about 17 to about 47 mm. It reads as a slab floating beside the hand.
- [ ] (b) The slide-out distance is derived from the magazine height and grew from 80 to 146 mm; the revolver's reload uses the same, taller placeholder.
Done when the loose magazine sits in or against the left hand. The pistol's magazine path is planned work (SA-7).
