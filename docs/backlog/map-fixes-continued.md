- first small adaptation: the map string in the hud shall not be pruned to 8 letters. it shall go to the second line. the bonus string comes to a third.
if any line is still too long, the overlap with the eventlog is accepted (will be minimal anyway).

- dangerous crossing t1 has burried bases of the pagodas, rais the pagodas so their floor is not burried (screenshot_20261127_163552, screenshot_20261127_163637)

- same for dangerous crossing t2 (screenshot_20261127_163919, screenshot_20261127_164023)

- the arx_ta base deck is wrong:
 - screenshots/ArxBase.webp is the reference for a top view
 - screenshot_20261127_093252 is how it is in-game. compare and improve:
   -- the deck is beveled all around (orange in the reference)
   -- the flag bridge is shorter at the front
   -- the base plate is cut off ad the edges on the front
 - screenshot_20261127_093208: start pipe has an ugly cut, put a block here instead of the last aqueduct segment
 - screenshot_20261127_093221 aqueduct horizontal protruding staggered blocks shall be removed, the flanks can be smooth from top to bottom
 - screenshot_20261127_093316 the ramps in the aqueducts shall go down to the bottom (no way below them); there are 3 of them, one in each base and one in the middle of the map, fix all.
 - screenshot_20261127_093323 the front pagoda shall be a house instead; the one at the vehicle platform can stay a pagoda (even though it is not in the original, but it is in-style with the other maps with vehicle platforms.)
 - screenshot_20261127_093344there are strange protrusions at the house sides, remove
 - screenshot_20261127_093422 render artifact: there seem to be holes in the mesh (you can see below the map)
 - screenshot_20261127_093449 try fitting a smarter deck at the bends of the pipe (one round plate should do it, right, instead of n squares that leave holes... ) (applies to all bends with decks next to to them; for the outsides: does it work to do a square block and just extrude the circular one?)
 - screenshot_20261127_093456 simplify: one stright deck below the pagoda up to the aqueduct
 - screenshot_20261127_094045 more artefacts in the terrain mesh at the aqueduct bends (near the side-cities)

