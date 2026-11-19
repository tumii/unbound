# Heel orb look

Area: render (mesh suits, thrusters)
Where: `src/unbound/render/entity_effects.cpp` (heel branch of `addThrusters`), `unbound/modelling/suit/thruster_placement.hpp` (`heelThrusterOffset`)

- (a) The boot is not carved round the heel orbs: the boot surface cuts through each orb, and a forward-down or sideways-low flame may start inside the boot.
- (b) From the side, the medium's and heavy's heel orbs hang about 2-3 cm below the sole (`generated/sv/heel-thrusters/team*/{medium,heavy}/side/100.png`); from behind, the heavy's four orbs read as roller-skate wheels. Whether an orb meets the ground before the sole mid-stride, on slopes or when skiing is unshot (P-REN-118).
- (c) Taste: the heavy's two inner orbs nearly touch across the gap between the feet, so from behind four orbs read as one bar, more so with four parallel flames (`heavy/heel/100.png`, `extra/team*/heavy_jet_left_heel/600.png`).
- (d) Taste: at the heavy's 25 mm setback its orbs look stuck on behind a rounded heel cap rather than set into it.
- (e) Seen alongside, probably already present before the heel orbs: soft white glow patches on both shins of the CORE heavy (`team1/heavy/front/100.png`, `extra/team1/heavy_walk_side/450.png`), and see-through copies of the boots trailing behind in jet and dash shots (`extra/team*/heavy_jet_back_heel/600.png`).

Done when (a) the boots are carved, (b) the orbs sit at or above the sole or the developer accepts them, (c) and (d) are ruled on, and (e) is identified and fixed or split off.
