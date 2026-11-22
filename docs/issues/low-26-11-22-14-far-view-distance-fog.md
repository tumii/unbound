# Far views darken by the gameplay distance fog

Area: render
Where: `src/unbound/render/shaders/terrain.frag` (`k_fog_color`, `k_fog_density_per_mm`, the fog blend outside overview); the death zoom-out and spectator cameras

The death zoom-out and far free or spectator cameras still read dark: the terrain fog blends toward near-black (20,20,30)/255 at 1.2e-6 per mm, so at about 450 m only 58 % of the lit colour survives. `raindance_t1` from (0, -200, 400) m: central red mean 67 with fog, 97 with fog off; 110 at 100 m height. The lighting itself is the same for every camera.

Done when a zoom-out or top-down camera reads about as bright as a 100 m view (for example fog capped or skipped for those cameras, gameplay fog unchanged), checked in P-REN-121 step 1.
