# Tutorial respawn facing: test coverage gaps

Area: tutorial
Where: `src/unbound/tutorial/director.cpp` (`spawnEgo`, respawn yaw), `src/unbound/tutorial/director_test.cc`

Done when each item is covered or decided.

- [ ] (a) The no-heading case (face-zone centre within `k_respawn_face_min_mm` of the respawn anchor) has no test; a synthetic map with a face zone centred on the anchor, using the named constant, would cover it.
- [ ] (b) Respawn headings are tested at legs A and B, k_grab and k_capture only; the roof facing the pipe mouth at k_map, the top floor facing the tunnel entrance and the bot ring at k_bots are not, and the smoke covers two pillars, not every pillar through leg E.
