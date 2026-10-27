# Map signs: rim at a slant, bevel joins, regression sheet, contract gaps

Area: render-3d, world
Where: `src/unbound/render/renderer3d_impl.cpp` (`drawSigns`), `src/unbound/render/segment_font.cpp`, `src/unbound/render/sign_mesh.hpp`, `src/unbound/world/map_compile_lib.hpp` (`parseManifest`), `unbound/game/sign_text.hpp`

Done when each item is fixed or decided. Items (a) and (c) matter before the tutorial's small stats signs ship.

- [ ] (a) **Rim one-sided on small signs at a slant**: the dark edge box sits 3-20 mm behind the stroke, so on a 400 mm cap sign seen at about 45 degrees it slides to one side (no rim on one side, doubled on the other). The 2 m testbed sign does not show it. A small sign seen obliquely should keep a dark rim on every side.
- [ ] (b) **Notches at the B/D bevel joins**: the rim steps where the bevel strokes meet the short right upright, and a short spur shows where the lower bevel meets the bottom bar (visible from about 3 m).
- [ ] (c) **No committed glyph-sheet scene**: the full alphanumeric set was judged only from an uncommitted map; punctuation was never shot. A committed scene or map showing the printable set would catch font regressions.
- [ ] (d) **Contract gaps**: `parseManifest` states no message for a missing or mistyped `position_mm`/`height_mm`; `signStrokes` says nothing for `height_mm <= 0` beyond its `\pre`; `signLines`' long-word branch is unreachable through the tables (no word over `k_sign_wrap_columns`); `k_sign_edge_ratio` has no stated relation; stat-line formats are tested by prefix only.
- [ ] (e) **Decide: colour roles**: sign colour is map-defined; how it fits the default / canonical / local-override colour scheme (backlog `add-advanced-customizable-color-handling.md`) is open.
- [ ] (f) **Decide: tutorial tag reach**: booth name tags (0.32 m cap) read to about 15-20 m at 720p, not the planned 60 m; larger tags collide on the 6 m booth pitch. Options: wider booth spacing, a narrower wrap for tags, or accept. Back and middle ground rows are unreadable from the hall entrance and show rim noise (item (a)).
- [ ] (g) **Decide: letter A placement**: A floats about 40 m above pillar A (bottom at TOP_Z + 40), the only height leg A's first wall does not hide from the roof spawn; a player looking at the pillar at eye level does not see it, and it reads like a moon rather than A's marker. Only moving the walls or leaving the pillar's top would change that.
- [ ] (h) **Tutorial sign taste and leftovers**: from pillar B the C and the pipe's F read as one word "CF"; the melee stats block repeats its name as a first line, the pistol block has none; the stands are bare wall-grey blocks; A on small tags reads close to R ("CHRINGUN"); ground-row tags sit 7-10 m above their booths; `TAG_BLOCK_HALF` in `gen_tutorial.py` restates the drawn three-line block height; `tutorial_sign_layout_test.cc` pins a 1.5 m gap no plan states; an inline comment in `map_test.cc` (ground tags).
