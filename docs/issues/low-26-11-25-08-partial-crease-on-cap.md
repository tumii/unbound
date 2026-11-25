# An edge lying partly on a frustum cap keeps its whole crease outline

Area: render-3d (structure mesh)
Where: `src/unbound/render/structure_mesh.cpp` `suppressContinuedCreases` (per-edge rule)

The coplanar suppression decides per edge: a box top edge that only partly lies on a frustum's cap keeps its full outline, including the stretch lying flat on the cap between the rim and the centre line (`generated/sv/frustum-cap-seams/drop_narrow_north/500.png`, box half width 2500 against cap radius 5000). Exact-width joins, as the raindance plans author them, avoid it.
Done when the outline stops where the edge meets the cap's rim, or the developer accepts exact-width authoring as the rule.
