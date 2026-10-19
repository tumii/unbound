# Boom blaster readability

Area: render-3d
Where: `src/unbound/render/renderer3d_impl.cpp` (shockwave part draw, `k_shockwave_part_alpha` in `render/visuals.hpp`), `unbound/modelling/weapon/weapon_geometry.hpp` (`k_boom_blaster_half_width`), the G3 gate (`FiringWeaponPoseClearanceTest`)

- [ ] (a) The cluster is too faint over dark backdrops and over a dark suit: from the target's eye at 3 m it vanishes against the heavy's body; over dark terrain it is a smudge, against the sky it reads well. Done when the seven-disc outline reads at 1-10 m over dark ground and a dark suit, still fading with distance and still taking a player's colour override. Related: 26-09-15-02, 26-10-18-01.
- [ ] (b) The charcoal slab is lost against the heavy and a night sky in third person (from the side it reads as a helmet fin); lit from above it is fine. The colour is the developer's (charcoal).
- [ ] (c) At level aim the slab reads as resting on the helmet: least head clearance 7.7 mm at pitch 0 (21 mm at 5 deg; the mortar 75 mm), G3 checks the head at margin 0. A visible gap needs a gate margin and a narrower half width. Developer call.
- [ ] (d) Taste: in first person the slab's faces are flat near-black and read as a hole in the view (the mortar's shaded green reads as an object).

Done when each item is fixed or decided.
