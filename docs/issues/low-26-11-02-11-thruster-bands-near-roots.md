# Thruster bands near the roots

Area: render-3d, suits
Where: `src/unbound/render/entity_effects.cpp` `addThrusters`, `src/unbound/render/thruster_stalk.hpp` `thrusterAntenna`, `thrusterStalkPath`, `src/unbound/render/tube_path.hpp`

- [ ] (a) [DEEP heavy, side] Main rings now sit whole past the knee, but in profile the bands of neighbouring lower mains overlap into one toothed cyan patch (`generated/sv/thruster-roots-ridge/r3/zoom/deep/heavy/side/450.png` about (386–425, 311–347)); below two pixels at 2.5 m. A faint speckled seam shows in clay where a DEEP main's root sleeve meets its knee ball (`r3/clay/deep/medium/back/450.png` about (525–550, 170–180)).
- [ ] (b) [CORE, side] 1 px stripes on the main trunks break into dashes at 720p, worst at the waist where trunks narrow and gather into a broom on the pelvis (`r1/thrusters/core/jet_down/300.png`). A T-junction remains where an outer waist stripe stops against an outer main's.
- [ ] (c) [DEEP, jet forward, arms] Arm rings near both shoulders break into 1 px dots (`r2/thrusters/deep/jet_forward/300.png` around (575, 240), (700, 235)). Not thruster parts; whether it is on the base is unconfirmed.
- [ ] (d) [narrowed roots] 1 px white slivers show past thinner roots at the shoulder (`r1/thrusters/core/idle/500.png`). Probably suit accent lines; low confidence.
- [ ] (e) [CORE heavy, back and side] Stripes on main trunks cut into slivers and triangular fragments where neighbouring trunks sink into each other (up to the allowed pair overlap) and into the body (`generated/sv/thruster-roots-ridge/r2/zoom/core/heavy/back/450.png` about (1057–1090, 235–280), `side/450.png` about (340–440, 290–340)). Close range only. A corrected picture shows one unbroken stripe per trunk.
- [ ] (f) [CORE and DEEP, side, close] The cyan stripe ends on thruster stalks are ragged and torn; on DEEP the stripe end forms a hard-edged arrow (`generated/sv/round-primitive-levels/after/close/{core,deep}/side/250.png`). The stripe mesh, not the round primitives.

Done when each item is changed or accepted.

The socket sphere drawn by `addThrusterStalkEnds` and the trunk's first samples now share one radius, so a saw-tooth seam ring shows under every trunk cap in clay, and on CORE as the torn stripe end of (f) with stray teal pixels (`generated/sv/thruster-root-thick/extra/after/core/light_arm_gap_back`, `after/core/heavy_quarter`); DEEP shows it too.
