# Event log: two 32-byte names cut the killer, not only the bonus

Area: hud/ui
Where: `render/hud.cpp` `drawEventLogElement` (left-edge clip of right-aligned lines); `ui/event_log.hpp` `eventLogLineFor`

With two 32-byte names and a weapon tag a kill line is wider than the shipped 396 px log, so the left-edge clip removes the bonus and then the killer's name ("— Disc Launcher S → Core_Player_With_A_Long_Name_002" at 1280x720), and a bonus can be cut mid-character (") Core_..."). The intent is that only bonus text is lost. Seen in `generated/sv/eventlog-lines/long_720/0.png` (scene `tools/scene_viewer/scenes/match_b_shootout_strip.sh`).
Done when every kill line keeps killer, tag and victim at maximum name length (e.g. names shortened with an ellipsis) and a bonus is dropped whole, not cut.
