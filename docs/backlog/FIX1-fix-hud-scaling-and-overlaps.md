# Fix HUD scaling and overlaps

Draft from the bookkeeping audit (docs/reports/2026-10-21-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-09-05-01](../issues/low-26-09-05-01-ui-resolution-scaling.md)
- [26-09-05-03](../issues/low-26-09-05-03-ui-art-audit-items.md)
- [26-09-20-05](../issues/low-26-09-20-05-hud-art-overlaps-and-contrast.md)
- [26-10-17-17](../issues/low-26-10-17-17-hud-overlaps-from-shell-shots.md)
- [26-10-12-05](../issues/low-26-10-12-05-hud-fit-narrow-screens.md)
- [26-09-26-00](../issues/low-26-09-26-00-narrow-bar-name-value-overlap.md)
- [26-09-12-01](../issues/low-26-09-12-01-viewmodel-vs-hud-overlap.md)
- [26-09-15-11](../issues/low-26-09-15-11-hud-ui-layering-duplicates.md)
- [26-09-15-01](../issues/low-26-09-15-01-eventlog-layout-and-polish.md)
- [26-09-13-03](../issues/low-26-09-13-03-prompt-covers-map-zones.md)

Also: PLAYTEST P-CFG-10, P-CFG-11, P-HUD-05, P-HUD-08, P-REP-06, P-REP-08.

## Goal

One HUD/ImGui/menu scale, no overlaps at every resolution the setup accepts.

## Decide first

The scale model (everything scales with render height from one reference size?) and the smallest accepted window (setup accepts 640 wide; the no-overlap promise starts at 1280x720).
