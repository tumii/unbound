# Screen-space outline: slivers and tiny steps still draw stray pixels

Area: render
Where: `src/unbound/render/structure_outline.hpp` (`outlineEdgeAt`, five-argument form), `src/unbound/render/shaders/structure.frag` (`outlineMask`)

Seen in the scene viewer stills of `tools/scene_viewer/scenes/outline_a_maps.sh` and the critic's extra views (arx_novena_ta, dangerous_crossing_ta), 720p and 1080p:
- [ ] (a) A coplanar crack still shows as a single black pixel on a flat face (dangerous_crossing_ta box 20's -x face; arx_novena_ta arcade faces), at different places per resolution, so it twinkles in motion. The cracks themselves are ISSUE 26-11-22-07.
- [ ] (b) A centimetre step between faces draws dashed at mid range: arx_novena_ta box 1533 (top z=11656) against slab 1535 (top z=11641) is 4 px on, 2 px off at 720p from 14 m, and solid at 1080p. A step that small should draw nothing or a solid line.
- [ ] (c) Small round structures at range and in map select draw dotted rings; pillar tops under arx_novena_ta lintel 1541 leave 5 to 10 stray pixels beside the line at 1080p; a rounded-lip silhouette wobbles by 1 px over about 35 px.
- [ ] (d) The crack rule erases real geometry too: a groove, slot or sky gap no wider than one line width between coplanar faces loses its lines on both sides (wider at higher resolutions, since the radius grows with height).
- [ ] (e) A thin black segment lies on dangerous_crossing_t1's bridge deck, matching neither the deck grid nor its edges, as if an edge of hidden geometry shows through: in first person on the deck facing the far tower, about x 997–1142, y 762 and x 1255–1310, y 690 at 1536x1080 (video 08 3b captures).
Done when each is cleared, or accepted with the reason recorded in `outlineEdgeAt`'s Doxygen.
