# Fix disc bead streak and trail art

Area: render-3d
Where: drawProjectiles; disc trail render; tracer; arena wall; L launcher laser

Disc projectile and trail visuals. Done when each item below is fixed or decided.

- [ ] (a) [drawProjectiles] The disc's translucent bead streak outsizes the disc head so a disc in flight still reads as a comet. Shrink the streak relative to the head.
- [ ] (b) [disc trail render] Developer taste: the disc trail is still as wide as the disc (dimmed to 0.3 alpha); a thinner trail changes the plan. After a 10-20 ms hop the dish reappears at its target shape.
- [ ] (c) [tracer; arena wall; L launcher laser] The tracer is drawn as visible stacked beads; suits clip through the arena wall in long scenes; a cyan laser from the hand with L launchers.
