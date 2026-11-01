# DEEP plate mail reads weakly: lost by 5 m, balls on the hips

Area: render-3d, suits
Where: `src/unbound/render/mail_pattern.hpp`, `src/unbound/render/shaders/entity.frag`, DEEP primary colour

(a) DEEP renders near-black, not the "dull grey" of `docs/background/deep.md`. The mail reads at 1.5 m but not at 5 m: side and back shots show solid black, at 7.5 m flat black, so "even plated texture under the chevrons at 5 m" is not met (`generated/sv/faction-skins/deep/medium_side_5000`).
(b) From the front at 1.5 m the hip patches read as stacked glossy balls with one highlight each, against "small, angular, cheap" plates. From the side and back the same mail reads as flat cells (`generated/sv/faction-skins/deep/medium_front_1500`).
(c) `s = fract(v - edge)` jumps at the integer row line because the column shifts half a cell there, so by hand arithmetic each plate gets a straight dark dash across about half its width, a third of the way down. The rounded edge's depth doubles what the V edge had. Not confirmed on screen.
(d) In the viewer a lone DEEP ego has white glow and teal thrusters, not the bot's orange and yellow; looks like the local player's palette.

(e) Plate mail keeps the old around coordinate, so it keeps a wrap line and irregular cells on sides and backs; the MERC and CORE skins moved to a baked per-vertex ring (`bakeSkinRing`).

Art critic and reviewer; (a), (b) high confidence, (c) medium, (d) medium.

Done when a DEEP suit shows grey plates at 5 m and the hip patches read as plates.
