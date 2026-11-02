# Faction colours look wrong in the scene viewer

Area: tools, render-3d
Where: `tools/scene_viewer/scene_script.hpp` `ego_team`, `src/unbound/world/team_palette.hpp`, `src/unbound/render/faction_style.hpp`

In viewer shots with `--ego-team 0|1|2` DEEP renders near black instead of dull grey, and all three factions use a teal secondary, with no yellow or orange on DEEP and no crimson or coral on MERC. Dark suits are hard to judge: the art critic worked on brightness-lifted crops (`generated/sv/pack-ridge-shape/deep/medium/bare/back/100.png`). Not established whether the scene setup or the palette is the cause, or whether the game shows the same.

Done when viewer shots match the game's colours, or the palette is corrected against `docs/background/`.
