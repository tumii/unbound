# Black patches in the skatepark's terrain backdrop, dashed far rim lines

Area: render-3d, maps
Where: `skatepark` map, terrain above the horizon; structure rim lines

Screenshots from the half pipe show black patches with yellow or orange edges in the brown terrain above the horizon, one with a pale sliver (`--map ubd_skatepark`, spawn `-40000,132000,14500` on today's smaller map; seen on the previous layout, third camera). They read as holes in the terrain or backdrop. The far purple rim line breaks into dashes at distance (aliasing or z-fighting). Medium confidence; art critic.

Done when the patches are confirmed intended or removed, and the rim line holds at distance.
- [ ] The green entrance's far rim outline seen from the canyon edge (about 150 m, edge-on) breaks into a dotted tail behind the refined ceiling's bumps (`generated/sv/terrain-refine-multi-layer/after2/sp_canyon_edge`).
