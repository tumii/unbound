# Distant ridges read near-black against a bright sky

Area: render terrain, fog
Where: `shaders/terrain.frag` (fog and light at range), `render/scene_light.hpp`

Done when distant ridges on `katabatic_ta` and `arx_novena_ta` keep readable relief against the sky.

- [ ] Distant ridges render as near-black silhouettes against a bright sky on `katabatic_ta` and `arx_novena_ta` (seen before and after the authored map lights), hurting long sight lines; fog colour does not follow the sky (`k_fog_color` is the night clear colour on every map).
