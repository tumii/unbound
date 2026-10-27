# Tutorial course geometry leftovers: docstrings, weak tests, taste

Area: tutorial, maps
Where: `maps/tutorial_source/gen_tutorial.py` (`clock_deg`, `pillars`, `top_radius`, layer styles, `rubber_pads`), `maps/tutorial_source/gen_tutorial_test.py`, `src/unbound/tutorial/map_test.cc`

Done when each item is fixed or decided.

- [ ] (a) `clock_deg()`, `pillars()` and `top_radius()` have no docstrings; the meaning of a stopper's from/to clock (clockwise sweep of `STOPPER_SWEEP_DEG` from `from_clock`) lives only in a closed plan.
- [ ] (b) The layer 0 and 1 `fill_color`/`grid_color` style has no test.
- [ ] (c) `ThreeFlyingWallsAlternateAboutTheirMidline` checks the walls against their own mean x, which almost any zigzag satisfies; and the style test drops `tunnel_floor()[0]` by position (the sill), which breaks silently if the order changes.
- [ ] (d) Three docstring lines in `gen_tutorial.py` (`tunnel_floor`, `structures`, `spawn_zones`) are over 100 characters, unlike the rest of the file.
- [ ] (e) Taste (art critic): the pads' saturated blue sits close to the core faction's dark blue and may read as a team marker; from D's top the near small orb looks as large as the large orb; the tunnel ceiling grid is coarser than the walls' and dense grid lines merge near the vanishing point in the tunnel and crater.
