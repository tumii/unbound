# Thruster roots float when the camera is inside a suit

Area: render-3d
Where: `src/unbound/render/view_cameras.hpp` (`cameraInsideSuit`), `src/unbound/render/entity_effects.cpp` (`addThrusters`)

While the active camera is inside a suit's inflated capsule the body mesh and shells are skipped, but the thruster roots, trunks and orbs still draw, floating in the air (`generated/sv/deep-round-boot/after/extra/heavy_heelcap_clay/100.png`). For the heavy the hide volume reaches about 0.7 m from the axis at foot height, which is sword range. Done when the thruster parts follow the body's hide rule, or the floating parts are judged invisible in play.

Decided: while the camera is inside a suit, skip its thruster roots, trunks and orbs and keep the flames.
