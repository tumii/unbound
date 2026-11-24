# Thin cyan slivers along thruster trunk outlines

Area: render-3d (striped tubes)
Where: `src/unbound/render/entity_effects.hpp` `addThrusters` (CORE `addStripedTube` over the trunk path)

Thin cyan lines run along trunk silhouettes at grazing angles, where a stripe on the far side shows past the outline: between the CORE light's inner main trunks (`generated/sv/backside-main-roots-3/f1_light_foot`) and below the heavy's front-row orbs (`e1_heavy_back1080`). Small, possibly older than the main-root layout; they will flicker in motion.
Done when no stripe shows along a trunk's outline from any camera.
