# Switch residual measured, not promised

Area: arms/animation
Where: unbound/modelling/suit/suit_geometry.hpp (`k_suit_geometries` handover paths and residual), src/unbound/animation/handover_layout.hpp (`handoverViolations`), src/unbound/animation/handover_pose.hpp (`handoverLegBox`)

The hand-held switch's promise model does not reach zero after the path search; the developer accepted the residual as measured (counts logged `[measured]` by `handover_layout_test`, light about 2.7k, medium 12.8k, heavy 25.6k entries, per case, leg, subject and kind).

- [ ] (a) Draw and stow legs: the gun sweeps through the waist, hip and chest on every gun of every suit. One ease drives both the centre and the turn, so the small stow's muzzle rolls down while the gun travels between back and hip; vias cannot change that. Needs a rule change (turn timed separately from the move, or the muzzle swung away first) or a stow/key orientation change.
- [ ] (b) Holders: brief unheld instants on medium and heavy stows outside the side-arm draw (smoke logs light 4, medium 44, heavy 28 frames); always-held is measured, not promised.
- [ ] (c) Forearms against the moving gun (hundreds per suit), joint-limit and reach misses, right palm `k_long` on the equip hand leg.
- [ ] (d) Seen in pictures: on the pistol draw the outgoing gun goes from the aim to the right hip in one 10 ms frame (the compressed side-arm rule); the stowing pair member swings forward to knee height before rising to the gun at the left hip; the medium pair's holding member loops under the medium gun across the right thigh on the direct switch.
- [ ] (e) The heavy's ready-pose arm segments differ from `body_proportions` (384.68 vs 385, 306.47 vs 305 mm), a mm-sized jump between ready and a solved hold.

Done when a follow-up plan makes the switch clip-free and always held, or each item is listed as accepted on `k_suit_geometries`.
