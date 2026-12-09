# Locked funnel panels and the compact board pass presses to the map

Area: app, shell, spawn funnel
Where: `src/unbound/app/shell_panels.cpp` (`ImGuiWindowFlags_NoInputs` on a locked panel), `render::drawScoreboardIn`, `src/unbound/shell/routing.cpp` `map_takes_press`

A NoInputs window does not raise `WantCaptureMouse`, so `map_takes_press` is true over it. In a tutorial SELECT TEAM is locked while the map is active, so a left press on it becomes a `MapPress`, and a right press on a locked panel or the board starts a map pan. `routing.hpp` promises a press on a panel over the map starts no pan and no pick. Small impact: the map fit reserves the column's width, so a real pick needs a zoomed or panned map. Medium confidence, from reading the code.

Done when no press on the column reaches the map.

Decided: `map_takes_press` also checks the compact scoreboard's column rect, so a press inside it never reaches the map.
