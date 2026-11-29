# Heavy: the falling revolver drum may graze the right fist

Area: animation
Where: `src/unbound/animation/reload_hand.hpp` (`detail::revolverOldDrumCenter`, `k_revolver_drum_fall`); `generated/sv/sidearm-reloads/fall/heavy/below_right/270..290.png`, `fall/heavy/front/290.png`

- [ ] (a) On the heavy, in the last 10 to 30 ms before the old drum is removed (progress about 0.34..0.4), the drum touches or nearly touches the right fist or wrist; the shots cannot tell a few-mm graze from near contact. Light and medium are clear. No test checks the old drum against the right hand.
Done when a test shows the old drum's parts clear of every right-hand box through the fall on every suit.
