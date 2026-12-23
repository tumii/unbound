# A rope that bends at a sloped wide pipe's rim first snaps when it swings onto the shell

Area: physics
Where: `src/unbound/physics/grapple_step.cpp`, step 3 of `updateRopePivots` (the new shell contact) and `shellWithRims`

On a sloped arc whose sweep end is not horizontal, a rope that bends at the rim first and then swings onto the shell can snap, almost only when the owner's end moves. Of 8,464 ropes on 270-degree pipes 488 snap at slope 0.092 and about 920 at 0.152; on level ones 85, all before a bend exists.
Step 3 stores the new shell contact on the stand-in cylinder, about 13 mm off the pipe's end line. On the next tick the rim no longer holds from there. Putting that contact on the end line too, as step 2 does, is the likely fix; not tried.
Same area:
- the shell's and the rim's contact coincide at the sweep's end, so the joint sticks instead of sliding along the rim; when the rim goes, the rope shortens by 1.0 m in one tick (`ubd_tutorial`, rope 14915; `ta_arx_novena`, rope 8361, looks the same, not traced);
- the rim takes the rope's one edge pivot, so a rope that reaches a box edge next snaps (`ubd_tutorial`, rope 17770).
Drivers: `probes/rope-pivots-coder` (`rimfirst.cc`, `trial.cc` with `TETHER=1`).
Done when a rope swings from the rim onto the shell of a 270-degree pipe of slope 0.152 without a snap, as a test, or the developer accepts it.
