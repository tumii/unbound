# main.cpp map-load error paths untested; replay map reload unconfirmed

Area: replay
Where: app/main.cpp loadMap

- [ ] The acceptance-2 map-load error paths are untested: main.cpp has no header, so a test needs the load-error formatting pulled into a testable shell function.
- [ ] An unrecognised `k_session_info` map name no longer reloads the map in replay mode. Confirm this is intended (a replay plays its own header's map) or restore the reload.
