# Fix chevron lips, shin shell and boot pod geometry

Area: render-3d
Where: buildChevron, k_chevron_lip_share, k_glow_suit_seam, k_faint; shin chevrons, ankle front; shin tube shell, ankle pods; buildTubeShell keep-out contract; shin tube shell (medium, heavy)

Suit plate geometry (buildChevron, buildTubeShell). Done when each item below is fixed.

- [ ] (a) [buildChevron, k_chevron_lip_share, k_glow_suit_seam, k_faint] The medium/heavy chest and abdomen read as thick bright stripes, not lapping plates. Fix: thinner lips (`k_chevron_lip_share` 2 -> about 0.75, which is part of `buildChevron`'s contract) and a glow level below `k_faint` for `k_glow_suit_seam`. At 50 m the heavy reads as glitter. Done when the plates read as lapping at 3 m and do not glitter at 50 m.
- [ ] (b) [shin chevrons, ankle front] A teardrop of bare undersuit shows inside the V of the lowest shin chevron at the ankle front on the light and medium suits. Fill the V down to b, or let the stack end below b (envelope change).
- [ ] (c) [shin tube shell, ankle pods] Clearing the ankle pods raises the whole stack of the heavy and cuts the tube, leaving about 10 cm of bare ankle front and back. Fix: trim only the pod-side wing and end the outer tube facets just above the pod sphere (replacing the raise rule).
- [ ] (d) [buildTubeShell keep-out contract] The boot pod does not sit in the rear tube's notch. The knee notch and the pod window are separate openings, the keep-out cut leaves a dark crack with open rims, and the pod hangs beside the leg. Fix: merge keep-out intervals near the notch into it, cut only facets meeting the pod's swing, close cut ends. This changes `buildTubeShell`'s keep-out contract and also removes the 2-22 mm slivers.
- [ ] (e) [shin tube shell (medium, heavy)] The shin shell of the medium and heavy is open at the back and shows a black interior (back_three_quarter views of the medium, side view of the heavy). First to reopen. Close the shell or shade the interior.
