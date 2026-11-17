# Jet visuals: flame through the stowed gun, ground-wash dome, one exhaust hue for every faction

Area: render-3d, effects
Where: `src/unbound/render/entity_effects.cpp` (flames, ground wash), `src/unbound/render/faction_style.hpp` (effect colours)

Seen by the art critic on `generated/sv/pack-box-prune/jet/` (pre-existing, identical on main):
(a) Medium side view jetting up (`after/t1/medium/up_side/300.png`): the tall main flame is drawn through the stowed gun's block behind the back (low confidence it is real depth overlap and not a nearer flame).
(b) Jetting while running (`*/fwd_*`): a large translucent teal hemisphere with a pale cylinder wraps the suit and fills most of the frame; at range it hides the jetting player.
(c) DEEP's thrusters glow the same cyan as CORE's in the viewer; `docs/background/deep.md` gives DEEP yellow and orange. May be the viewer's default effect colour.
(d) Taste: the heavy's back while jetting up is one slab of about ten merged columns hiding legs and pelvis.
Done when (a) to (c) are confirmed fixed or ruled intended by the developer.
