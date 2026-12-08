# Fix arm-row and weapon pip-row HUD gaps and nits

Area: hud/ui
Where: render/hud.cpp arm row; arm row; render/hud.cpp arm row reload overlay; render/hud.cpp:draw_arm_row ArmItem::k_weapon; render/hud.cpp:drawPipRow; weaponRowPipFills; physics/arm_step.hpp (`refillPouch`, `takeArm`); arm-slot weapon row (render/hud.cpp); render/hud.cpp weapon row; render/hud.cpp impaler rows; hud.cpp draw...

One unit of work: fix arm-row and weapon pip-row HUD gaps and nits. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **BALL arm item HUD bar**: The BALL arm item has no HUD bar (the FLAG arm row shows one pip while carrying).
- [ ] (b) **One-pip protector arm row reads as a weapon ammo bar**: The one-pip arm row has the shape of a weapon ammo bar; mid-refill a half bar may read as 'half a protector'.
- [ ] (c) **Decide: reload overlay unreadable on pale pips**: The reload overlay (white, alpha 90) reads on empty pips, is faint over the pistol's yellow pips and invisible over the impaler's pale pips, so a partly spent magazine that is reloading looks like one that is not. A stronger alpha, a hard leading edge or a dark bar would fix it. Developer picks the treatment; also covers the reloading-vs-partly-spent confusion in the arm row (a distinct tone or frame while reloading).
- [ ] (e) **Pip row nits: stretch, untestable branch**: Pips stretch to the row width so the shotgun's two read as two bars, and 12 pips are counted where a numeral would be read (taste). The "magazine over the cap" branch of `weaponRowPipFills` has no test: no weapon in the table has a magazine above `k_weapon_row_max_pips`, so it is unreachable through the public API until one does.
- [ ] (g) **Holstered weapon HUD row keeps a stale partial cooldown fill after a switch**: Right after a weapon switch the holstered weapon's row keeps a stale partial cooldown fill (probably pre-existing; seen in `switch_back_m_first_hud/1550.png`). Clear or hide the fill for non-held rows.
- [ ] (h) **Impaler HUD: ready vs almost-ready identical; pink near melee white**: Ready and one-tick-before-reload-complete are the same full bar; the impaler rows' pale pink sits close to melee's white.
- [ ] (j) **Weapon badges collide across families (SHO, IMP S)**: Weapon badges collide across families (`shock_baton`/`shotgun` -> 'SHO'; `impaler_s`/`imploder_s` -> 'IMP S'). Use distinct badges or icons.
