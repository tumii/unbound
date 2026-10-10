# Held weapon box vs chest and forearm; insets

Area: arms/animation
Where: right forearm, held box; weaponMuzzleOffset insets; firingPoint, weapon mount pitch

Held weapon/mount geometry items; done when the box no longer sinks into the body (or the pitch-aware mount decision is made) and insets are tested minimal.
- [ ] (a) Right forearm capsule enters the held box's bounding box by up to 45 mm: The right forearm capsule enters the held box's bounding box from below by up to 45 mm (light chaingun S/M, impalers and chaingun M mostly at downward pitches); hidden by the opaque boxes in every picture so far; the light chaingun S at -30 degrees was not shot.
- [ ] (b) Weapon insets are per weapon over every carrier; minimality untested: Insets are per weapon over every carrier that may hold it, so growth needed on a larger carrier also moves the hand-held box forward; inset minimality (criterion 7) is untested.
- [ ] (c) Decide: hand weapons sink into the chest when looking down: Every hand weapon sinks into the chest when looking down: sidearms from -17 to -42 degrees, small/medium from -0 to -21, 25-230 mm deep at -45, because `firingPoint` is rigid in the aim frame and the body is pitch-invariant; neither slide nor shrink fixes it. Needs a pitch-aware mount (e.g. pivot about the shoulder) or a torso that follows pitch; moves the spawn point, developer's call. Chaingun M and impaler M still enter the chest at -30 on medium/heavy.
