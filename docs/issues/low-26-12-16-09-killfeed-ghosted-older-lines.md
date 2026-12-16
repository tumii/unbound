# Kill feed: older entries drawn twice with an offset in captures

Area: presentation (HUD)
Where: `src/unbound/ui/event_log.hpp` (kill feed lines), as drawn by the `killfeed` HUD set in `--capture`

In advent 15 stills s6_tp 2402200, s6_replay 2401800 and m3 284990 older kill-feed entries (e.g. "imot blew themselves up") appear doubled with a small offset, so the text looks ghosted at 1080p. Done when a capture frame with several kill-feed lines shows each line once.
