# Skatepark tower grids carry baked team RGB

Area: maps, render
Where: maps/skatepark_source/gen_skatepark.py (`TEAM_HUES`, `muted_team_grid`)

The flag-tower grids are a muted team colour that the generator bakes as fixed RGB per structure (a copy of `world/team_palette.hpp` `teamHue`). They do not follow a player's team or enemy colour override (docs/backlog/add-advanced-customizable-color-handling.md): a team-1 player who paints enemies red still sees their own tower red. `EachTowerGridIsTintedTowardItsTeam` pins the literal red and blue rather than `teamHue`.
Done when a structure's grid can name a team colour role that the renderer resolves per viewer, and the skatepark towers use it.
