# assemble.py always reads the committed series.json, so main's sections handling has no fixture test

Area: capture
Where: `tools/capture/advent/assemble.py` (`SERIES_PATH`, `main`), `tools/capture/advent/assemble_test.py` (the two `main` sections tests)

`main` reads `SERIES_PATH` (the `series.json` next to the script) and neither its usage nor its docstring offers another path. The `main` tests for the per-video `"sections"` key therefore run against the first committed video whose `sections.gameplay` is not `gameplay.mp4` and skip when none is; removing that key from `series.json` silently turns them off. `ASSEMBLY.md` line 10 still says `--sections` holds `feature.mp4`, `gameplay.mp4` and `shenanigans.mp4`.
Done when `main` takes a documented series path (an option or an overridable module path) and the sections tests use a fixture, and ASSEMBLY.md line 10 names the sections key.
