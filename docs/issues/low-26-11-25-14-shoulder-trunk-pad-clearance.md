# Shoulder trunks run close to the arm pads

Area: render-3d, suits
Where: `src/unbound/render/thruster_root.hpp` (shoulder rule), `src/unbound/render/entity_effects.cpp` (`addThrusters`, the CORE shoulder lead-in)

- [ ] (a) CORE light: the drawn shoulder path (lead-in and trunk at idle) clears the utility arm's pad cone by 3.29 mm; from above both trunk bases read as touching the arm's root (`generated/sv/backside-shoulder-waist-roots/r2_light_flange_top`). Medium clears by 20.17 mm.
- [ ] (b) Heavy: the shoulder lead-in, which continues the trunk into the anvil's rear corner, grazes its arm pad by 0.12 mm; the trunk itself clears by 16.13 mm. The pad-cone clause covers trunk samples only, not the lead-in.
Done when both clear visibly (moving the light's shoulder root or arm, shortening the heavy lead-in) or the developer accepts them (P-REN-128).
