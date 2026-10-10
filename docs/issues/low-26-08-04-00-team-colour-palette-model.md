# Make team/deployable/marker colours viewer-aware and configurable

Area: render-3d
Where: render/visuals.hpp:teamColor, teamTinted; deployableColor; markerTeamColor

teamColor, deployableColor and markerTeamColor form one palette model. Done when the model is decided and each item below is addressed.

- [ ] (a) [render/visuals.hpp:teamColor, teamTinted] Feature request (not wanted now, but the code must not paint itself into a corner): players pick their own team colours, or take canonical colours that vary per map or game mode. `teamColor(team_id)` in `render/visuals.hpp` is the single palette used by capsules and nameplates (both backends), chat overlay, scoreboard and spawn zones; swapping its body for a lookup into a configurable palette touches that function and the palette source. It is `constexpr` but no call site needs compile-time evaluation. The real work is the model: today's palette is absolute (team 1 is red for everybody); own/enemy is viewer-relative (the same agent green to a teammate, red to an opponent), which requires threading the viewer's team through every `teamTinted` call site (the chat overlay already does; copy that pattern). Decide the model first: a per-player palette on top of the absolute model is cheap, viewer-relative is invasive. Per-map/per-mode colours argue for the palette being data the server announces, like `team_count`.
- [ ] (b) [deployableColor] Deployables carry no team/faction colour: `deployableColor` is a grey-to-red hit-point ramp, so an enemy turret is the same blue-grey as a friendly suit at range and a damaged FRIENDLY turret turns red (the 'red = enemy' override colour).
- [ ] (c) [markerTeamColor] Beams and tubes use the turret's absolute team colour (`markerTeamColor`), not the viewer's friend-or-foe colour; for the colour-override / competitive-mode work.
