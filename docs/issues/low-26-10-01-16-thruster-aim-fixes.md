# Thruster aim slew, raised mains, test gaps

Area: arms/animation
Where: thrusterFiring (orb axes), pack body; render:suit_mesh -> animation dependency rule, animation:thruster_firing

Thruster aim items; done when each is fixed or tested.
- [ ] (a) Pod aim snaps (no slew rate); pack body does not follow the mains' V: Pod aims snap between frames; add a slew rate. The 'coffin' pack body should follow the mains' V.
- [ ] (b) Package-wide dependency rule: The dependency rule `render:suit_mesh -> animation` is package-wide and could pin `:thruster_firing`.
