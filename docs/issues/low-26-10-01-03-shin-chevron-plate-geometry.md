# Fix chevron lips, shin shell and boot pod geometry

Area: render-3d
Where: buildChevron, k_chevron_lip_share, k_glow_suit_seam, k_faint

Suit plate geometry (buildChevron, buildTubeShell). Done when each item below is fixed.

- [ ] (a) [buildChevron, k_chevron_lip_share, k_glow_suit_seam, k_faint] The medium/heavy chest and abdomen read as thick bright stripes, not lapping plates. Fix: thinner lips (`k_chevron_lip_share` 2 -> about 0.75, which is part of `buildChevron`'s contract) and a glow level below `k_faint` for `k_glow_suit_seam`. At 50 m the heavy reads as glitter. Done when the plates read as lapping at 3 m and do not glitter at 50 m.
