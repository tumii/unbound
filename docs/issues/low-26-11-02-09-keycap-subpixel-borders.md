# Menu key caps soft at a fractional UI scale

Area: ui, render
Where: `src/unbound/app/loadout_screen.cpp` `drawRowList`, `src/unbound/app/shell_panels.cpp` `drawLoadoutPanelBody`, `src/unbound/render/keycaps.hpp` `drawKeycaps`

Observed at 1920x1080 (UI scale 1.25) on the loadout screen and the spawn screen's loadout column: every cap's border spreads over two pixels, with the split changing from row to row, so nine stacked caps look unevenly weighted (top edges 183/85, 150/117, 117/150; 720p is a clean 200). The callers round the cap's position and size, but in logical units, so at a scale of 1.25 a whole unit still lands on a fractional screen pixel (inferred from the 37.5 px row pitch, not traced). The panel frames are soft at 1080p too; the caps stand out because their softness varies.

Done when every cap at 1080p has the same one-pixel border on all four sides, or the softness is accepted.
