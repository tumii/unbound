# Carrier pair clearance and reach measured, not promised

Area: arms/animation, modelling
Where: unbound/modelling/suit/suit_geometry.hpp (`k_suit_geometries` pair rows), src/unbound/animation/carrier_layout.hpp (`carrierPairViolations`), tools/arm_layout/pair_search.cpp

The searched carrier-pair layouts do not reach zero violations in the promise model; the counts are logged by `carrier_layout_test` (`[measured]`), not asserted.

- [ ] (a) Own-gun clearance at rest and at the keys (`k_link_stow` against the member's own gun) is the largest group on every suit. Stows lie across the back and are wider than the pack, so roots on the pack's side edges sit inside the gun's span, and many guns have no clean rest stand-off at any index. It points at the stow geometry or the root rule on the pack's side edges, not at the search.
- [ ] (b) Reach to the keys (`k_unreached`) on the medium and heavy, as far as the reach-first search leaves it: see the counts in `carrier_layout_test`'s log.
- [ ] (c) `k_link_pack` against the pack and `k_link_human` against the holding right forearm at `k_hand_over`.

- [ ] (d) Seen in pictures with reach ranked first: on the medium and heavy a medium-pair link crosses the right forearm and the melee rest whenever the small gun is drawn (third-person view, every draw); on the heavy a link passes through the gun at `k_hand_back`, and at rest the long chains crumple into a tangle behind the stows. The light is clean. Ranked by clearance instead, the heavy's pairs reach no key and the medium pair none.

Decide: which frozen geometry gives (stow placement, root rule, pair lengths), or accept the residual per suit.
