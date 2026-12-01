# Route search: stall end untested

Area: tools
Where: `tools/route_search/route_run.hpp` (`rollRoute`, the stall end and window), `tools/route_search/route_run_test.cc`

No test reaches `RouteEnd::k_stalled`: the stall window comparison, its start from tick `k_stall_window_ticks` and the final-zone exemption are unverified. The plan's case "a route whose target sits inside an enclosed obstacle the agent cannot leave ends `k_stalled` or `k_timeout`, never `k_captured`" was not written for lack of a fixture (an enclosed box on `flatFlagCourse`, or a `src/unbound/testing` closed-box helper). A wrong stall check silently reshapes every search.

Done when a test drives a route into an enclosure and pins the stall end and the final-zone exemption.
