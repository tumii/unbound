# DEEP boot's heel and toe shade as a soft ball end

Area: render-3d, suits
Where: `src/unbound/render/loft_mesh.hpp` (`buildLoft`), `src/unbound/render/suit_mesh.hpp` (`buildSuitMeshes`, `k_foot` clause)

The closed smooth loft shares each end ring's vertices between the wall and the cap fan, so their normals lean halfway to the cap ("an end ring's normals lean toward its cap"). The flat heel face of the DEEP boot then shades as a dome with no rim, and the toe cap picks up a near-white glint, the brightest spot on the lower body in front views (`generated/sv/deep-round-boot/after/extra/light_heelcap_clay/100.png`; `after/feet/deep/high/*/{heel,front}/100.png`). The foot profile's steep first band (0.6 to 0.88 width over 10 % of the length) makes it worse. CORE's foot shares the builder and looks the same, which suits a grown suit.

A corrected picture shows the heel and toe as flat, evenly lit discs with a crisp rim on DEEP only. That needs rim vertices of their own; the developer decided that CORE's and DEEP's boots do not have to be identical, so the DEEP == CORE foot-vertex relation (pinned by `suit_mesh_quality_test`) may be dropped for DEEP. Done when DEEP's caps read flat with a crisp rim.
