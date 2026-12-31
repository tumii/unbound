# Kill feed: the `killfeed` HUD set cuts off the left end of long lines at 1920x1080

Area: presentation (HUD)
Where: `src/unbound/ui/event_log.hpp` (line width), and the `killfeed` HUD set's element placement

In advent 15 stills s4_grab 598430 ("air 26 m)") and s5_replay 2875900 ("dair 21 m)") the line's start is off the left edge; the `ego` set shows the same line whole. The default set cuts long lines the same way at 1920x1080: two 32-byte names in `tools/scene_viewer/scenes/match_e_large_scoreboard.sh` lose the start of the killer's name. Done when that line and the longest kill-feed line of those scenes is fully visible in the `killfeed` set at 1920x1080.
