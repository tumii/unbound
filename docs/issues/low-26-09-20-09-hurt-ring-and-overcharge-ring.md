# Hurt ring and overcharge ring legibility, colour roles, cleanup

Area: hud/ui
Where: k_hurt_ring_duration_ns; hurt ring colour/alpha; hurt ring; hurt ring, k_banner_bad_color, hit marker; hurt ring, shield; hurt ring, centre message lines; overcharge ring, hurt arc

One unit of work: hurt ring and overcharge ring legibility, colour roles, cleanup. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (b) **Decide: hurt ring red over bright sand is salmon and fades after about 150 ms**: Over bright sand 0.45-alpha red is salmon (213,139,119) and the cue is gone after about 150 ms (on dark sky about 250 ms). Raise contrast or accept.
- [ ] (c) **Hurt arc flips a third party's blue suit to maroon; ego suit mimics a second arc**: The bright arc flips a third party's blue suit to maroon ((60,96,151) -> (126,82,109)); the shooter itself is rarely under its own arc because the arc is a compass bearing, not a screen position. In third person the ego's own red suit sits inside the annulus at the bottom and mimics a second arc.
- [ ] (e) **Decide: shield-specific cue for the victim**: The victim gets no shield-specific cue; the hurt ring is the same red when the shield absorbs.
- [ ] (f) **Hit-from-front red arc haze sits under centre messages**: A hit from the front puts the red arc's haze under all three centre-message lines at 720p and 1080p (up to y about 90 / 130); the red 'the flag was returned' loses contrast; the cyan ring's top also sits behind the messages at 720p. A backing behind the centre messages or moving them would fix it.
- [ ] (g) **Decide: overcharge ring as solid cyan donut; red arc softness and colour**: Taste: the overcharge ring reads as a solid cyan donut in the aim zone (the sin profile keeps it near full over its width; targets at mid range are seen through it); the red arc is softer than the cyan beside it and turns brownish over grey ground; the damage red is close to the red team colour (colour-override work).
