# Side-arm harness clearance not met

Area: arms/animation
Where: `unbound/modelling/suit/sidearm_harness.hpp` (`k_sidearm_rest`), `src/unbound/animation/human_arm_pose.hpp` (`sidearmLink`, `sidearmHarnessPose`), `src/unbound/animation/sidearm_model.hpp` (`sidearmViolations`, `sidearmViolationAsserted`), `tools/arm_layout search --sidearm`

The side-arm clearance is measured, not promised. With the shipped rest rule `{5 mm, 5 mm}` the model leaves 240 / 321 / 231 asserted entries (light / medium / heavy); no rest pair in {5..20}² mm reaches zero (best: medium 248, heavy 179 at {20, 20}). Asserted, all suits, by (case, partner, kind), count and deepest mm:
- rest, impaler S: `k_strap` 92 (111), `k_gun_hand` 59 (12), `k_gun_gun` 41 (74), `k_gun_body` 20 (100)
- rest, impaler M: `k_strap` 71 (111), `k_gun_hand` 51 (11), `k_gun_gun` 35 (74), `k_gun_body` 10 (73)
- draw from impaler S: `k_strap` 73 (62), `k_gun_body` 25 (91); put-away to impaler S: `k_strap` 86 (55), `k_uneven` 39, `k_limits` 24, `k_gun_body` 20 (97), `k_limb` 4 (3)
- draw from melee / railgun, each: `k_gun_body` 16 (84), `k_long` 12 (up to 420 at pitch 89, light shotgun), `k_strap` 9 (62), `k_uneven` 9, `k_gun_gun` 4 (67 at pitch -89)
- put-away to melee / railgun, each: `k_strap` 8 (70), `k_gun_body` 8 (73), `k_gun_gun` 4 (68)
Reported, not asserted: `k_gun_transit` and `k_gun_tube` (tube switches in progress), `k_limits`/`k_uneven` in draw and put-away at |pitch| >= `k_sidearm_steep_pitch_deg` (60, accepted); `k_handover` is 0.

- [ ] (a) The rested side arm, its strap and the hand meet a held impaler S or M (the impaler's lower fin stands on the pistol's muzzle in pictures). Options: a different impaler fold, a per-weapon rest, or accepting the contact with its depth asserted.
- [ ] (b) At downward pitches (-60 to -89) the swinging gun passes through the body (hip and thigh, about 8 ms of the draw) and meets the outgoing melee or railgun.
- [ ] (c) `k_long` at pitch 89: the reach stretches the arm past its length on draws from melee and the arm slot.
- [ ] (d) `sidearmLink`'s precondition `det >= 1/8` has a thin margin: the game's right arms reach 0.150 at pitch +89 (small-gun hold, the draw from it, the put-away to it). Its `\pre` also says the rest translation is non-zero and off `t_a` "on every pose the game makes", which the tests show only on the sampled arms.
- [ ] (e) The model keeps one worst entry per (case, partner, side arm, pitch, kind), so the settled hold and a tube switch share the rest/small-gun group; the `{-150, 5}` break test keys on progress 0 and counts fewer entries than exist.

Done when the asserted count is 0 on every suit, or the remaining entries are accepted with their depths asserted.
