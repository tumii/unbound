# RouteTraceRow does not say which point x/y/z are

Area: tools
Where: `tools/route_search/route_run.hpp` (`RouteTraceRow`)

The row's `x_mm`, `y_mm`, `z_mm` are called "the sample" without saying which point they are. The code writes `body.position`, which `AgentBody` documents as the feet; a reader of the header cannot know that.

Done when the header says the position is the feet.
