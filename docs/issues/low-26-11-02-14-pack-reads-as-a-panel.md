# The pack reads as a wide panel, not a ridge

Area: render-3d, suits
Where: `src/unbound/render/pack_ridge.hpp`, `src/unbound/animation/pack_shell.hpp` `packBodyOutsideMm`, `unbound/modelling/suit/body_proportions.hpp`; shots in `generated/sv/pack-ridge-cut/views/`

On all nine suits the back carries a wide, flat, square-cornered panel (by pixel count light about 285 by 400 mm, heavy about 430 by 525 mm, depth about 90 mm), against `docs/background/suit.md` "A ridge along the upper spine, deeply integrated. No separate box, no jetpack." The lowest stow sits at the waist, so the cut hardly shortened it; the fault is width and flatness. The developer chose to reshape it before `PLAN-pack-ridge-armour`, which is held.

- [ ] (a) [shape, every faction but MERC] A narrow raised mass down the centre of the back, deepest high up and tapering to nothing, the suit's own back showing either side. That moves the tube bases, which now enter the panel's sides, and the strap landings on its top face, and redefines "a stowed gun with nothing behind it": guns already overhang on the medium and heavy. MERC keeps the plain panel on the developer's word.
- [ ] (b) [DEEP light] A plain grey panel on a dark suit, the most pasted-on of the nine (`views/deep/light/bare/back/100.png`). The reshape includes it: at least a slim plated ridge.
- [ ] (c) [lower end] The panel's front stands 14 to 26 mm off the back, so its end hangs free of the waist near the exact side view, 2 to 3 px at 3 m, ground showing through on the DEEP medium and heavy (`views/deep/medium/bare/side/100.png`, `b2/sliver_merc_medium/100.png`). The standoff is old, the cut exposes it. A corrected picture shows the lower end meeting the back.
- [ ] (d) [MERC, stays] The panel's top is a straight ledge cutting the hex lattice off in a hard line.

Done when the backlog item from the developer has landed, or the panel is accepted.
