# Decide: Is Drop dense enough, and are its rings tall enough?
Area: maps
Where: `maps/ubd_drop_source/gen_drop.py`, `maps/ubd_drop_source/ubd_drop.json` (`structures`)

A player on `ubd_drop` flies a 200 m circle holding 45 structures; ring towers stand about 47 m apart and the rings rise 5 m to 30 m above the resting terrain. The question is whether the circle feels too sparse to fight in and whether the rings should stand 10 m higher.
`gen_drop.py` writes the 45 structures of the manifest (outer ring rising toward east and west, inner ring toward north and south, corner towers holding the spawns). P-MAP-05 shows it in play.
Options: (1) keep the layout; (2) add structures (a third ring or more towers per ring); (3) raise every ring by 10 m.
