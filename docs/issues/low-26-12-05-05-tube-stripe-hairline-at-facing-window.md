# A tube stripe cut by the facing window narrows to a hairline

Area: render-3d, suits
Where: `src/unbound/render/tube_skin.hpp` `k_tube_stripe_facing_start`, `tubeStripeFacing` (mirrored in `shaders/entity.frag`)

The stripe weight is per fragment, and the facing window (sin 50° to sin 65°, about 15° of the tube's turn) is narrower than a stripe (30°). So a stripe straddling the window edge does not dim as a whole: its outer part fades out and a 1 px, 40 to 60 % teal line remains along its inner edge for the tube's whole length, stair-stepped into dashes, 5 to 14 px inside the outline (art critic, `generated/sv/backside-slivers/critic5/`: `mrb2z.png`, `m1080z.png`, `mrtz.png`, `mrtr.png`; at 5 m dotted dashes on the tube arms, `l5a.png`, `m5a.png`; on the heavy's 6 px manifolds the stripe sits in the pixel next to the outline, `h5a.png`).
Related taste notes from the same run: in 3/4 and back views most tubes show no stripe at all (the accepted gaps, `ljq.png`, `mjq.png`, `armu.png`), and the straight back bars light only part of their length.
Candidate directions: weight a stripe by the facing at its centre line rather than per fragment, or a fourth stripe (`k_tube_skin_stripe_count` 4; confirm coverage with the COVER loop of `generated/probe/backside-leftovers-slivers-4/` first).
Done when a stripe leaving the facing band keeps its width and fades evenly, or the developer accepts the hairline at P-REN-142.
