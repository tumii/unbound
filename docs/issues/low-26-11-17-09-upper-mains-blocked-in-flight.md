# Upper mains dark straight down above 12.5 degrees of flight lean

Severity: low
Area: render/animation

On the medium and the heavy, the two upper mains (`k_main_upper`) cannot fire straight down once the forward flight lean passes 12.5 degrees: the flight tuck clearance tables (`buildThrusterClearance(suit, step, length)`) test against the rest pack body (`packBodyOutsideMm`), whose lower-main cowl lies in the forward-tilted flame's path; no tuck step frees them. The developer accepted this for now.
The cause is inferred from the code and contracts (the 12.5-degree limit is tested, the cowl as the blocker is not measured).

Fix direction: carve the pack for cells that become clear at some tuck step (a pack-shape and mesh change in `pack_shell`, judged by pictures), or reshape the lower-main cowl. Then `k_flight_tuck_gain`'s Doxygen and the 12.5-degree exception in `FlightTuckFiringTest` and the flight tuck smoke go.
