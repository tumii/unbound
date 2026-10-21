# Foot-orb housings read as thin rings, not cups

Area: render-3d
Where: `src/unbound/animation/thruster_housing.hpp` (`k_housing_lip_share`, `k_housing_bridge_share`, `thrusterHousing`), `src/unbound/render/mount_mesh.hpp` (`buildThrusterHousingMesh`); shots in `generated/sv/armor-3-feet/` (`*_heelclose`, `*_heeltop`, `heavy_outerclose`)

Art review of the foot housings. Done when each item is fixed or accepted.

- [ ] (a) [medium, heavy, heel] Each heel housing shows only as a narrow shiny ring on the orb's forward side against the shin plate and boot top; from above and behind the orb reads as a bare ball with a washer. A corrected picture shows a visible armour cup behind and around the orb's forward half, joined into ankle and boot.
- [ ] (b) [heavy, outer foot orb] The outer orb reads as a ball on a stalk with a flared collar, not a cup on the outer side of the foot; the collar's upper edge ends in a thin pointed lip that looks like a leftover of the exhaust cut.

No foot orb fires or carves along a cell that climbs inward-up past the leg (`buildThrusterClearance`), so the cups keep material on that side.
