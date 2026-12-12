# Map editor JS has no tests or verification

Area: tools
Where: maps/tools/editor/editor.js; serve/config_server.cpp / editor JS; map editor frustum/sphere inspector JS; `step()` push-out

Add a check for the browser map editor JavaScript; done when each item below is covered.

- [ ] (a) The editor's DOM is unchecked: the zone kind select and z-span fields, the frustum/sphere inspector, and feature and capsule editing (P-MAP-91) have only been run by hand. Needs the headless-browser half of PA-5.
- [ ] (b) No pure test of the `step()` push-out overshoot relation.

Decided (plan-sized): the editor's pure scripts (model, geometry) run under QuickJS in the suite (`//maps/tools:editor_roundtrip_test` and the editor logic tests); DOM checks wait for the headless browser.
