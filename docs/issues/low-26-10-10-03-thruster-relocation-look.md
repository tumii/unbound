# Thruster layout: heavy backpedal, shoulder stalk length, lean shots

Area: render
Where: thrusterFiring split (thruster_firing.hpp), thrusterStalks shoulder anchor, tools/scene_viewer/scenes/thruster_orbs_a_fields.sh lean cases

Done when each item is fixed or accepted by the developer.
- [ ] (a) Heavy jet + back (`back_up`) lights only the two outer foot pods; mains, shoulders and waist stay dark, so the heaviest suit reads as unpowered, while light and medium fire mains down and shoulders forward for the same input. Pictures: scene `thruster_orbs_a_fields.sh`, case `heavy_*_back_up`. Decided (plan-sized): the heavy matches light and medium (mains down, shoulders forward) for jet + back; then judge pictures.
- [ ] (d) The `lean_forward`, `lean_left`, `lean_back_up` cases show upright bodies at 1500 ms and the air spawn puts the suit against the arena wall, so orbs going dark under lean cannot be judged.
