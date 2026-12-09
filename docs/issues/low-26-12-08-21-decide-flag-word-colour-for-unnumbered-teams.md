# Decide: the flag word's colour for a team that is not numbered

Area: hud/ui
Where: `src/unbound/ui/session_derivations.cpp` `tintColorFor` (`SegmentTint::k_team`); `src/unbound/render/hud.cpp` `scoreFlagCarriedSegments`; `src/unbound/ui/event_log.hpp` `flagWordSegment`

The feed's team-tinted "flag" word resolves through `tintColorFor`: `paletteTeam(palette, team).effect` for every team id, so team 0 (and any id that is not numbered) reads MERC's colour.
The score bar's "has the flag" twin (`scoreFlagCarriedSegments`) draws white for a team that is not numbered.
Moving the flag-word rule into one leaf that ui and render both use (item (e) of issue 26-09-15-02) needs one answer for those teams.
Options: (1) white for a team that is not numbered in both (the score bar's rule; the feed's team-0 flag word turns white); (2) `paletteTeam(...).effect` in both (the feed's rule; the score bar's team-0 flag turns MERC red); (3) keep the two rules and leave the twin.
Recommendation: (2), so the flag word matches the flag's own team colour everywhere a team-0 flag exists.
