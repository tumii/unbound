# A protector turret's intercept tracer is drawn after the blast it causes

Area: render-effects, capture
Where: the protector turret drawing in `src/unbound/render/entity_effects.cpp` (`k_protector_turret`) and the live-round drawing it relies on; possibly the replay capture feed as in ISSUE 26-12-06-05

In the advent 05 scripted protector scene (`tools/capture/advent/05/gameplay.sh`, `gameplay_scripted_turret.track.ubd`), each intercepted disc's blast opens first, about 10 to 15 frames later the turret's yellow tracer shows only on the far side of the blast sphere, and the barrel-to-blast segment fills in about 20 frames after the blast opens (50 % capture; the same at 25 % from a different eye).
A correct picture shows the tracer leave the barrel and reach the disc in the frame the blast opens.
Done when a capture of that scene draws the tracer before or with the blast.
