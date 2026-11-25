# Improve scene lighting and shading contrast

Area: render-3d
Where: render3d lighting; render/renderer3d_impl.cpp ambient/fill lighting; render/renderer3d_impl.cpp terrain/structure tint, wall banding, interior ambient; ambient_ground; tone_specular; shininess

Render-3d lighting is unit work: ambient/fill, material tint and suit shading are tuned (or the backend swapped) so terrain, structure, void and suits separate by value. Done when each item below is fixed, decided with the decision recorded, or confirmed no longer reproducing.

- [ ] (a) [render3d lighting] Only one directional light exists. Shadows and materials are needed eventually; if that exceeds a couple of weeks of work, evaluate swapping the backend for Filament behind the same render3d interface instead of hand-rolling.
- [ ] (b) [render/renderer3d_impl.cpp ambient/fill lighting] Floor, pylon face and off-map void are within a few levels of each other, separable only by wireframe lines; a player who falls in sees an unlit box. Fix ambient/fill lighting in `render/renderer3d_impl.cpp`.
- [ ] (c) [render/renderer3d_impl.cpp terrain/structure tint, wall banding, interior ambient] From the ramp top and the valley floor the cliff lip, ledge, 50 m wall and tunnel mouth are one grey-beige field with no value separation between terrain and structure; the 52 m wall carries no scale cue beyond the faint 2 m grid; under the corridor/arena roof the world is two near-black tones. Geometry is right; this is shading/material work (terrain vs structure tint, wall banding, interior ambient).
- [ ] (e) [render/renderer3d_impl.cpp interior ambient] In enclosed structure halls (katabatic_ta centre towers, `generated/sv/mapfixes-katabatic-ta-2/cA_hollow`, `cB_hollow_up`, `cB_room_down`) floor, walls and ceiling are one flat grey; the shaft hole in the ceiling shows only as a slightly darker square with one thin bright edge, and looking down the shaft the hall's depth cannot be read.
- [ ] (d) [ambient_ground; tone_specular; shininess] Dark-grey suits against the night sky lost contrast (`ambient_ground`); team colour at 50 m cannot be met by shading (main has the same limit at ~20 px); the highlight is invisible on the body with `tone_specular` 0.20 / shininess 24. The developer decides on retuning.

Seen on the hand-edited `dangerous_crossing_t1`/`_t2`/`_ta` bases: inside faces of tunnels and shafts get no darkening and every structure is the same untinted grey, so tunnel mouths, balconies and shaft drops read flat or vanish when the face is lit from behind (shots `generated/sv/mapfixes-dx-ta/base1_quarter`, `x_b1_drop`).
