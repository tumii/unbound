# Wrist laser box mount, clearance and nits

Area: arms/animation
Where: `wristLaserBox`; `wristLaserBox` pose; wristLaserPoint, detail::forearmRadius, handRadius

All concern `wristLaserBox`/`wristLaserPoint`; done when mount decision, clearance promise and nits are resolved.
- (a) The mount is decided: the laser moves into the forearm armour (issue 26-10-26-09).
- [ ] (b) No beam clearance promise mid-switch, mid-swing or for targets under 0.5 m: No clearance promise exists mid-switch, mid-swing or for targets under 0.5 m; the beam may cross the fist for those frames. Done when the clearance holds in those cases or the exceptions are stated in the header.
- [ ] (c) Wrist-laser nits: `wristLaserPoint` re-solves the arms per anchored beam per frame, on top of the body draw's solve; `detail::forearmRadius`/`handRadius` don't name the left side; unphotographed: the 2D wrist box and a `--host` session with a remote player.
