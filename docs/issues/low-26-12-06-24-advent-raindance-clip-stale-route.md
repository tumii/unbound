# Advent 02 raindance clip and route-search survey predate the flag line rule

Area: capture, tools
Where: `tools/capture/advent/02/` (`feature_raindance_t1.track`, its capture line and cut times in `README.md`), the route search access-fan flood (`tools/route_search/route_site.hpp`)

A flag touch now needs a clear line through the map, and `routes/raindance_t1.json` was re-searched (grab 23740 ms, capture 43220 ms). The advent 02 raindance capture, track, edit-list cut times and stills still follow the old route (capture from 23570 to 44090). The route search's access-fan survey still floods from the touch cylinder without the line rule, so it can offer grab spots the kernel now refuses. Doc nits nearby: `kinematics/flag.hpp` and `game/flag.hpp` call `live.body.position` the capsule centre (it is the feet); `flagHandleable`'s Doxygen calls itself the grab-or-return rule of `resolveFlagTouches`, which grabs flying flags through `flagTakeable`.
Done when the raindance clip is re-recorded on the new route, the survey applies `flagLineClear`, and the three Doxygen sentences are right.
