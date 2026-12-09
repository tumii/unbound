# Match HUD: long names and banners overlap or truncate

Area: render-hud
Where: `src/unbound/render/hud_common.cpp` `drawMatchBanner`, `drawMatchStrip`; the `banner` and `match_strip` HUD elements; the score element's carried-flag label; the spawn screen's compact board; `render/visuals.hpp` banner colours

Shown by the scene viewer's match shots with 32-byte names (the wire maximum), `generated/sv/scene-viewer-match-modes/`. Done when each item is fixed or decided.

- [ ] (a) At 1920x1080 the round banner (the `banner` element, a fixed offset below the top anchor in the default layout) prints on top of the announcement lines, which do not scale the same way: "OPPONENT DOWN", "MATCH LOST", "ROUND WON" over "the flag was taken by ..." (`extra/banner_opponent_down_1080`, `banner_match_lost_1080`, `b_r1/1080`). At 720p they stack with no gap.
- [ ] (b) The carried-flag label is right-aligned inside the score box, so "<32-byte name> has the flag" runs across the centred score and hides it (`extra/ctf_flags`).
- [ ] (c) The spawn screen's compact board cuts names mid-glyph at about 18 characters, so names with a shared prefix read the same; the column does not widen at 1080p (`c/720`, `c/1080`).
- [ ] (d) The shootout intermission strip's rows (team, then three 32-byte names joined by " > ", about 108 characters) are about 790 px wide at 720p and run under the kill feed (`b2/720/10.png`).
- [ ] (e) Decide: banner colours are fixed semantic constants (`k_banner_good/bad/alert/neutral_color`: won green, lost red, draw / up next / overtime yellow), not team colours and not overridable; the alert yellow is close to DEEP's yellow, and lost red would clash with a player's "enemies red" override.
