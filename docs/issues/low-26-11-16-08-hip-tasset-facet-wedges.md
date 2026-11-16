# Hip tasset chevrons show light and dark facet wedges

Area: render-3d, suits
Where: `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes`, the hip tasset chevrons of the scale-plate armour)

The developer's "armor texture on medium side is distorted" (`screenshots/screenshot_20261116_084304.png`): a patch of light and dark triangles inside the tasset's white V at the hip, on the DEEP medium and heavy. It is the tasset armour plates' flat facets, lit triangle by triangle where the plate drapes over the crease between pelvis, hip ball and thigh; the mail pattern is not involved (`generated/sv/deep-straps-mail-ring/extra/after/medium_hip_side_clay/100.png` still shows it with patterns off, `medium_hip_side_noarmor` does not; `heavy_hip_side` the same). The upper tasset chevron's wings show the same slivers. A corrected picture shows each tasset chevron as one evenly shaded plate with an unbroken lip.
