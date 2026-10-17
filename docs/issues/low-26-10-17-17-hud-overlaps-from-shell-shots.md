# HUD and menu overlaps seen in the scene viewer

Area: render / HUD art
Where: src/unbound/shell/frame_assembly.hpp (assembly of these overlays); render/hud.cpp; scene_viewer scenes under generated/sv

Found by the art critic on scene-viewer shots (identical before and after the shell moved the assembly, so all predate it):
- [ ] (a) With `--menu map-select`, the `ms` / `fps` readouts are drawn over the Loadout panel's title bar and first line (text over text).
- [ ] (b) At 1920x1080 the see-through HUD panels let the arena grid cross the score box timer ("4:20") and kill-feed rows.
- [ ] (c) Spectator HUD: the followed suit's Health/Shield/Energy bars sit across the spectated suit's back at 720p and 1080p.
- [ ] (d) `--menu map-select` shows the team step ("CHOOSE YOUR TEAM", heading twice) and no map list; either the viewer's screen is the wrong step or the map choice never shows.
- [ ] (e) Spectated heavy suit in third person: thin pink rods splay from the lower right through the backpack blocks (auxiliary arms or a rigging error; low confidence), and a white tick ladder floats at the end of the cyan beam.
