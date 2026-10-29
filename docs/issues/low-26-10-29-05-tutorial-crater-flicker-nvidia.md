# Tutorial crater: flickering textures on NVIDIA under Windows

Area: render, maps/tutorial
Where: `maps/tutorial_source/gen_tutorial.py` (crater shaft, `CRATER_C`, `CRATER_R`, rim and floor), the 3D terrain and structure passes in `src/unbound/render/`

Playtest observation, verbatim: "tutorial map had flickering textures on NVIDIA on windows inside the crater".

Not reproduced. Best guess: coplanar or near-coplanar surfaces inside the crater (shaft wall, floor at `TUNNEL_FLOOR_Z`, tunnel mouth) z-fighting at the depth precision the NVIDIA driver picks, which the Linux test machine does not show.

Done when the crater renders without flicker on the Windows/NVIDIA tester's machine, or the cause is found and fixed in the generator or the depth setup.
