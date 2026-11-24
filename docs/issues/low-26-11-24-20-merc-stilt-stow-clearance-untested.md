# MERC main stilt has no stow clearance check

Area: render-3d, suits (MERC backside)
Where: `src/unbound/render/entity_effects.hpp` `addThrusters` (MERC stilt: root sphere plus one frustum from `root_mm` to `center_mm`)

The MERC main stilt is one straight frustum from its root to the orb centre. No header promises and no test checks that it clears the small stows; the root sphere lies inside the trunk's first sample sphere, which the trunk stow clause covers, but the frustum itself is unchecked. MERC was not photographed for the main-root layout.
Done when a header clause and a test bound the stilt's clearance to every stowed gun, or the MERC backside plan replaces the stilt.
