# ta_stonehenge: both bases hang off the slope

Area: maps (classic import, TA)
`maps/tools/ta_to_source.py` on the Tribes: Ascend level Stonehenge2 (stem `ta_stonehenge`): each base's lower block, a slab about 20 to 25 m tall, runs down off the crest into the valley with a clean bottom edge and nothing under it, so the base reads as a box hanging over the valley instead of a base built into the hill. Both bases (the level is mirrored).
The converted level has only 2 rock features against 1245 structures, so the rock or cliff that carried the block in TA was probably dropped (see ISSUE 26-12-15-06, a rock resting on a rock can vanish).
Also seen: the henge stones are thin poles, several leaning, with no lintels; the original is a night map with a large moon, the planned sky gradient is grey daylight.

The level converts (exit 0, flags reachable) but is not in the TA classic pack until this is fixed. Reproduce: the conversion loop in `maps/tools/README.md` with Stonehenge2, then the scene viewer at the team-1 base (baked flag at about (-1.6, -305.1, 92) m, world frame).

Correct: each base's foot buried in, or seated on, rock or terrain along its whole length.
