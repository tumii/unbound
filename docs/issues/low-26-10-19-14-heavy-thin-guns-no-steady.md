# Heavy suit: thin hand-held guns get no left-hand steady

Area: arms/animation
Where: `unbound/modelling/suit/steady_pitch.hpp` (`k_steady_pitch_intervals`), `tools/arm_layout` (`search --suit heavy --steady`), `human_arm_pose.hpp` (steady palm target)

On the heavy suit every thin hand-held gun is held one-handed at every pitch: pistol, shotgun, ball launcher, impaler S, thumper and grenade launcher S all have `k_no_steady_pitch`. The steadying left palm sits on the box surface, so on a slim box (thumper 45 mm, grenade launcher S 50 mm half section) it comes so close to the bore axis that the heavy's left forearm crosses the right hand on the grip: a `k_limb` violation at all 37 scanned pitches, 2.1 to 12.7 mm deep (thumper 4.9, grenade launcher S 2.3 mm at level aim). The thumper also pushes the left arm into the gun box from +20 to +89 (up to 26.6 mm). The chaingun S keeps -75..40 because its barrel cluster holds the palm farther out. Accepted for now: the one-handed stance reads as deliberate.

- [ ] (a) Decide whether the heavy should steady thin guns, and if so give the left palm a target that keeps the forearm clear of the right hand (a hold-rule plan), then regenerate the steady intervals.
Done when the heavy's thin guns either have steady intervals or the one-handed hold is recorded as the design.
