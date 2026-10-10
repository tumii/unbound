# HUD, spectate and ego-view doc nits

Area: docs
Where: drawBarElement; scene_script.hpp ~242; color_a_rail_vs_mortar.sh; event_log.hpp ~83; ski_dish.hpp ~30, ui/spectate.hpp, drawPlayer in renderer.hpp; hudElementSceneGateOk, drawHudLayout

Done when each doc item below is fixed.

- [ ] (a) `drawBarElement`'s comment opens with "sits OUTSIDE the bar body", wrong for the speed bar; `scene_script.hpp` ~242 split flag text; a >100-column line in `color_a_rail_vs_mortar.sh`; `event_log.hpp` ~83 has "/// rief" instead of `\brief`.
- [ ] (b) `ski_dish.hpp` ~30 has a broken short line; `ui/spectate.hpp` doc names `app/` files (points up the dependency graph); the `drawPlayer` doc in `renderer.hpp` has a short reflow line.
- [ ] (c) `hudElementSceneGateOk`'s Doxygen says 'every other type: `gameplay_hud`' without naming the chat skip and the panel group rule `drawHudLayout` applies around it.
