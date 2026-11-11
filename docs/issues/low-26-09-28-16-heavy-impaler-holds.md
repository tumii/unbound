# Impaler holds and first-person view

Area: arms/animation
Where: rail arm impaler holds; impaler L hold; `unbound/modelling/suit/hold_table.hpp` hold rows

Done when held or accepted.
- [ ] (a) Heavy impaler S/ex S not held by claws; impaler L reached only from +15: The heavy arm-slot impaler S / ex S hanging gun is not held by the claws at any pitch. Impaler L is reached drawn only from +15 degrees (was 0, folded-limb rail); impaler gun clearance counts the spine only, not the open limbs.
- [ ] (b) Heavy impaler L: hands float about 0.25 m below the eye-level spine: On the heavy's impaler L the hands float about 0.25 m below the eye-level spine.
- [ ] (c) Crossbow limbs on the crosshair: at -60 the limbs of the hand-held impalers (light impaler S, medium and heavy impaler M, heavy impaler S) run through or a few pixels from the screen centre; at 0 and +30 a horizontal limb crosses the centre column just under the crosshair. The view-cover metric does not weigh the centre. A corrected picture keeps a clear window around the crosshair at every pitch. With the hand-held barrels on the aim, the heavy's impaler M muzzle sits about 135 px from the centre at 720p from -45 down and its rotating cross head sweeps through the crosshair bracket in some phases while firing (`generated/sv/hold-barrel-aim/x_hud_heavy_impaler_m_p-45/1520.png`, `x_hud_heavy_impaler_m_p-60/1560.png`).
- [ ] (d) Large-carrier crossbows show only a limb: in first person the heavy's impaler L at level aim, and impaler M / EX M on the large carrier at -10..+10, show one limb slab at the top-left with no barrel, bolt or muzzle, so the player cannot tell the weapon or where rounds come from. The large impaler M and EX M's gun share at +10 is below the floor and listed as a yield (`k_hold_yields`, issue 26-11-11-06).
