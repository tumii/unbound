# Fix hover mine readability and animation

Area: render-3d
Where: mine render; hover mine alert/arm flash; hover mine disc angles (projectile.id vs deployable.id); hover mine

Hover/explosive mine rendering. Done when each item below is fixed or decided.

- [ ] (a) [mine render] The dark brown body is at or below the contrast of the ground it lies on (lit face luma 58, rim 40, floor 48 on the grey test floor; worse on brown terrain): add one small always-on emissive pip. Unarmed, armed-idle and the off-half of the alert blink are the same pixels; only a 200 ms flash separates counting-down from live (add an arming indicator).
- [ ] (b) [mine render] In flight a thrown mine is pixel-for-pixel an orange grenade with a grenade trail and pops to a brown disc when it settles. The hovering disc is one flat tone with no underside value, shadow or bob; it reads as a decal, not as something holding itself in the air.
- [ ] (c) [hover mine alert/arm flash] On an EXPLOSIVE hover mine the arm-flash and alert red equals the payload red, so the armed mine is a featureless red ball. Needs a design answer: another value, or the cue elsewhere than on the whole horizontal face.
- [ ] (d) [hover mine disc angles (projectile.id vs deployable.id)] The disc angles pop at the settle instant: the flying round uses `projectile.id`, the settled mine `deployable.id`. Both periods share a 0.4 s divisor, so every mine runs the same shape sequence, only time-shifted. The disc axes come within about 15 degrees of parallel every 1.1 to 1.9 s (unphotographed). No shot beyond 9 m; edge-on the figure is a thin cross.
- [ ] (e) [hover mine] Taste: at range the mine reads as a payload-coloured ball like a thrown grenade; from above the brown body disc vanishes on dark ground.
