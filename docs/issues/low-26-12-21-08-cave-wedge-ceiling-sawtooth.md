# A sawtooth shows where the cave's hole wedges meet the ceiling

Area: render (terrain), maps (ubd_cave)
Where: `maps/ubd_cave_source/gen_cave.py` (`floor_height`, the wedge line); terrain mesh of layers 2 and 3

Seen from just under the roof behind a hole (`generated/sv/cave-wedges/r3/lip_close_below`: camera 100000,100000,16000 looking at 98500,98500,25000), the line where the floor wedge meets the ceiling is a sawtooth at the authored grid's resolution: the two heightfields' triangles cross instead of meeting on one edge. From the plaza the line is not visible. Done when the meeting line reads as one smooth curve from under the roof.

The wedge's top line now follows the hole's circle over its outer quarter, so the sawtooth sits right at the hole's rim: seen from below at about 141 m (inside closed rock) the teeth are about 100 px tall at 720p and the hole's black shows between the middle teeth (`generated/sv/cave-wedge-sides/ws1/lip_close_below/100.png`).
