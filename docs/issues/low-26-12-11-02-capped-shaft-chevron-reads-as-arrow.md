# Capped max-range shaft: the chevron reads as an arrow, not as "range continues"

Area: hud/ui
Where: `render/crosshair_tilt.hpp` `crosshairShaftChevron`, `crosshairShaftEnd`; `render/hud.cpp` `drawCrosshairElement`

The mortar's level max-range drop (about 35.5 degrees) lies outside half the vertical view at the default FOV (90 degrees horizontal, about 29.4 half vertical), so the extended shaft is cut at `k_crosshair_reach_drop_max_fraction` of the viewport height and ends in a downward 45 degree chevron. In screenshots (720p, unguided, view level or 20 degrees down) the chevron is a standard down arrowhead at the end of a long stem, 28 px above the W key cap, and reads as "press W" or "look here". Guided out of reach, the chevron floats mid-line with the link continuing below it to the X and reads as "the target is down there". For the mortar the shaft's bottom is therefore not a max-range mark at the default FOV, only a cue that range continues; the grenade launchers stay below the cap and keep the mark.

Done when a capped shaft ends in a mark that reads as "cut off, continues beyond" (an open, interrupted or fading end) and the guided out-of-reach mortar picture no longer suggests a target at the chevron, or the developer accepts the arrow.
