# Capsule pole shows a small ring that reads as a "0"

Area: render-3d (structure mesh)
Where: `src/unbound/render/structure_mesh.hpp` / `.cpp` round emitter (capsule and sphere poles)

Where the structure grid lines meet at a capsule's pole, a small ring is drawn that reads as a "0" digit (`generated/sv/unstructured-authoring/rocks_west`, `rocks_low`, `dome`). Grid lines on the curved surfaces also break into dashes near the outline at grazing angles.
Done when a pole shows no ring and grid lines on round structures stay continuous to the outline.
