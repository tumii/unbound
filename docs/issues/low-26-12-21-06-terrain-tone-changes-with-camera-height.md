# The terrain's shade and grid change with camera height

Area: render (terrain)
Where: `src/unbound/render/` terrain shading and grid fade

The terrain's shade and grid fade depend on the camera's height, so the death cam's descent from the top view flickers in tone as it comes down (art critic on the death-cam descent). Done when a camera moving down at a steady speed sees the terrain's tone change smoothly, with no visible steps.
