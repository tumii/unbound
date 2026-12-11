# Decide: Should the spawn screen's team and Auto/Spectate buttons share one left edge?
Area: ui/funnel
Where: `src/unbound/ui/funnel_panels.hpp` (key cap and button columns, `key_x`, `key_w`, `button_x`); `src/unbound/app/shell_panels.hpp`

On the spawn screen's SELECT TEAM panel each button has a digit key box before it; the player sees the buttons' left edges step 8 px between the team rows and the Auto/Spectate row.
The key box is as tall as its button (`key_w = k_funnel_loadout_row_height_px`, `button_x = key_w + spacing`), so rows of different height put their buttons at different x. P-FUNNEL-22 shows it.
Options: (1) keep the step; (2) give every row the same key-box width so all buttons start at one x.
