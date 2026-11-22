# Fitted round tops: box corners poke out past the circle

Area: maps (classic import)
Where: `maps/tools/interior_fit.py` (`_extract_round` and the fit of the body under an extracted frustum)

Where an extracted frustum caps a body fitted as boxes, the circle sits slightly off the boxes and their corners poke out past the arc as small triangular slivers, so the round edge reads as a jagged crack. Seen on `t1_raindance`'s round building, front arc, identical on both copies (visible in a crop at 720p).

Done when the round edge reads as one clean circle, the body flush under the round top or fully inside it (P-MAP-80 step 4).
