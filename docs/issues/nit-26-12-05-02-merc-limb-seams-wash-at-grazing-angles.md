# MERC limb seam lines smear into a teal wash at grazing angles

Area: render-3d, suits
Where: `src/unbound/render/mail_pattern.hpp` `hexLatticeAt` (mirrored in `shaders/entity.frag`), on the upper arm and forearm ring skin

Seen from above at a grazing angle, MERC's glowing hex seams on the upper arm and forearm merge into a continuous teal wash instead of thinning out (art critic, shoulder-cap shots, on `main` and after: `generated/sv/backside-leftovers-caps/arm/before/sq_t3_light_r`, `after/sq_t3_light_r`, `arm/extra/rest_top_l_t3_light`).
Done when the seams on a grazing limb face fade toward the body tone without a solid glow band, or the developer accepts the look.
