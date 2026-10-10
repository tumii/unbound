# Wrist laser box mount, clearance and nits

Area: arms/animation
Where: `wristLaserBox`; `wristLaserBox` pose; wristLaserPoint, detail::forearmRadius, handRadius

All concern `wristLaserBox`/`wristLaserPoint`; done when mount decision, clearance promise and nits are resolved.
- [ ] (a) Decide: wrist laser box sits on the knuckles, not the forearm: The wrist box sits on the knuckles, not the forearm, against the plan's "stays on the forearm surface" and the armour row "wrist mounted". A forearm mount that clears the fist would be a tall fin. Developer's call: keep the knuckle mount or change the armour wording/mount.
- [ ] (b) No beam clearance promise mid-switch, mid-swing or for targets under 0.5 m: No clearance promise exists mid-switch, mid-swing or for targets under 0.5 m; the beam may cross the fist for those frames. Done when the clearance holds in those cases or the exceptions are stated in the header.
- [ ] (c) Wrist-laser nits: `wristLaserPoint` re-solves the arms per anchored beam per frame, on top of the body draw's solve; `detail::forearmRadius`/`handRadius` don't name the left side; unphotographed: the 2D wrist box and a `--host` session with a remote player.
