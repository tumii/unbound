# Tube hand-over leftovers: heavy specular blob, scene framing

Area: render-3d, animation
Where: `src/unbound/animation/tube_switch.hpp`, `tools/scene_viewer/scenes/tubes_b_hand_back.sh`

(a) On the heavy, a bright specular blob shows on the gun at the hand-over. (b) The scene script `tubes_b_hand_back.sh` frames poorly: the heavy's back camera is hidden by the mortar, and the heavy's helmet is cut off. (c) The Doxygen paragraph in `tubeSwitchPosesAt` has a ragged wrap ("muzzle-" / "driven legs; end"). Evidence: `generated/sv/tube-handover-low/after/heavy/`.
