# A marked enemy shows only the knowledge tag a remembered enemy also gets

Area: render-3d, hud
Where: `src/unbound/visibility/knowledge.hpp` `laserTrackedAgents`; the knowledge tag in `src/unbound/render/hud.cpp`

An enemy a marker turret or a laser rests on is drawn through walls with the same tag (name, health bar, bracket) as an enemy the viewer merely remembers seeing, so nothing on screen says the marker is the reason (video 09 `c3a_pov`, raw 2200 to the end, art critic).
Done when a laser-tracked enemy carries a cue of its own (outline, silhouette or a distinct bracket) that reads through walls, in competitive mode and under a colour override, judged on a recapture of `c3a_pov`.
