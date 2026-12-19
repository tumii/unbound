# A carried flag hides its carrier from a camera behind

Area: presentation (render)
Where: `src/unbound/render/flag_mesh.cpp` (carried flag placement)

From a camera behind and slightly above a carrier, the pole runs down the middle of the body and the cloth spans the top of the frame (advent 17 s6_tp), so the carrier reads as split in two. Done when a follow camera 4 m behind a carrier shows the body unobstructed.
- [ ] Follow camera behind a rabbit carrier (ubd_rabbit_hole): the pole runs vertically through head, torso and legs and is drawn over the body; the cloth is an unshaded flat red rectangle about as wide as the suit is tall.
- [ ] The carrier's red nameplate over the red cloth is nearly illegible.
- [ ] First person: right after a grab the pole sweeps through the ego camera, then a corner of the cloth stays in the top-right of the view for the rest of the carry, over the "grabbed" notice (katabatic_ta capper footage, frames just after each grab). Done also needs the carrier's own first-person view free of the flag.
