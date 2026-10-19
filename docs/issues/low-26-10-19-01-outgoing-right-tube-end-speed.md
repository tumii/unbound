# Outgoing right tube end chases the gun's free end

Area: arms/animation
Where: `src/unbound/animation/tube_switch.hpp` (`tubeCurves`, the outgoing tube leg), `unbound/modelling/suit/tube_arms.hpp` (`hand_back`, `swing_back`, the stow)

On the outgoing tube leg the gun is driven by its muzzle face (the left tube holds it) and its rear face swings free; the right tube's end follows that rear face at 210.8 / 229.1 / 324.5 mm per ms (light / medium / heavy, pitch 0) against the 20 mm per 1 ms every other tube end keeps. Measured only; `tubeCurves` states the exception.
Done when the leg's pacing keeps that end under 20 mm per ms (see 26-10-19-04 (f)), or the developer accepts the bound.
