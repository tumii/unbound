# main.cpp reports any loadMap failure as map not found

Area: replay
Where: app/main.cpp loadMap

`main.cpp` reports any `loadMap` failure as "map '<stem>' not found"; the acceptance-2 error paths are untested (main.cpp has no header). Also an unrecognised `k_session_info` map name no longer reloads the map in replay mode (confirm).
