# Decide: helmet optics read as a smile; heavy corner optics nearly touch

Area: render-3d
Where: `unbound/modelling/suit/body.hpp` (`buildEyeOrbs`, `k_eye_line_step`, `k_eye_corner_out`, `k_eye_corner_up`); shots in `generated/sv/armor-1-eyes/` (`shoot.sh` beside them)

Art review of the optic cluster (two falling lines, 3 / 4 / 5 per side). Done when the developer has judged the heavy front shot and each item is changed or accepted.

- [ ] (a) [all suits, front, 1.2 m and 5 m] The V of evenly sized dots on the blank faceplate reads as a smiling mouth, not as insect eyes; the heavy's two corner optics sit almost level with the inner two, so its cluster ends in a flat row of four (a grin), and at 5 m the light and heavy read as a row of teeth. The plan's playtest criterion "reads as insect eyes at 1.2 m" fails. A corrected picture shows two compound-eye groups, the heavy's fifth optic visibly below the inner pair. Re-judge after the heavy's chin plates (mandibles below the optics) are on main, which may change the reading.
- [ ] (b) [heavy, front, 1.2 m, mesh and body] Each corner optic and its inner neighbour have 1-3 px between them at 720p (1 px on `body`): the 21 mm centre spacing barely clears the 20 mm optic, and the glow closes the rest, so they read as touching. A corrected picture shows a clear dark gap between every pair.
