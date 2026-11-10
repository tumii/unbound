# Decide: a teammate killing the viewer reads green in the event log

Area: hud/ui
Where: `ui/event_log.hpp` `eventLogLineFor` (kill tone by the killer's team)

A kill line's tone follows the killer's team, so a teammate killing the viewer (friendly fire) shows green with a green skull, the same as the viewer's team scoring a kill. The scene viewer's staged `--match` log shows it on its second line ("bot_light — Sword → guy"). Decide whether a kill of the viewer or of a teammate by a teammate should read bad or neutral; then the rule and its tests change together.
