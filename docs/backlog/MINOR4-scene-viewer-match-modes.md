# Scene viewer: stage mode-specific match HUD

Developer request from the shootout series (open point O3 in docs/reports/2026-11-08-shootout-series.md).

## Problem

The scene viewer's `--match` view never sets a game mode or a match phase, and `sceneScoreRows` carries no shootout line positions. So it cannot show a shootout scoreboard (LINE column), the intermission match strip with the next-round lines (`ui/shootout_line.hpp`), or any other HUD that depends on mode or phase (round banners, duel ladder, slice wars). Plans that change such HUD merge without pictures and without the art critic; their checks fall to playtest steps.

## Wanted

- Script grammar to set the mode and the phase (warmup, live, intermission) of the staged match.
- Line positions and team lines in the staged score rows, so the LINE column and `shootout_line_rows` render.
- Enough match state for the intermission strip and round banners to draw.

## Done when

A scene script can shoot the shootout scoreboard and the intermission strip at 1280x720 and 1920x1080 with long names, and the art critic can judge mode-specific HUD from it.
