# Decide: Are the classic T1/T2 interiors as 2 m box shells good enough?
Area: maps (classic import)
Where: `maps/tools/classic_placement.py` (`interior_box`), `maps/tools/interior_solid.py`, `maps/tools/t1_to_source.py`, `maps/tools/t2_to_source.py`; maps `t2_katabatic`, `t2_raindance`, `t2_dangerous_crossing` and every `t1_`/`t2_` port

A player on a classic T1/T2 port sees bases built from boxes: walkable slopes as wedges, steep or hidden slopes as 2 m stairs, each box drawing its own grid seam. On `t2_katabatic` and `t2_raindance` a terrain pit under the base may be unreachable, and on `t2_dangerous_crossing` the bridge ends lack the original's thin gate frames.
Interiors are outer-shell boxes of their BSP at 2 m resolution; detached fragments (the gate frames) are dropped. ISSUE 26-11-19-12 holds the two places that may play differently from the originals. P-MAP-75 shows them.
Options: (1) accept the box shells, unreachable pits and missing gates; (2) fill unreachable pits; (3) keep detached fragments such as the gate frames; (4) a finer shell resolution or slopes instead of stairs.
