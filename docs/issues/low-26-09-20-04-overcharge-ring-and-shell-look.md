# Fix overcharge ring, shell and colour role

Area: render-3d
Where: render/entity_renderer.cpp m_outline_pipeline, addOutlineCapsule; overcharge ring; k_overcharge_color; shield flash shell

Overcharge outline/shell rendering (m_outline_pipeline, k_overcharge_color). Done when each item below is fixed or decided.

- [ ] (a) [render/entity_renderer.cpp m_outline_pipeline, addOutlineCapsule] At close range the yellow overcharge ring is cut where ground or other geometry is nearer than the far side of the inflated shell: the bottom arc is missing and the shield's pale blue shows there. Also expected for a suit in front of a wall or on a slope. Cause: the outline pipeline depth-tests against the whole opaque scene, not the body alone. Proper fix: stencil the body during its opaque draw and let the outline pass test stencil-not-equal with depth ALWAYS (the entity pass has no stencil channel today); a negative depth bias is a partial mitigation. `addOutlineCapsule`'s Doxygen should state the limitation.
- [ ] (b) [overcharge ring] On a gold (team 3) suit the ring has about half the contrast it has on blue; the ring merges with the suit's own yellow thruster panels; at 25 m the ring is 1 px at 720p (2 px at 1080p): legible in a still, unproven for a single 150 ms window in motion; the nameplate's health bar is far more salient than the suit at that range.
- [ ] (c) [k_overcharge_color] A future colour override or competitive flat-colour mode must treat `k_overcharge_color` as a reserved role colour (team 3 gold is nearly the same hue). Decide how.
- [ ] (d) [shield flash shell] A shock hit's cyan overcharge rim swallows the shield flash in the same silhouette band; a blast absorbed by the shield is in no shot. The shell does not enclose the arm and the weapon (pre-existing geometry).
