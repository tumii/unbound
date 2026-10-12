# Scene viewer silently skips shots off the 10 ms tick

Area: tools/scene_viewer
Where: tools/scene_viewer/scene_viewer.cpp (shot loop, `binary_search` on `tick * k_tick_ms`), tools/scene_viewer/scene_script.cpp (`--at` parsing)

`--at 75` (or any time not a multiple of the tick) writes no picture and exits 0, so a scene script that asks for half of a 150 ms switch produces nothing without a warning. Either reject such values in `--at` parsing with an error naming the tick, or round them to the nearest tick and say so.
