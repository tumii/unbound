# The middle hole's rim outline changes colour with the viewer's quadrant

Area: render (structures, outlines)
Where: `src/unbound/render/structure_renderer.hpp` (outline colour choice)

On `ubd_cave` the outline along the middle hole's rim takes the colour of the quadrant the camera stands in instead of a fixed one (art critic, CR-10 and CR-13 batches). Done when the rim's outline colour does not depend on where the viewer stands.
