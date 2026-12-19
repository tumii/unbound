# Female undersuit: torn lattice where the seat meets the waist

Area: presentation (suit body, render)
Where: `render/anatomy_mesh.cpp`, the female seat join (`smoothMin` with `femaleSeatJoinOutsideMm`, `k_female_seat_blend_mm`)

- [ ] In `suit_model = mesh`, the female undersuit shows ragged, torn hex-lattice fragments along the top of the seat where it meets the waist, on the medium and heavy, from the side and from above at close range (1920x1080, 1.1 m; `tools/scene_viewer/scenes/female_b_merc_armour.sh` cameras moved in). Similar fragments show on the shoulders from above. On DEEP the same region, the steep top of the seat and both hip tops, shows a patch of high-frequency bright speckle inside the scale mail on the medium and heavy (back and front close shots, `female_c_deep_armour.sh` cameras); swapping the female pelvis armour for the male's leaves the seat crop pixel-identical, so it is the base mail, not the armour. Independent of the faction armour.
Done when the seat-to-waist seam, the seat top and the shoulders show an unbroken lattice or mail without speckle from side and top close shots on every suit.
