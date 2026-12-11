# Decide: What render time for 16 mesh suits must an integrated GPU meet?
Area: render-3d, performance
Where: `src/unbound/render/detail_level.hpp` (round primitive levels), `src/unbound/render/mesh_quality.hpp`; the profile panel's `render.agents` and `render.gpu`

A player on a laptop's integrated GPU joins a 16-player match: every suit in view is a mesh of 82k to 119k triangles at high quality, with round parts thinned by screen size. Nothing says how long drawing them may take before the frame rate counts as too low.
The round primitive levels thin stalks, tubes and joint balls by their size on screen; the profile panel reports `render.agents` and `render.gpu` means, and no test or bench holds a bound for them.
Options: (1) no bound, report the figures only; (2) a bound on `render.agents` for 16 heavies at 720p on the integrated GPU (for example 4 ms); (3) a bound on the whole frame (for example 60 fps at 720p with default graphics). Measured at P-REN-88.
