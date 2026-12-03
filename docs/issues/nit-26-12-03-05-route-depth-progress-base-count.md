# Route search: the depth progress line overstates the base count

Area: maps
Where: `tools/route_search/route_search_main.cpp` (`on_start_done` lambda), `tools/route_search/route_io.hpp` (`parseRouteArgs` Doxygen)

The depth progress line prints "depth base <b>/<n>" with `<n>` = `--depth-bases`, not the number of distinct variant results the stage actually deepens. With fewer contributing results (for example `--seeds plain --spawn-grid even`) it prints "depth base 1/4" and no base 2-4 follows, which misleads a reader of stderr (P-MOV-40 relies on it). `StartProgress` carries no base count.

Same area: the `parseRouteArgs` grammar paragraph breaks after "then" into a short line holding only `"--route excludes --out"`.

Done when the line shows the actual base count (a count field on `StartProgress` or a depth-stage start callback) and the Doxygen paragraph reads as one.
