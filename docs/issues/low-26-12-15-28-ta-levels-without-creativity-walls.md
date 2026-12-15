# TA levels without creativity walls do not convert

Area: maps (classic import, TA)
`ta_blueshift`, `ta_hellfire`, `ta_icecoaster` and `ta_perdition` exit 2 in `maps/tools/ta_to_source.py` with `0 creativity walls, expected exactly 4`: the converter takes its play bounds from the four `CreativityWall` meshes, which these levels lack. The bounds need another source (the terrain extent, or a level volume the dump does not carry yet).

Correct: the four levels convert with play bounds that match the original and join the TA classic pack.
