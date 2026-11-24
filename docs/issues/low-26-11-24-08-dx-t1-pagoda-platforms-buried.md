# dangerous_crossing_t1 pagoda platforms are buried in the terrain

Area: maps (dangerous_crossing_t1)
Where: `maps/dangerous_crossing_t1_source/dangerous_crossing_t1.json`, the two bevelled pagoda bases (half z 500, inset 1000)

The bevelled bases are 1 m deep with a 0.58-0.61 m burial margin, so at most about 0.4 m shows on the downhill side and the uphill side is buried by 1.2-2 m. In the scene viewer each pagoda reads as a lone roof floating over grass, with no bevel visible on any side; P-MAP-84 step 5 expects an open, bevelled platform. Shots: `generated/sv/mapfixes-dx-t1/x_D{1..4}_*` (script `extra.sh` beside them).
Done when each platform shows a readable raised edge at least on the downhill side (deeper or higher base, or local terrain shaping), or the developer accepts the buried look in P-MAP-84.
