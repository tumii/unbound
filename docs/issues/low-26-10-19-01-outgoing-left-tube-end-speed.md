# Outgoing left tube end moves up to 54 mm per ms

Area: arms/animation
Where: `src/unbound/animation/tube_switch.hpp` (`tubeCurves`, the outgoing tube leg), `unbound/modelling/suit/tube_arms.hpp` (`hand_back`, `swing_back`)

While the left tube holds the outgoing gun on its 50 ms leg (`hand_back -> swing_back -> stow`), its end sits on the gun's front attach, which sweeps through two quarter turns of a long gun: 34.7 / 51.9 / 53.5 mm per ms (light / medium / heavy) against the 20 mm per 1 ms every other gun anchor and tube end keeps. Inherent to the barrel-up `hand_back` and the leg's length; the tube plan's continuity line counted it as a jump. The art critic saw no pop at play speed.
Done when the leg's keys or timing keep the end under 20 mm per ms, or the developer accepts the bound as stated on `tubeCurves`.
