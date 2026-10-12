# Port-to-rig conversion written three times

Area: build/hygiene
Where: app/main.cpp, tools/scene_viewer/scene_viewer.cpp defaultThirdPortRig, view_cameras_test.cc, ThirdPersonRig, GameConfig

Done when the conversion exists once and every caller uses it.

- [ ] (a) The metre-to-mm port-to-rig conversion is written three times (`app/main.cpp`, `tools/scene_viewer/scene_viewer.cpp` `defaultThirdPortRig`, `view_cameras_test.cc`), and `ThirdPersonRig`'s member defaults repeat the port-1 numbers `GameConfig` owns. Single-source.
