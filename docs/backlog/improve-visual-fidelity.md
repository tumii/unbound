current poly count was tested to not be an issue, even on low-end GPUs.
create a plan to increase the fidelity of all models to the level of the CORE heads (round etc.).
plan into it that we might want to still use adaptive meshing and/or two levels of triangle counts (high and ultra).
think about utilizing fable5.2 heavily, since it is reportedly good for 3d art (and we have a banked fable-only reset to burn).
Points to be considered:
* round shapes shall be round
* main thrusters shall be attached below the lowest stow rather than sprouting from the back-side of the models.
* core heads:
  - add mouth tentacles (c'thulu like, light has more of a 4 small tentacle chin beard, medium more beard and heavy a full beard of tentacles that hang down)
  - these shall have the typical glow lines (with lower glow or not as lines but as dots in a line)
* deep heads:
  - add mandible-like mouth pieces that again grow with size
* merc heads:
  - ROUNDer with a deliberate stealth-like edge above the eye slits
  - elf-ears become part of the shape of the head, extending the line above the slits to the sides as short angled stumps
  - vertical slits shall become a bit more prominent (longer, not thicker)
* core and deep render too darkly, they should be identifyable gray and slate blue (as defined in the art files)
  - if they already HAVE that color but the rendering is just to dark -> the perceived color should match, undersuit can be darker than the defined main color, but the muscles/plates shall be identifyable blue/gray.

animations:
* running shall make the upper body also react (lean into the right direction, currently it is just straight, leading to very strange running look)
* this also holds for sidewards strafing -> head shall move smoothly as before, exactly with player view, but the body shall also lean into the left/right (e.g., for the change-direction movement, the body more or less makes a line with the feet that excert the force to move it to the other side)
* thrusters shall move/rotate smoothly (but quickly) to the fire positions rather than snapping
  (They could also get a pass on when they can fire, I think it should be more often than they do)

terrain:
* can we get smoother curves? the terrain should be very smooth from the smoothing of the points, but we see only very few triangles.

investigate:
* how much would a simple lighting system cost?
