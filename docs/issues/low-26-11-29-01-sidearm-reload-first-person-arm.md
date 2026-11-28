# Decide: side-arm reload hold covers the first-person view looking far down

Area: animation
Where: `src/unbound/animation/reload_pose.hpp` (`reloadPitchBand`, `reloadHoldAim`); `generated/sv/sidearm-reload-pose/<suit>/pistol/p-70/first/430.png`

- [ ] (a) Looking about -70 down with the pistol drawn, during the reload hold the gun leaves through the top of the first-person view and the right upper arm and forearm sweep through the centre for about 0.4 s (half the frame on the medium; on the heavy the forearm near the camera fills the right half). Decide: accept the view, or keep the first-person arms out of the centre during the hold.
- [ ] (b) Heavy pistol at -70: the band floor of -7 brings the gun almost level at helmet height while the helmet looks at the ground, and the forearm crosses in front of the visor; from outside it reads as aiming level over the head rather than bringing the gun in. Decide whether that is wanted.
Done when the developer has decided both and the resulting change (or acceptance in `docs/status/animation.md`) has landed.
