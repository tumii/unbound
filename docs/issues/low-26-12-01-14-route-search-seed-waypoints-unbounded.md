# Route search: seed waypoints are not checked against the play bounds

Area: tools
Where: `tools/route_search/route_search.hpp` (`seedRoutes`, neighbour validity in `searchRoute`)

Neighbour validity is checked only on the moved coordinate, and seeds are never checked: a seed waypoint can lie outside `effectivePlayBounds` (lateral up to 0.45 of the stand distance, or 100 m behind the enemy stand) and reach the result. On katabatic_ta the result is in bounds; on another map a returned route could break "every waypoint inside effectivePlayBounds".

Done when seeds outside the play bounds are dropped or clamped and a test pins it.
