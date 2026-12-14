# A target killed by a direct hit stays standing about 5 frames before it breaks apart

Area: render-3d
Where: `src/unbound/render/debris.hpp` (piece spawn on death)

A shuriken kill at frame 36 splits at frames 41–44; a chaingun kill at 105 splits at 108–110 (video 10 `c2_shuriken_launcher_m`, `c2_chaingun_m`, 60 fps, art critic).
Done when the breakup starts on the frame of the death event in those captures.
