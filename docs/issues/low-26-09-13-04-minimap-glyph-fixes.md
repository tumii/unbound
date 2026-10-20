# Fix minimap glyph, symbol and shot rendering

Area: hud/ui
Where: render/hud.cpp drawOverviewAgentSymbol and its two renderer twins; minimap symbols; minimap FOV wedge; minimap glyph; minimap flag glyph; OverviewShot, OverviewBlast; minimap flag icon, free flag pose

One unit of work: fix minimap glyph, symbol and shot rendering. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Ego minimap glyph reads as a tadpole: heading tick fuses with the dot**: The EGO light reads as a tadpole, not a dot: the white 1.5 px heading tick starts at the disc centre and runs 2.5 x radius (about 16.7 px), fusing with the 2 px dot. Start the tick at the disc rim in `drawOverviewAgentSymbol` and the two renderer twins. Also the ego's team ring (r 6.67) and viewer ring (r 8.2) sit 1.5 px apart and read as one two-tone rim.
- [ ] (b) **Minimap symbols: heavy inverts on map-select; disc fill invisible on dark terrain; bar orientation**: Pre-existing: on map-select the heavy inverts to a white disc with a dark H (bar thickness scales with that screen's symbol scale while the disc sits at the 8.5 px floor). The agent disc fill (luma 41) is invisible on the darkest terrain cells (42-50). Medium's bar is vertical, heavy's two are horizontal (taste).
- [ ] (c) **Minimap FOV wedge is about 8 px long at the light's glyph size and does not scale**: The FOV wedge is about 8 px long at the light's glyph size and does not scale with resolution (taste; PLAYTEST 603).
- [ ] (d) **Viewer glyph and rays clipped at minimap panel edge when ego leaves map bounds**: Pre-existing: the viewer glyph and its rays are clipped at the minimap panel edge when the ego leaves the map bounds.
- [ ] (e) **Carried flag's pennant reads about 100 m north of the true position**: The carried flag's pennant sits on its carrier's glyph and its bright mass reads about 100 m north of the true position at minimap scale.
- [ ] (f) **Minimap shot and blast dots stay flat orange**: Minimap shot and blast dots stay flat orange: `OverviewShot`/`OverviewBlast` carry no payload. Carry the payload and colour them.
- [ ] (g) **Two flag icons on the minimap right after a throw**: One tick after a side throw the minimap shows two flag icons while the world still draws the carried pose: either the free flag is drawn with the carried lean for a tick, or the minimap leads the world by one tick (medium confidence). Reproduce with `--at 700,720,...,800` on the side-throw sequence and fix the lagging side.
- [ ] (h) **Sparse and full enemy symbols look almost alike**: An enemy with 1 to 3 quarters of information differs from a fully known one only by the 1 to 2 px suit glyph inside a dark disc, which the viewer's own symbol and view wedge often cover; enemies 20 m apart merge into one disc. The sparse/full split should read at a glance (shape or fill), on the minimap, the 3D map-select symbols and the 2D bird's-eye.
