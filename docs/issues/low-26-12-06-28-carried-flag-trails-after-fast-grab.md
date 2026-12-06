# A flag grabbed at speed hangs metres behind its carrier for a fifth of a second

Area: render-entities
Where: the carried-flag pose in `src/unbound/render/flag_mesh.hpp` (stand-to-carry pull-in)

In `generated/advent/02/feature.mp4` (raindance grab at 181 km/h, frame 202), the flag is still on its stand 3 frames after the grab line, then hangs 1.5 to 3 m behind and below the bot in mid-air for frames 206 to 216, with the utility arm nowhere near it; it reaches the bot by 219. Likely the pull-in blend stretched by the grab speed. Katabatic's camera looks along the path and hides it.
Done when a grabbed flag is visibly held or reaches its carrier within a frame or two at any grab speed.
