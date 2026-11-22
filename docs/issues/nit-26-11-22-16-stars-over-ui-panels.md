# Sky stars draw over the map-select panels; map rectangle has a purple edge

Area: render / UI
Where: `src/unbound/render/sky.hpp` (stars), map-select frame assembly

On `katabatic_t2` the map-select screen draws sky stars on top of the right-hand panels (dots inside "SELECT TEAM", the scoreboard and around "Settings"). A thin purple line runs along the top edge of the map rectangle at 720p, a purple border around it at 1080p.

Done when panels cover the stars and the map rectangle has no coloured edge.
