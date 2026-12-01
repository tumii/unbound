# Side-arm fork reads as an outline box and shimmers

Area: render/arms
Where: `src/unbound/render/entity_effects.hpp` (`sidearmHarnessDraw`, `addSidearmHarness`), `unbound/modelling/suit/forearm_mounts.hpp` (bar radius, link colour)

The knee fork is drawn at rest now and is always visible. Art critic on the scene-viewer stills (generated/sv/sidearm-fork-link/, close/):
- from front and chase cameras it reads as a thin grey rectangle framing the gun, like a selection or competitive-mode outline, not as a load-bearing part;
- at 720p the 3 mm legs render as broken 1 px runs that will crawl in motion;
- the back bar enters the forearm armour on both sides with no visible pivot or collar, so close up it reads as a rod pushed into the armour;
- the link is the fixed forearm-mount grey on every faction, not tied to the colour roles.

Done when the fork reads as a solid part meeting the armour and the grip at 720p in third person, without shimmer, judged in P-ARM-82.
