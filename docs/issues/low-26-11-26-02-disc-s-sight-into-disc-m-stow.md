# Stowed disc launcher S sight block reaches into the stowed disc launcher M

Area: animation, render-3d
Where: `src/unbound/animation/thruster_layout_check.hpp` (`stowFitDepthMm`), `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows`, stows)

Art critic, medium suit with `disc_launcher_s` and `disc_launcher_m` stowed, back camera at 1920x1080, 1.8 m: "the stowed S disc's top sight block reaches up into the bottom edge of the stowed M disc plate; touching or interpenetrating while both are at rest" (confidence low to medium; shot `generated/sv/handover-stow-turn/medium-disc/back-close/300.png`). `stowFitDepthMm` is 0 on every suit, but it measures the stow solids, so a drawn part outside them (the sight block) can still meet the other stow.
Done when a close side or top shot shows a gap, or the contact is measured and cleared or accepted.
