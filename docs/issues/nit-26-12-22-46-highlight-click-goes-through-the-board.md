# During a highlight, a click on the scoreboard picks what lies behind it

Area: shell
Where: `src/unbound/shell/routing.cpp` (`SpectatorClick`, `HudPress`)

While a highlight plays over a living body, the Tab scoreboard takes no mouse input (the click fires). A left click with Tab held in the 3D view then also reaches the spectator controls and can pick a player or a HUD row hidden behind the board. By reading.
Done when a click over the shown board does not pick.
