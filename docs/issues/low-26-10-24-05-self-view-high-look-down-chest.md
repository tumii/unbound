# First person at self_view high: chest and collar fill the look-down view

Area: render-3d
Where: `src/unbound/render/entity_effects.hpp` `addFirstPersonBody` (`SuitMeshScope::k_first_person_body`: whole suit minus head and jaw); shots in `generated/sv/self-view/` (`self_view_a_levels/`, `extras/`)

At `self_view = high`, looking down at -89 deg, the chest and collar sit between the eye and the legs. Level pitch and +60 are unaffected (pixel-identical to `med`). Done when each item is fixed or accepted, judged by first-person pictures at -89.

- [ ] (a) [heavy, mesh and body] The chest and collar cover the bottom 40-45 % of the screen; only the toe tips show; the left hand and the wrist laser box are hidden behind the chest. In `body` the top edge of the block is a straight line across the whole width, read as the near plane slicing the torso (`self_view_a_levels/heavy_{mesh,body}_high/pitch-89`).
- [ ] (b) [medium, mesh and body] The chest band covers about 30 % of the screen and hides both thighs; only the feet show (`self_view_a_levels/medium_{mesh,body}_high/pitch-89`). The light shows legs and feet as intended.
- [ ] (c) [skiing, medium mesh] The bottom third reads as the inside of a hollow box: splayed side walls, a ribbed floor, sliced corners with white slivers at the bottom corners; camera inside the collar geometry (`extras/ski_high_mesh/pitch-89`).
- [ ] (d) [jetting, mesh] The chest band hides the thruster flame streaks; only the glow discs show, so the jet cue is weak (`extras/jet_high_mesh`; body and capsule show the streaks).
- [ ] (e) [taste] Capsule at high from straight above: the contact shadow reads as two dots, like a pair of eyes, rather than a footprint (`extras/capsule_high_pitch-89`). Skiing, mesh at -60: the left forearm reads as a second gun barrel (`extras/ski_high_mesh/pitch-60`).
- [ ] (f) [heavy, first person at -60 and -80] A translucent ring spans the bottom of the frame with the feet showing through it (`generated/sv/hold-barrel-aim/fp_heavy_chaingun_m_p-60/1500.png`, `fp_heavy_chaingun_m_p-80/1500.png`); it reads as a near-camera disc, not as part of the suit.
