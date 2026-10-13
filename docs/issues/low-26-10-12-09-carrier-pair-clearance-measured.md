# Carrier pair residual clipping accepted until the link meshes

Area: arms/animation, modelling
Where: unbound/modelling/suit/suit_geometry.hpp (`k_suit_geometries` pair rows and residual list), src/unbound/animation/carrier_layout.hpp (`carrierPairViolations`), tools/arm_layout/pair_search.cpp

The carrier pairs reach every key on every suit; their clearance is measured, not promised (`carrier_layout_test` logs the counts `[measured]`). The developer accepted the residual clipping until the link meshes land; the per-suit list and what was tried (keys, root insets, stows) are on `k_suit_geometries`.

- [ ] (a) Medium and heavy: own-gun clips at rest and at the keys (members hold each gun at its end faces); the resting medium pair grazes the right upper arm and the small pair the right forearm while the right hand is at the hand-over key.
- [ ] (b) Heavy: both pairs pass through the large arm's hanging guns (mortar deepest) and form a tangle over the stowed guns behind the pack; the least readable silhouette of the three suits.
- [ ] (c) Every suit at rest: the members stand out sideways past the hips and (medium) about 0.5 m past the shoulders, visible from the front; no clipping, but the class silhouette widens. Correct: members within the pack's width while holding.
- [ ] (d) Unconfirmed in pictures: on the heavy at hand-back the arriving left member may graze the left thigh's outer edge (`heavy_back_near` 390 ms); on the light at hand-over the right member's top link ends beside the right forearm.

Done when the link-mesh pass revisits pair shape and these read clean, or each is listed as accepted on `k_suit_geometries`.
