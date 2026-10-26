# Decide: how leg B (pillar A to B) becomes a disc-only crossing

Area: tutorial/map
Where: `maps/tutorial_next_source/gen_tutorial.py` `LEG_B_GAP` (103 m); `src/unbound/tutorial/next_map_test.cc` leg B cases

Leg B is meant to be crossable by a light suit only with a disc jump. With the jet held, a light suit's energy recharges and the flight pulses on, so without a disc it comes down at the 36 m cap height anywhere from about 103 m to about 221 m from A (release after 460..1000+ ticks), while its best disc flight reaches 214.6 m (medium 125.9 m, heavy 100.0 m). No gap fits on the map (beyond 221 m pillar A would sit past the east edge at x = 270). Today the gap stays at 103 m and the tests prove only that the jet-held jump-jet plan misses B and that a disc jump reaches it; a timed jet release crosses without the disc. At 103 m a medium disc jump crosses and a heavy disc jump falls short.

Options named so far: a jet-energy rule over the gap, a ceiling or wind over it, or making leg B a timing lesson instead of a distance one.

Done when the developer has chosen the design, the map and the leg B tests follow it, and a no-disc release sweep is part of the leg B test.
