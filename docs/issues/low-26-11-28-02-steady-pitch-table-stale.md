# Heavy steady pitch intervals are stale against the search

Area: arms/animation
Where: `unbound/modelling/suit/steady_pitch.hpp` (`k_steady_pitch_intervals`), `tools/arm_layout` (`search --suit heavy --steady`)

Today's `search --suit heavy --steady` on an unmodified tree prints a lower `min_deg` than the table for six heavy rows (found by the planner's probe `sidearm-support-1`):
- [ ] (a) chaingun S -85 (table -75), chaingun M -89 (table -80);
- [ ] (b) disc launcher S -85 (table -75), disc launcher M -89 (table -80);
- [ ] (c) shuriken launcher S -85 (table -70), shuriken launcher M -89 (table -80).
- [ ] (d) No test compares the table with the search, so the table can drift again unnoticed.
Done when the table matches the search (or the difference is recorded) and a test or tool check guards it.
