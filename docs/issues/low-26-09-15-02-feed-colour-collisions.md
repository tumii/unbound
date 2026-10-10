# Fix event-feed and flag-word colour collisions

Area: hud/ui
Where: ui/event_log.hpp, k_banner_bad_color, k_banner_good_color; event feed, world/projectile_palette.hpp; event feed flag tint, k_banner_bad_color, k_banner_good_color; ui::flagWordSegment; announce band; event log; render/hud.cpp; ui::flagWordSegment

One unit of work: fix event-feed and flag-word colour collisions. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Decide: player colour equal to the line tone colour hides the name**: A name whose player colour equals the line's tone colour (team-1 red ~ `k_banner_bad_color`, lime ~ `k_banner_good_color`) no longer reads as a name, so "names in their own colours even when the line is green/red" does not hold for red-on-red. Options: non-name words at lower saturation, or the tone moved out of the body text into a gutter mark.
- [ ] (b) **Decide: weapon tint collides with player-name colours in the event feed**: The weapon tint collides with player-name colours: victim 'bot_medium' (63,140,255) and 'disc' (51,102,255) are one colour at 12 px where the weapon word used to be white; every team hue has a near-twin in `world/projectile_palette.hpp` (team 2 blue/disc, team 3 gold/chaingun, team 4 green/mortar, team 1 red/test_ball and bolt_ex).
- [ ] (c) **Decide: team-tinted 'flag' word invisible against same-hued banner tones**: The team-tinted 'flag' is invisible inside a same-hued tone: team 1 (0.95,0.30,0.25) vs `k_banner_bad_color` (0.95,0.35,0.30), team 4 (0.35,0.85,0.45) vs `k_banner_good_color` (0.35,0.95,0.35). Since 'your/enemy' is gone the tint is the only carrier of whose flag it was, and for two of four teams it carries nothing: needs palette work or a different carrier.
- [ ] (d) **Flag word tinted like its line vanishes**: A flag word tinted in the same colour as its line vanishes (a red-team player's own flag in a red "bad" line; announce band and event log). Ownership is carried by colour only. Give the flag word a distinct treatment; relates to colour-override and competitive-mode work.
- [ ] (e) **Score bar uses a private twin of ui::flagWordSegment**: The score bar's "has the flag" uses a private twin of `ui::flagWordSegment` because render may not depend on ui. Move the shared function to a leaf both can use.
