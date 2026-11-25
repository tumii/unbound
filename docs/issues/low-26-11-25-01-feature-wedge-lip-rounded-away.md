# Feature edge rounding removes the lip of acute wedges and cone tips

Area: render-3d (feature meshes)
Where: `src/unbound/render/feature_mesh.cpp` `blockDistance` (edge rounding `k_feature_edge_round_mm`)

Where two faces of a feature block meet at a small angle, the rounding raises the field by up to a quarter of the rounding width and pulls the drawn surface back along the bisector by about that over sin(angle/2): around 750 mm for a 5.7 degree wedge, and a cone frustum's apex is clipped the same way. The vertex bound only runs from mesh to collision, so tests cannot see it. `rock_garden` has no wedge or frustum feature.
Done when a feature wedge or cone keeps its drawn lip within a few centimetres of the collision surface, or such blocks are excluded from features.
