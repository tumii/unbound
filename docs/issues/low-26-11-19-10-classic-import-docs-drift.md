# Classic import tooling still describes the old map layout

Area: maps (classic import)
Where: `maps/tools/README.md` (conversion commands), `maps/tools/ter_to_source.py` (code link)

- (b) (TA maps only; T1 and T2 sources reproduce from their README commands.) The README's conversion commands now convert at the source's own density without `--upsample`. The checked-in grids of `t2_dangerous_crossing`, `t2_riverdance` and the `ta_` maps came from upsample 2, crop, then `--unsample --offset 1`, one old cell per side smaller; whether a fresh conversion with the README command gives the same grid size (511 against 513 for TA) and extent is unchecked, since `maps/classic_import` is not in the tree. If not, the hand-moved edge spawn vertices need redoing after a re-conversion.

Done when the examples name `t1_`/`t2_`/`ta_` stems and a README command reproduces each checked-in grid (or the README states the extra step).
