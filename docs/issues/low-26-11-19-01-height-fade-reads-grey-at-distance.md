# Height fade reads grey from the playing field

Area: render-3d, maps
Where: `src/unbound/render/shaders/terrain.frag` (the fade mix on `base`)

Done when a layer faded to white reads as the brightest terrain in frame from 400 m (rabbit_hole's border seen from the field centre at 30 m altitude), clearly apart from grey structures.

- [ ] The fade mixes the unlit colour toward `fade_color` before lighting and distance fog: ambient-only faces, the 0.65 ambient and the fog toward the dark clear colour turn rabbit_hole's white border slope olive-grey, RGB about 110-145 from the field centre and 70-85 from above; close up (about 130 m) it reaches 185-212. Shots: `generated/sv/rabbit-hole-iteration-3/` (`rim_from_centre_n`, `wall_corner_ne`, `top_down`, `snow_close_south`).
