# Round spawn point and aim offset

Area: weapons
Where: round spawn point (chaingun); muzzle offset / spread; scene viewer

Round spawn point and aim offset. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Rounds spawn at the barrel ring's topmost point, usually between barrels: Rounds spawn at the ring's topmost point, spin-independent, so with 5 barrels the trace usually starts between two barrels.
- [ ] (b) Rounds leave about 9.5 degrees below level aim (check): Rounds leave about 9.5 degrees below a level aim in the side view and about 200 px below screen centre in first person at 1080p; spread and muzzle offset may not explain it (probably pre-existing). A `--hud default --camera first` shot settles it; fix if it is a real aim offset.
