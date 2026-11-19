# TA pack leftovers

Area: maps (classic import)
Where: `maps/ta_*_source/*.json`, `src/unbound/world/classic_maps_test.cc` (`TaSeatingTest`), `maps/tools/README.md` (seating rule)

- (a) `TaSeatingTest` checks box tops only; the Arx aqueduct arcs (channel floor 0.5 m above the highest ground) and wedge tops are checked by hand, not by a test.
- (b) `ta_arx_novena`: the flags moved 20.5 m across the flag axis onto the 35 m plateau, while the spawn rectangles kept their old span, so they sit off-centre across the axis (still inside the README's 300 m width).
- (c) Flag pedestals stay at yaw 0 while the base kit is yawed (Arx -4.27 degrees), so the pedestal sits askew to villa and pad.
- (d) `ta_drydock`: a small white triangle next to both pedestals, pointing a different way in each scene-viewer shot; not identified.

Done when (a) is tested, (b) the Arx spawns are recentred on the flag axis, and (c) and (d) are fixed or accepted.
