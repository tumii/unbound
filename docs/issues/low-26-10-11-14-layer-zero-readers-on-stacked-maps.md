# Layer-0 readers assume layer 0 is the surface you stand on

Area: physics
Where: src/unbound/physics/ski_field.cpp (`skiLockBoardClearance`)

No header says that layer 0 is the bearing surface, yet several readers take it as one. On the skatepark, layer 0 is the 14 m pit floor, buried under the 20 m lower floor everywhere outside the pits. On the tutorial map layers 0 and 1 lie 0.5 m under the surface (layer 2) everywhere outside the tunnel, and layer 0 a further 5 m down near the tunnel ends, so the reader below is 0.5 m (up to 5.5 m) low there; the ski dish's 500 mm ground tolerance flips sample to sample against the 498/501 mm quantised gap; and the terrain mesh now draws both the buried layer 0 and layer 2 there, roughly doubling its triangles.
- (a) `skiLockBoardClearance` measures against layer 0. On the skatepark lower floor it reads the ground 6 m too low, so a lock onto a region wall near the floor (the stadium walls) is accepted with the board's low edge up to 6 m inside the floor. It was already meaningless on any upper floor. See also ISSUE 26-10-01-07.
Done when the ski lock measures against the surface a body would stand on (for instance `spawnSurfaceHeight`'s buried-climb rule), and the layer-role convention is stated where map authors read it.
