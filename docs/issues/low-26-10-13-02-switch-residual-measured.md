# Switch residual measured, not promised

Area: arms/animation
Where: unbound/modelling/suit/suit_geometry.hpp (`k_suit_geometries` handover paths and residual), src/unbound/animation/handover_layout.hpp (`handoverViolations`), src/unbound/animation/handover_pose.hpp (`handoverLegBox`)

The hand-held switch's promise model does not reach zero after the path search; the developer accepted the residual as measured (counts logged `[measured]` by `handover_layout_test`, light about 3.2k, medium 13.7k, heavy 26.7k entries, per case, leg, subject and kind).

- [ ] (a) Draw and stow legs: the gun sweeps through the waist, hip and chest on every gun of every suit. One ease drives both the centre and the turn, so the small stow's muzzle rolls down while the gun travels between back and hip; vias cannot change that. Needs a rule change (turn timed separately from the move, or the muzzle swung away first) or a stow/key orientation change.
- [ ] (b) Holders: the left hand's catch point behind the right fist (`2·palm_half.forward + 60 mm`) runs past the gun's aft end, so on almost every left return the outgoing gun is held only by the right hand or the pair until the catch (`k_unheld` light 117, medium 345, heavy 341; the smoke logs 16, 116, 124 unheld frames). Always-held is measured, not promised.
- [ ] (c) Forearms against the moving gun (hundreds per suit), joint-limit and reach misses, right palm `k_long` on the equip hand leg.
- [ ] (d) Seen in pictures: on the pistol draw the outgoing gun goes from the aim to the right hip in one 10 ms frame (the compressed side-arm rule); the stowing pair member swings forward to knee height before rising to the gun at the left hip; the medium pair's holding member loops under the medium gun across the right thigh on the direct switch.
- [ ] (f) Pistol draw from a steadied gun: the right hand leaves the outgoing grip for the ready wrist in one frame at t=0 (about 286 mm) before the pistol blends in; a free hand should blend from where it was.
- [ ] (g) No direct tests for `carrierPairMemberTransition`, the blended `carrierPairMemberPose` overload, `bodySelfOverlapsInvolving` and `heldArmPoseKinds` (the model's speed-up rests on the last two giving the full model's findings).
- [ ] (e) The heavy's ready-pose arm segments differ from `body_proportions` (384.68 vs 385, 306.47 vs 305 mm), a mm-sized jump between ready and a solved hold.

Done when a follow-up plan makes the switch clip-free and always held, or each item is listed as accepted on `k_suit_geometries`.
