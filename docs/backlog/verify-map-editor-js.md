# Verify the map editor JavaScript

Draft from the bookkeeping audit (docs/reports/2026-10-21-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-09-13-12](../issues/low-26-09-13-12-map-editor-js-unverified.md)
- [26-09-12-02](../issues/low-26-09-12-02-map-editor-js-cleanups.md)
- [26-09-15-13](../issues/low-26-09-15-13-editor-new-map-no-genrule.md)

Also: PLAYTEST P-MAP-06, -07, -08, -09, -10, -11, -14, -16, -19, P-WIN-04 (several say the editor JS was never run in the sandbox).

## Goal

The editor's open/edit/save/bake round trip is exercised by something other than a human once.

## Decide first

Add a headless-browser test under Bazel (a new third-party dependency), or keep it manual and run the ten steps once as one session.
