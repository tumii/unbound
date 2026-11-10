# Terrain beside a span cut: fan slivers dropped as holes, welded vertices off the edge

Area: render
Where: `src/unbound/render/terrain_mesh.cpp` `emitClippedCell` (the fan from the vertex average for span-near pieces, and the weld of neighbour cut-piece vertices)

A span-near piece of more than three vertices is fanned from its vertex average, and every fan triangle whose plan twice-area is at most 1 mm² is still dropped as a sliver. With a fan such a triangle is real area nothing else covers: two boundary vertices 0.06 mm apart with the centre 10 mm away give a 0.06 mm by 10 mm hole (by reading the code; not seen in an image). Separately, a neighbour's cut-piece vertex up to 0.05 mm off a piece edge is inserted at its own position, so the piece bulges or dents by up to 0.05 mm, and the header's "drawn area and triangle planes unchanged" holds only to that tolerance. Done when fan triangles are never dropped (or a test shows no hole on `carve_slope`) and the weld either projects onto the edge or the header states the 0.05 mm.
