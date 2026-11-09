# The map README says structures default to ground_relative true; the compiler defaults to false

Area: maps, tools
Where: `maps/tools/README.md` "Map source format" (structure keys); `src/unbound/world/map_compile_lib.cpp` (`optBool(s, "ground_relative", false, ...)`, same for objectives)

A map author following the README places a structure without `ground_relative` expecting it on the ground and gets an absolute z instead.

Done when the README states the compiler's default (false) for structures and objectives.
