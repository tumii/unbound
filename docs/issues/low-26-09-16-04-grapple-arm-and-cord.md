# Grapple grip reach and cord anchor

Area: arms/animation
Where: grapple grip target; src/unbound/render/renderer.cpp (~1409), grapple_pose.hpp:30

Grapple presentation items; done when grip and cord follow the blended weapon box.
- [ ] (a) Grapple grip pull-back (500 mm) exceeds chain reach on medium/heavy: The grapple's grip target pull-back (500 mm) exceeds the chain reach on medium/heavy at some aims: the drawn arm stops short of the launcher's rear face (reach-sphere fallback; muzzle and cord are exact).
- [ ] (b) Grapple cord end and hook stay at held muzzle while launcher sinks: The grapple cord's player end and a ground-retracting hook stay at the held muzzle while the launcher sinks over the last 0.4 s of a draw/stow. Derive their position from the blended weapon box instead.
