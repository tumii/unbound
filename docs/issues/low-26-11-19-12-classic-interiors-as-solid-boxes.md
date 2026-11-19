# Classic interiors as solid boxes play differently from the originals

Area: maps (classic import)
Where: `maps/tools/classic_placement.py` (`interior_box`), `maps/tools/t1_to_source.py`, `maps/tools/t2_to_source.py`; maps `t1_dangerous_crossing`, `t1_stonehenge`, `t1_raindance`

Every classic interior becomes one solid box of its `.dig`/`.dif` bounds, which changes play where the original was open or thin:
- (a) `t1_dangerous_crossing` (and `dangerous_crossing_t1`): the four `flatbrdgcap` end caps are 11 x 16 m boxes whose tops stand about 7 m above the deck (106.3 vs 99.4 m), so the long flat bridge has a wall at each end of both spans; the two spans also differ by 0.6 m in height.
- (b) `t1_stonehenge`: the central `tank18` is a solid 122 x 40 x 98 m block (top 194 m, about 90 m above the ground around it), with two 36 x 40 x 70 m `tank7` boxes beside it; together they cut the base-to-base sight line.
- (c) `t1_raindance`: `expbridge` is a solid 16 x 128 x 22.5 m slab, walkable top 63.5 m, 22 m above the interior's mission z.
- (d) `t1_scarabrae`: a 1.9 x 2 x 0.04 m sliver box left under each flag pedestal by flag clearance (hidden by the pedestal).

Done when bridges, caps and open interiors get boxes that keep the original walkable surfaces (a deck rule like T2's `bridge_deck_bounds`, caps no higher than the deck, open frames as several boxes), and flag clearance drops slivers below a minimum height.
- (e) `t2_scarabrae`: the solid team-1 base box cuts up to 8.2 m into a hilltop at one corner; the original base floats clear (follows from the 9 m / -1152 m terrain origin).
