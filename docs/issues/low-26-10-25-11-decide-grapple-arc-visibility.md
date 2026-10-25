# Decide: should the grapple hook's ballistic arc be visible?

Area: weapons/grapple, render
Where: src/unbound/physics/grapple.hpp `stepHookFlight`; the grapple aim help (src/unbound/preview/grapple_aim.hpp)

The hook falls under gravity, but at the row's launch speed the drop over 40 m is about 1.2 m, so its track reads as a straight line at 720p (`generated/sv/grapple-rope/critic/retract_side`). The aim help shows where it lands, not the arc. Decide whether the arc is only felt (and say so) or must be readable (a slower hook, or the aim help drawing the predicted flight).
