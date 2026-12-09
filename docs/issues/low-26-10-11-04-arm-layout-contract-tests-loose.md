# Arm layout contract tests left loose

Area: test
Where: arm_layout_test.cc (`k_view`), arm_layout.hpp (steep-aim hold frame; the firing body model)

Promises in the headers that no test breaks by hand:
- [ ] (a) `k_view` at -89 is produced on the light only: placing a gun on the medium's and heavy's view ray from the header does not converge, because the steep-aim hold frame (`detail::holdFrame`) is not documented well enough to invert. Done when the hold frame is documented and the break runs on every suit.
- [ ] (c) The model's body distance equal to `posedBodyPartOutsideMm` on 200 sampled points per suit and pitch is untested; the body model is internal to arm_layout.cpp, so a test needs a public seam (a header function exposing the model's distance) first.
