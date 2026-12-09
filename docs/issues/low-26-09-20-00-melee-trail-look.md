# Fix melee trail colour, shape and timing

Area: render-3d
Where: k_shock_color, default player effect colour #33CCFF, melee trail; melee trail draw; melee swing trail

Melee swing trail rendering. Done when each item below is fixed or decided.

- [ ] (a) [k_shock_color, default player effect colour #33CCFF, melee trail] The default player effect colour `#33CCFF` is one green step from `k_shock_color` `#33F2FF`: once the blade box is gone, the shock baton's trail and the sword's are the same picture (`b_*_front_1080/400.png`), and the baton's leading slab does not stand out of its own trail. The melee trail is also cyan whatever the team or payload language says. The sword's own blade box is light grey, but its trail still takes the wielder's effect colour (`entity_effects.cpp` `addMeleeSwing`), so a team-1 sword swing leaves a cyan trail that reads as a shock baton swing; under a colour override the sword's trail would follow the override while the baton's would not. Design decision: separate the colours or colour the trail by team/payload/weapon.
- [ ] (b) [melee trail draw] The trail is a fixed count of slabs; face-on it opens into a rake (`d_light_up_top_1080/300.png`), and a tilted plane is face-on to ordinary cameras. First person draws no trail and at high pitch the blade barely enters the frame.
- [ ] (c) [melee swing trail] The swing trail reaches full range while the blade is still extending (reads as the blade lagging its trail); first person never shows the extension - the full blade appears at once.
- [ ] (d) [melee trail draw] After the arc the trail is a full-width band at chest height through the whole 50 ms put-back and still strong 70 ms after it; from the front it hides the grip going back onto the rail.
