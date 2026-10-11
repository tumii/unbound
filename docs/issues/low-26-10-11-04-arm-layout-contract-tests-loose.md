# Arm layout contract tests left loose

Area: test
Where: arm_layout_test.cc (`k_view`, `k_root`), layout_search_test.cc (`armRootStartAdmissible`), thruster_layout_check_test.cc (`armSocketFlameHits`), arm_layout.hpp (steep-aim mount basis)

Promises in the headers that no test breaks by hand:
- [ ] (a) `k_view` at -89 is produced on the light only: placing a gun on the medium's and heavy's view ray from the header does not converge, because the steep-aim mount basis (`detail::mountPoint`, `aimBasis`) is not documented well enough to invert. Done when the basis is documented and the break runs on every suit.
- [ ] (b) `k_view`'s arm branch (an arm segment within r of the view ray) is never triggered; the test puts only the held gun on the ray.
- [ ] (c) The model's body distance equal to `posedBodyPartOutsideMm` on 200 sampled points per suit and pitch is untested.
- [ ] (d) `k_root` obstacle 2 (the neck) has no hand-made break.
- [ ] (e) `armRootStartAdmissible`'s posed head-margin clause is never shown to reject: the helmet probe is already rejected by `armRootRelationsHold`.
- [ ] (f) The socket flame-axis test places the root a fixed 100 mm out, relying on the flame length; derive the placement from `k_thruster_flame_length`.
