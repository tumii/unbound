# Single-source helpers duplicated between main.cpp and scene_viewer

Area: build/hygiene
Where: main.cpp, tools/scene_viewer/scene_viewer.cpp:flagStandObjectives; app/main.cpp, defaultThirdPortRig, view_cameras_test.cc, ThirdPersonRig, GameConfig

Done when each helper below exists once and both callers use it.

- [ ] (a) `flagStandObjectives` is duplicated; move it to one shared place.
- [ ] (b) The metre-to-mm port-to-rig conversion is written three times (`app/main.cpp`, `tools/scene_viewer/scene_viewer.cpp` `defaultThirdPortRig`, `view_cameras_test.cc`), and `ThirdPersonRig`'s member defaults repeat the port-1 numbers `GameConfig` owns. Single-source.
