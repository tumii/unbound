# Decide: should the clear-sun maps draw a larger sun disc than the real one?
Area: render-3d, maps
Where: `src/unbound/world/map_compile_lib.hpp` `k_default_sun_diameter_deg`; `skybox.sun.diameter_deg` in `maps/ubd_rabbit_hole_source/ubd_rabbit_hole.json`, `maps/katabatic_ta_source/katabatic_ta.json`, `maps/ta_drydock_source/ta_drydock.json`; `src/unbound/render/sky.hpp` `SunDisc`

On `ubd_rabbit_hole`, `katabatic_ta` and `ta_drydock` a player sees the sun as a small warm-white disc, about 10 px across at 1920x1080 and a 90 degree FOV. It may be too small to read as a sun rather than a bright dot, and its colour may sit wrong against the blue sky.
The three manifests set no `diameter_deg`, so they take the default 0.53 degrees, the real sun's apparent size (`k_default_sun_diameter_deg`); the night maps' moons are set larger (for example `katabatic_t2` 1.06).
Options: (1) keep the real size; (2) set `diameter_deg` 1.5 on the three maps; (3) raise the default itself, so every map without a value draws a larger sun. Judged at P-REN-68.
