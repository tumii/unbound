# The route search survey and three flag Doxygen sentences predate the flag line rule

Area: tools, docs
Where: the route search access-fan flood (`tools/route_search/route_site.hpp`); `kinematics/flag.hpp`, `game/flag.hpp`

A flag touch now needs a clear line through the map. The route search's access-fan survey still floods from the touch cylinder without the line rule, so it can offer grab spots the kernel refuses. Doc nits nearby: `kinematics/flag.hpp` and `game/flag.hpp` call `live.body.position` the capsule centre (it is the feet); `flagHandleable`'s Doxygen calls itself the grab-or-return rule of `resolveFlagTouches`, which grabs flying flags through `flagTakeable`.
Done when the survey applies `flagLineClear` and the three Doxygen sentences are right.
