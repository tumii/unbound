# Left hand cups the muzzle on the outgoing gun

Area: arms/animation
Where: `src/unbound/animation/hand_target.hpp` (`frontAttachTarget`), `tubeAttachPoint` (the front attach)

With the fingers toward the gun's rear the wrist sits on the muzzle side of the palm, so on the front attach the heel of the hand reaches past the muzzle tip.
- [ ] (a) At the take-over (scene viewer `mesh/*/front`, 1920x1080, 820 and 830 ms) only the front half of the fingers lies on the barrel; the hand reads as cupping the muzzle end rather than gripping the barrel behind it. Correct: the whole palm on the barrel top, the heel at or behind the muzzle face.
- [ ] (b) At the left hip (900 ms) most of the hand sits above the barrel tips; correct: the palm lower, over the barrels.
- [ ] (c) The put-away's turn onto the attach has no promised direction on the heavy suit or at steep downward pitch (`human_arm_pose.hpp`); the heavy at level measures the back of the hand exactly sideways.
Likely fix: move the front attach back along the barrel by about a palm length. Done when (a) and (b) read as a barrel grip from a front and an elevated camera.
