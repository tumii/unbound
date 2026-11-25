# maps/tools/README.md still says no default map has its own source folder

Area: maps, docs
Where: `maps/tools/README.md`, the paragraph on how the default variants bake (about lines 97 to 101)

The paragraph says no default variant has its own source folder and that `raindance_t1`, `raindance_t2`, `dangerous_crossing_t1` and `dangerous_crossing_t2` bake their `t1_`/`t2_` source with `--refine 8` (`dangerous_crossing_ta` its `ta_` source with `--refine 2`). All five now bake from their own hand-edited `<name>_source/` folder with `refine` in the manifest.
Done when the paragraph describes the hand-edited defaults as they are.
