# Possible pinhole crack in the terrain along world x = 0

Area: render
Where: terrain tile seams (terrain mesh build), the column at world x = 0

`katabatic_t2` free camera from world (0, -300, 120) m looking at the centre shows one or two off-colour pixels at (639, 91) at 1280x720 (white and navy); from 220 m at (639..640, 142..143) they are sky blue (30, 62, 162). Both sit on the x = 0 grid line on the far mountain face, which suggests sky through a seam between tiles. Unconfirmed: a close 720p free camera aimed at that spot settles it.

Done when a close shot of that face shows no sky pixels along x = 0, or the pixels are traced to something other than a crack and this file is deleted.
