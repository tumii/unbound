# Advent 15 shenanigans: the follow camera loses tumi during the sprint

Area: presentation (advent capture)
Where: `tools/capture/advent/15/shenanigans.track.ubd`, the `follow @242800` key

The rig behind and above imot (`eye 0,-6000,2500 at 0,12000,0 fov 75`) keeps imot's facing while tumi swings 10-30 m to either side on the rope; tumi is in frame only about four times in 10 s, and the still at 255600 shows imot from behind with the rope off the left edge. Art critic's untested proposal: `eye 0,-12000,7000 at 0,12000,0 fov 90`; fallback, follow tumi from in front looking back at imot (`follow @242800 6 eye 0,9000,4000 at 0,-12000,0 fov 85`). Done when the shenanigans stills at 255600 and 264600 show both players with lances out.
