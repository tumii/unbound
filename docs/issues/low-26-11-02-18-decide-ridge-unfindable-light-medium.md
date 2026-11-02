# Decide: the spine ridge cannot be found at 5 m on the light and medium

Area: render-3d, suits
Where: `src/unbound/render/pack_ridge.hpp` `buildSpineRidgeMesh`, `src/unbound/render/core_muscle.hpp`, utility arm root in `unbound/modelling/suit/suit_geometry.hpp`; shots in `generated/sv/pack-ridge-armour/`

From behind and on a quarter at 5 m, only the striped utility arm reads on the spine of the CORE light and medium: the arm lies over the ridge's upper half, and the skin matches the back (`close/core/light/back_5000/100.png`, `close/core/medium/back_5000/100.png`, `extra/core_medium_quarter_5000/100.png`). DEEP shows the same on the light; on the medium only the two lit seams read (`extra/deep_light_back_5000/100.png`, `extra/deep_medium_back_5000/100.png`). The heavy reads clearly: its arm stands off the centre.

Choose: a visible ridge edge beside the arm, the arm no longer lying along the ridge, or accept it.

Done when the developer has chosen and that has landed.
