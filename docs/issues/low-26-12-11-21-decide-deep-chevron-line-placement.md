# Decide: should DEEP's chevron light line sit on the rim of the step or at the plate seam?
Area: render-3d, suits
Where: `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes`, seated chevrons: the lit band `min(6 mm, h/3)`, `chevronLipRise`); `src/unbound/render/plate_mesh.hpp` `k_chevron_lip_rise_mm`

Looking down at a DEEP suit from above, each lit chevron line sits on the outer rim of a dark step, like a lit edge, rather than in the seam between two plates, like light from a crack or lit piping.
Each seated chevron carries a lit band along its lower lip and a bevel that rises over the plate below (`chevronLipRise`), so from above the line rides the step's rim; head-on it sits right under the plate above.
Options: (1) keep the line on the rim; (2) move the lit band onto the plate's top slant, so it reads as a seam from above as well; (3) keep the rim and darken the step to sharpen the read. Judged at P-REN-48.
