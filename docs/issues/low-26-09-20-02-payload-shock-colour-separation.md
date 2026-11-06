# Separate shock cyan from payload and faction colours

Area: render-3d
Where: shock visuals colour, guidance/; payload colours, body shading

Colour separation of shock/payload visuals. Done when the colour decisions are made and each item below is addressed.

- [ ] (a) [shock visuals colour, guidance/] Cyan is also the core faction's tertiary emissive in `guidance/` and sits next to the shield-border blue on a blue suit; decide before more shock visuals land.
- [ ] (b) [payload colours, body shading] Explosive red is the dimmest payload after the 0.65 body shading (luminance 0.19 against 0.40 orange, 0.51 cyan). Rail and mortar separate by brightness inside one hue family; no frame shows the slug and the shell together (shoot at 160-200 ms, not 250). During the red arm flash a red core is invisible and an orange one weak (transient).
- [ ] (c) [shock baton head, shield overlay] The swung shock baton is the same cyan as the target's shield capsule, so at contact its thicker head disappears into the shield (first person and top view at 220 ms, `generated/sv/shock-baton-model/r0/first_light/220.png`, `top_light/220.png`); the head reads only against background. Separate the baton or the shield hue, or outline the head.
