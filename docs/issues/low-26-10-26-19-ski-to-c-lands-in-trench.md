# Leg C: skiing from the bowl's north slope never reaches C; the run ends in the trench

Area: tutorial/map
Where: `maps/tutorial_source/gen_tutorial.py` (bowl, trench at y -3..3, pillar C at (40, -70)); `src/unbound/tutorial/map_test.cc` (leg C has no ski test)

The legs plan's "ski to C" search (light suit, settled at (40, 50) facing south, forward + ski every tick, jump on the first tick y < 3 m + lead, jet from the first tick y < -jet_start, lead {4, 8, 12} m x jet_start {20, 30, 40, 50} m, 1500 ticks) never lands on C: all 12 runs reach ~22 m/s at the trench, the jump barely cancels the downslope speed, the body hits the trench's far wall at y ~ -2.7 and ends grounded on the floor at (40, -2.7, -49), 67 m from C. Starting the jet before the trench clears it but overshoots C. The bowl floor (z ~0) lies below the trench void's top (1.383 m), and issue 26-10-26-17 (d) (void walls push a body near the edge into the trench) may be part of the cause. `k_leg_c` completes on any arrival in C's zone, so the leg is probably still completable another way (a disc jump from B), but the lesson its message gives ("ski, save your jet") is unproven. The test was not committed because it is red.

Done when the developer has decided the bowl/trench geometry or the lesson, and a committed map test shows a light suit skiing from the north slope across the trench onto C.
