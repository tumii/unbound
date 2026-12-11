# Decide: Should katabatic_t2 read as night rather than dim overcast?
Area: render-3d, maps
Where: `maps/katabatic_t2_source/katabatic_t2.json` `skybox.sun` (`intensity`, `ambient`, `color`)

A player on `katabatic_t2` sees a pale moon among stars, but the ground and structures are lit about half their day colour, so the map may read as a dull overcast day rather than night.
The map's moon has intensity 0.6, ambient 0.65 and a blue-white colour (0.8, 0.86, 1.0), the same values as `skatepark` and `drop`.
Options: (1) keep 0.6 / 0.65; (2) a lower ambient (for example 0.5), so shadowed sides read as night; (3) a bluer moon colour at the same levels. Judged at P-REN-112.
