# 2D backend: layer volume and StructureStyle in slices/overview

Area: render-2d
Where: render/renderer.cpp:drawGround, drawBirdsEyeView; render/renderer.cpp, StructureStyle, LayerStyle

One unit of work: 2D backend: layer volume and StructureStyle in slices/overview. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **2D slice and birds-eye views show layer 0 only**: `drawGround` and `drawBirdsEyeView` shade and contour layer 0 only: a cave's ceiling, shafts and upper floor are invisible in both. Extend to the layer/region volume.
- [ ] (b) **2D slices and overview ignore StructureStyle / LayerStyle**: The 2D backend slices ignore `StructureStyle` and still draw structures in a fixed grey; the 2D backend and overview should also read `LayerStyle`. (The minimap draws footprints in the style's fill already.) Done when 2D slices use the map's structure style.
