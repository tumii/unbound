# Thruster layout: heavy backpedal, shoulder stalk length, lean shots

Area: render
Where: thrusterFiring split (thruster_firing.hpp), thrusterStalks shoulder anchor, tools/scene_viewer/scenes/thruster_orbs_a_fields.sh lean cases

Done when each item is fixed or accepted by the developer.
- [ ] (a) Heavy jet + back (`back_up`) lights only the two outer foot pods; mains, shoulders and waist stay dark, so the heaviest suit reads as unpowered, while light and medium fire mains down and shoulders forward for the same input. Pictures: scene `thruster_orbs_a_fields.sh`, case `heavy_*_back_up`.
- [ ] (c) In mesh mode the shoulder orbs sit 1 (medium) to 1.2 (heavy) ball widths above the shoulder; now carried on L-brackets from the pack's top corner, the light and medium still read as antennae (long diagonal posts); a full fix needs the orbs moved; judge on a mesh side shot (`--suit-model mesh --camera side --distance 1500`).
- [ ] (d) The `lean_forward`, `lean_left`, `lean_back_up` cases show upright bodies at 1500 ms and the air spawn puts the suit against the arena wall, so orbs going dark under lean cannot be judged.
