# Female undersuit: torn lattice where the seat meets the waist

Area: presentation (suit body, render)
Where: `render/anatomy_mesh.cpp`, the female seat join (`smoothMin` with `femaleSeatJoinOutsideMm`, `k_female_seat_blend_mm`)

- [ ] In `suit_model = mesh`, the female undersuit shows ragged, torn hex-lattice fragments along the top of the seat where it meets the waist, on the medium and heavy, from the side and from above at close range (1920x1080, 1.1 m; `tools/scene_viewer/scenes/female_b_merc_armour.sh` cameras moved in). Similar fragments show on the shoulders from above. Independent of the faction armour.
Done when the seat-to-waist seam and the shoulders show an unbroken lattice from side and top close shots on every suit.
