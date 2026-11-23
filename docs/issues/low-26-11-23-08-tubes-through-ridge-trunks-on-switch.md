# Tubes pass through the ridge thruster trunks during a switch

Area: animation, render-3d
Where: `src/unbound/animation/tube_switch.hpp` (`tubeCurves`), `src/unbound/render/thruster_root.hpp` (ridge trunks)

On the switch paths the tube arms pass through the ridge thruster trunks: least clearance light -36.5, medium -34.1, heavy -41.7 mm (rest trunks, measured by a probe). At rest the drawn small-slot stubs clear the trunks (light 9.9, medium 10.1, heavy 2.0 mm; probe only) and the heavy's stowed hook sits about 2 mm off its right trunk. No test measures tube against trunk: animation cannot see the trunk geometry, and `thruster_root.hpp` exposes none.
Done when the switch paths clear the trunks, or the developer accepts the crossing, and rest clearance against the trunks is asserted through a public trunk-geometry accessor.
