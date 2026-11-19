# Classic import tooling still describes the old map layout

Area: maps (classic import)
Where: `maps/tools/ter_to_source.py` (module docstring, `--name` help), `maps/tools/README.md` (conversion commands)

- (a) `ter_to_source.py`'s docstring example still runs `--name katabatic_t2 ... --out maps/katabatic_t2_source`, and its prose and `--name` help name `katabatic_t2`, `raindance_t2`, `dangerous_crossing_t2`. Followed today it creates a source folder for a default stem; default stems have none (they are their `t1_`/`t2_`/`ta_` classic baked with `map_compile --refine N`).
- (b) The README's conversion commands now convert at the source's own density without `--upsample`. The checked-in grids of `t2_dangerous_crossing`, `t2_riverdance` and the `ta_` maps came from upsample 2, crop, then `--unsample --offset 1`, one old cell per side smaller; whether a fresh conversion with the README command gives the same grid size (511 against 513 for TA) and extent is unchecked, since `maps/classic_import` is not in the tree. If not, the hand-moved edge spawn vertices need redoing after a re-conversion.

Done when the examples name `t1_`/`t2_`/`ta_` stems and a README command reproduces each checked-in grid (or the README states the extra step).
