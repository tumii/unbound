# Plain-suit pass: tool and scene-script leftovers

Area: tools
Where: tools/arm_layout/search_main.cpp (row paste), tools/scene_viewer/scenes/deep_plates_f_pack_bare.sh, tools/scene_viewer/scene_viewer.cpp (camera distance)

- [ ] (a) `search_main` still prints `.weapon_arm_segment_length` when it pastes a row; that field no longer exists, so a pasted row does not compile.
- [ ] (b) `deep_plates_f_pack_bare.sh` describes a pack spine ridge and lobes; no pack is drawn.
- [ ] (c) The scene viewer's `side` and `back` cameras frame identically at `--distance` 1000, 1200, 1500 and 2500; only `third` and `front` honour it, so there is no helmet or arm-root close-up from the side or back.
- [ ] (d) Comment lines rewrapped unevenly in `anatomy_b_heads.sh`, `anatomy_d_motion.sh`, `suit_mesh_a_three_suits.sh`.
