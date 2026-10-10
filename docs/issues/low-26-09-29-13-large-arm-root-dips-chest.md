# Heavy large-arm root joint dips into chest box; no body test

Area: arms/animation
Where: large arm root (backpack_top); suit_geometry

The heavy's large root (pack front face, `backpack_top`) dips its joint sphere about 18 mm into the chest box; no test covers the large arm against the body; the expression `backpack_forward + backpack_half.forward` has no landmark name. Fix the clearance, add a body-clearance test and name the landmark.
