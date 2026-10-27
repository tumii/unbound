# Map signs: rim at a slant, bevel joins, regression sheet, contract gaps

Area: render-3d, world
Where: `src/unbound/render/renderer3d_impl.cpp` (`drawSigns`), `src/unbound/render/segment_font.cpp`, `src/unbound/render/sign_mesh.hpp`, `src/unbound/world/map_compile_lib.hpp` (`parseManifest`), `unbound/game/sign_text.hpp`

Done when each item is fixed or decided. Items (a) and (c) matter before the tutorial's small stats signs ship.

- [ ] (a) **Rim one-sided on small signs at a slant**: the dark edge box sits 3-20 mm behind the stroke, so on a 400 mm cap sign seen at about 45 degrees it slides to one side (no rim on one side, doubled on the other). The 2 m testbed sign does not show it. A small sign seen obliquely should keep a dark rim on every side.
- [ ] (b) **Notches at the B/D bevel joins**: the rim steps where the bevel strokes meet the short right upright, and a short spur shows where the lower bevel meets the bottom bar (visible from about 3 m).
- [ ] (c) **No committed glyph-sheet scene**: the full alphanumeric set was judged only from an uncommitted map; punctuation was never shot. A committed scene or map showing the printable set would catch font regressions.
- [ ] (d) **Contract gaps**: `parseManifest` states no message for a missing or mistyped `position_mm`/`height_mm`; `signStrokes` says nothing for `height_mm <= 0` beyond its `\pre`; `signLines`' long-word branch is unreachable through the tables (no word over `k_sign_wrap_columns`); `k_sign_edge_ratio` has no stated relation; stat-line formats are tested by prefix only.
- [ ] (e) **Decide: colour roles**: sign colour is map-defined; how it fits the default / canonical / local-override colour scheme (backlog `add-advanced-customizable-color-handling.md`) is open.
