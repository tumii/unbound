# Map editor JS has no tests or verification

Area: tools
Where: maps/tools/editor/editor.js; serve/config_server.cpp / editor JS; map editor frustum/sphere inspector JS; `step()` push-out

Add a check for the browser map editor JavaScript (run under node or a browser harness); done when each item below is covered.

- [ ] (a) The browser editor has no model test for the `ground_relative` round trip (no JS harness available). Add a test once a harness exists.
- [ ] (b) The editor JavaScript for the zone kind select and span fields was only reviewed by reading (no `node` available in the sandbox). Run it in a browser or under node and confirm it works.
- [ ] (d) The feature and capsule editing (model, geometry, views, editor) was only reviewed by reading; run it (P-MAP-91).
- [ ] (c) The editor JavaScript (frustum/sphere inspector) is unchecked, and there is no pure test of the `step()` push-out overshoot relation. Done when both have a check or test.

Decided (plan-sized): the editor checks run on QuickJS, the engine of `//tools/js_check`; its syntax is already checked by `//maps/tools:editor_scripts_test`.
