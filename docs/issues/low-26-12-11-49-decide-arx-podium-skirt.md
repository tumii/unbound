# Decide: Should Arx Novena TA's base podium meet falling ground with a sloped skirt?
Area: maps
Where: `maps/arx_novena_ta_source/arx_novena_ta.json` (base plate); `src/unbound/world/arx_novena_ta_test.cc` `PlateTopEdgeIsChamfered`, `PlateSidesAreVertical`

A player walking round an Arx base where the ground falls away sees the podium stand up to about 11 m tall as a vertical side below its chamfered top edge.
The plate has a flat top with a chamfered edge and vertical sides down into the terrain (pinned by `PlateTopEdgeIsChamfered`, `PlateSidesAreVertical`). The open question is whether that is the "bevelled down" look wanted or the podium should slope to the terrain. P-MAP-99 shows it.
Options: (1) keep the chamfer over vertical sides; (2) add a sloped skirt from the chamfer down to the terrain where the ground falls away.
