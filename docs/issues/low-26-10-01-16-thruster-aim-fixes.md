# Thruster aim slew, raised mains, test gaps

Area: arms/animation
Where: thrusterAim, pack body; thrusterAim, ThrusterSide, animation:thruster_firing; thrusterAim, heavy raised mains

Thruster aim items; done when each is fixed or tested.
- [ ] (a) Pod aim snaps (no slew rate); pack body does not follow the mains' V: Pod aims snap between frames; add a slew rate. The 'coffin' pack body should follow the mains' V.
- [ ] (b) Thruster tests: untested aim classes and loose margins: `thrusterAim` class (c) is untested for `k_boot_shin`. 'A lower main firing straight forward does not clear' is tested on the heavy's raised mains only. The shin-band 0.02 rad margin is checked against sockets but not pod spheres. The `ThrusterSide` \brief wraps badly. The dependency rule `render:suit_mesh -> animation` is package-wide and could pin `:thruster_firing`.
- [ ] (c) Heavy's raised mains fire about 9 degrees behind vertical: In the up case the heavy's raised mains fire about 9 degrees behind vertical because the pack's rear-face mount blocks straight down. The playtest step expecting 'straight down' is met only approximately. Fix the mount or relax the expectation in PLAYTEST.
