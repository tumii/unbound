# Skatepark tower grids carry baked team RGB

Area: maps, render
Where: maps/ubd_skatepark_source/gen_skatepark.py (`TEAM_HUES`, `muted_team_grid`)

The flag-tower grids are a muted team colour that the generator bakes as fixed RGB per structure: a copy of the canonical effect colours of teams 1 and 2 (`world/team_palette.hpp` `canonicalTeamColors`). They do not follow the viewer's `color_scheme` or its own/enemy overrides: a player who mixes red into the enemy effect colour still sees the enemy tower in the canonical gold. `EachTowerGridIsTintedTowardItsTeam` asserts that each grid leans toward its own team's canonical effect colour.
Done when a structure's grid can name a team colour role that the renderer resolves per viewer (team-owned buildings), and the skatepark towers use it.
