# 2D backend: layer volume and LayerStyle in ground/overview

Area: render-2d
Where: render/renderer.cpp:drawBirdsEyeView; render/renderer.cpp, LayerStyle

One unit of work: 2D backend: layer volume and LayerStyle in ground/overview. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **2D bird's-eye view shows layer 0 only**: `drawBirdsEyeView` shades and contours layer 0 only: a cave's ceiling, shafts and upper floor are invisible. Extend to the layer/region volume (the slice view does this through `render/slice_ground.hpp`).
- [ ] (b) **2D ground and overview ignore LayerStyle**: the 2D backend's ground and the overview should read `LayerStyle`; how a layer's style maps to the 2D fills needs an art call. (Structures already draw in their `StructureStyle` in the slice and the minimap.)
