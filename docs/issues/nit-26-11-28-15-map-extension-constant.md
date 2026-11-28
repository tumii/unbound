# The map file extension is spelled in several places

Area: maps
Where: `tools/scene_viewer/scene_map.cpp` (`resolveSceneMap`, twice), and the other places that spell `.ubdmap` (`git grep -n '"\.ubdmap"\|ubdmap"'`: map catalogue, build stamp, configs default, tutorial path)

- [ ] (a) The extension is a literal in more than five places; one constant (`k_map_file_extension`) would make the next rename a one-line change.
Done when every code path takes the extension from one constant.
