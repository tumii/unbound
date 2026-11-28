# Decide: the side arm's raise out of the hand carry reads as a snap

Area: animation
Where: `src/unbound/animation/hand_carry.hpp` `handCarryBox` (the raise blends `handCarryPose` to `heldWeaponPose` over `t = slotSwitchProgress`); `src/unbound/animation/weapon_progress.hpp` `slotSwitchProgress` (the side-arm draw fraction)

A gun kept in the hand carry rises back to the aim over its own draw. For a side arm that draw is sized for the short forearm-to-aim path, but the carry lies about 40 cm lower: measured on the earlier 20 ms side-arm draw, the pistol was still in the carry 10 ms after the switch, halfway at 20 ms and at the aim by 30 ms; the draw is now 50 ms, so the raise spans about three frames at 60 fps (heavy and light, `tools/scene_viewer/scenes/hand_carry_a_switch.sh` side pass, frames 1010-1030). The lower into the carry takes 150 ms, so the two directions feel very different. The heavy's left hand blends off the laser over the same short draw (also on a robot -> pistol switch without the carry).

Options: accept it as a prototype nit; or give the raise from the carry a presentation-only clock of its own (at least the suit's 150 ms), leaving the switch time and fire gate unchanged.

Done when the developer has chosen; for the second option, when the side arm's raise from the carry spans at least three distinct frames at 60 fps and a test pins the raise clock.
