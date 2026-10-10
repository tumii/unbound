# Thruster layout: heavy backpedal, medium pack edge, shoulder stalk length, lean shots

Area: render
Where: thrusterFiring split (thruster_firing.hpp), k_suit_geometry_inputs pack bottom fields (medium), thrusterStalks shoulder anchor, tools/scene_viewer/scenes/thruster_orbs_a_fields.sh lean cases

Done when each item is fixed or accepted by the developer.
- [ ] (a) Heavy jet + back (`back_up`) lights only the two outer foot pods; mains, shoulders and waist stay dark, so the heaviest suit reads as unpowered, while light and medium fire mains down and shoulders forward for the same input. Pictures: scene `thruster_orbs_a_fields.sh`, case `heavy_*_back_up`.
- [ ] (b) The medium's pack slab ends about 1.5 ball diameters below the bottom-row mains (over the buttocks); the pack bottom fields stay literal while the mains moved to belt height. Light and heavy read as "mains behind the pack's lower edge".
- [ ] (c) In mesh mode the shoulder orbs sit 1 (medium) to 1.2 (heavy) ball widths above the shoulder on a bare stalk and read as antennae; judge on a mesh side shot (`--suit-model mesh --camera side --distance 1500`).
- [ ] (d) The `lean_forward`, `lean_left`, `lean_back_up` cases show upright bodies at 1500 ms and the air spawn puts the suit against the arena wall, so orbs going dark under lean cannot be judged.
- [ ] (e) The pack's vertical front face meets the slanted drawn back only near the chest joint: it stands about 14 / 22 / 26 mm off the body at its bottom edge (light / medium / heavy) and sinks up to 15 / 16 / 21 mm into the chest at its top. Bent fully forward (look -89) the pack stays rigid with the chest and its lower end stands clear of the back and buttocks, worst on the medium, where it hangs behind the hips as a free bar (arena, `--camera side --weapons melee,none,none,none,none,none --do 0:look:0,-89@0 --at 600`).
