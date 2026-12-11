# Decide: On Katabatic T2, do the half-buried village pillar blocks, the carved face behind team 2's fence and the hidden base window stay?
Area: maps
Where: `maps/katabatic_t2_source/gen_katabatic_t2.py` (villages' pillar base blocks, base plate carve, north building window x 12..17 m, z 8.25..9.42 m, and porch roof x 15..23 m, z 7..8 m, module docstring lines 57-58), `maps/katabatic_t2_source/katabatic_t2.json`

A player on `katabatic_t2` sees the village pillars stand on base blocks, some half buried where a ridge runs through (team 1's arms toward +v and −v, three of team 2's arms); behind team 2's north-east base fence the carved terrain face can look like a jagged cliff with a spike; and the base's upper-room window sits just above the 8 m porch roof, so it is hidden from the field and cannot fire down at the ground in front of the base.
The generator places each pillar's base block at the deck plan regardless of the ridge, carves the base plate into the snow, and puts the window at z 8.25..9.42 m over a porch roof at z 7..8 m (`gen_katabatic_t2.py:57-58`). P-MAP-115 and P-MAP-112 show them.
Options: (1) keep all three; (2) lower or trim the buried base blocks so they read as footings; (3) smooth the carve behind team 2's north-east fence; (4) move the window or the porch roof so the window sees the ground in front.
