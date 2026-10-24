# Pack wings: straps meet the wing post, waist cups read as pegs

Area: render-3d
Where: `src/unbound/animation/pack_wings.hpp` (`packShellOutsideMm`: wings carved by every firable column of `suitExhaustRays`), `src/unbound/render/suit_mesh.hpp` (`k_yoke` straps, last row cast onto the core pack's top face; torso clearance clause), `src/unbound/animation/pack_shell.hpp` (bracket foot at the pack's top-rear corner); shots in `generated/sv/armor-5-pack/` (`r5/`, `strap/`, `strap2/`)

Every orb keeps all its firing directions and the exhaust carve wins over the armour, so the shoulder orbs hover clear of their wings (accepted; articulated mounts come with the faction armour). Done when each item is fixed or accepted.

- [ ] (b) [straps against the wing post] The light's strap ends lie up to 12.4 mm inside the wing post where it enters the pack's top corner (medium 0.43 mm, heavy clear); hidden inside the post's base in every shot taken. Fix on the strap side: cast its last rows onto the drawn pack shell (`packShellOutsideMm`; `render:suit_mesh` already reads `animation:pack_wings`), re-checking the torso clearance clause and the edges between rows 6 and 7. Carving the wing by the strap inverts the layering; moving the post's foot has no room on the light.
- [ ] (c) [heavy waist orbs, taste] From the front and side each waist housing reads as an orb on a short cylinder rather than a cup growing out of the torso's side (`r5/close/heavy/cup_front`, `strap/heavy/post_side`).
