# Port-to-rig conversion written twice

Area: build/hygiene
Where: shell/cameras.cpp thirdPortRig, tools/scene_viewer/scene_viewer.cpp defaultThirdPortRig, ThirdPersonRig, GameConfig

Done when the conversion exists once and every caller uses it.

- [ ] (a) The metre-to-mm port-to-rig conversion is written twice (`src/unbound/shell/cameras.cpp` `thirdPortRig`, `tools/scene_viewer/scene_viewer.cpp` `defaultThirdPortRig`), and `ThirdPersonRig`'s member defaults repeat the port-1 numbers `GameConfig` owns. Single-source.
