# Classic interiors as box shells play differently from the originals

Area: maps (classic import)
Where: `maps/tools/classic_placement.py` (`interior_box`), `maps/tools/interior_solid.py`, `maps/tools/t1_to_source.py`, `maps/tools/t2_to_source.py`; maps `t1_dangerous_crossing`, `t2_scarabrae`

Interiors are outer-shell boxes of their BSP at 2 m resolution. Two places may still play differently from the originals, to be confirmed in P-MAP-75:
- (a) `t1_dangerous_crossing` (and `dangerous_crossing_t1`): the four `flatbrdgcap` end caps may still wall off the deck at each end of both spans; the two spans also differ by 0.6 m in height.
- (e) `t2_scarabrae`: the team-1 base cuts up to 8.2 m into a hilltop at one corner; the original base floats clear (follows from the 9 m / -1152 m terrain origin).

Done when P-MAP-75 step 3 finds the caps passable at deck height and the Scarabrae base clear of the hill, or when the converters handle them.
