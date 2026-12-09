# dangerous_crossing_t1 and _t2 pagoda platforms are buried in the terrain

Area: maps (dangerous_crossing_t1, dangerous_crossing_t2)
Where: the two bevelled pagoda bases in `maps/dangerous_crossing_t1_source/dangerous_crossing_t1.json` (half z 500, inset 1000) and in `maps/dangerous_crossing_t2_source/dangerous_crossing_t2.json` (half 11950 / 12950, inset 1000 / 2000)

The bevelled bases are 1 m deep with a 0.58-0.61 m burial margin, so at most about 0.4 m shows on the downhill side and the uphill side is buried by 1.2-2 m. In the scene viewer each pagoda reads as a lone roof floating over grass, with no bevel visible on any side; P-MAP-84 step 5 expects an open, bevelled platform. Shots: `generated/sv/mapfixes-dx-t1/x_D{1..4}_*` (script `extra.sh` beside them).
On t2 it is worse: the terrain bulges above the base top inside the outline, so grass covers most of pagoda A's top and all of pagoda B's, and only B's bevel corners poke out as triangular shards up to about 1 m tall, which a skier could catch on. P-MAP-85 step 4 expects an open, bevelled platform. Shots: `generated/sv/mapfixes-dx-t2/x_p{A,B}_{e,w,n,s}`.
Done when each platform shows a readable raised edge at least on the downhill side (deeper or higher base, or local terrain shaping), or the developer accepts the buried look in P-MAP-84.

Decided: deepen or raise the bases on the hand-made postfix maps (`dangerous_crossing_t1`, `dangerous_crossing_t2`); converter-made prefix maps (`t2_...`) are left to the general converter work.
