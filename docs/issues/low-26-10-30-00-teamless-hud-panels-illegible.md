# Teamless ego: HUD panels turn light and their text nearly vanishes

Area: render-hud
Where: `src/unbound/render/hud.cpp`, the element background colour from `paletteTeam(palette, team).team`

With `--ego-team 0` the HUD panels fill light beige and white labels and values (`500/500`, weapon names) nearly vanish (`tools/scene_viewer/scenes/vis_b_teamless.sh`). Done when every panel of a teamless ego reads at 720p.

Every free-for-all player now sees the score box (`team_bg=1`) in this light fill, with white numbers on it (`generated/sv/ffa-score-hud/ffa_720`).
