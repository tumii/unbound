# Decide: Is the automatic UI scale right for a competitive HUD at 1080p, 1440p and 4K?
Area: render/ui
Where: `src/unbound/render/ui_scale.hpp` `uiViewport`, `k_ui_scale_percent_neutral`; graphics key `ui_scale_percent` (`configs/default.graphics.cfg`)

A player on a 1080p, 1440p or 4K screen sees the HUD, menus and panels larger than at 1280x720, and a competitive player may find them taking too much of the view, or at 4K too small to read at arm's length.
The game scales the UI by the square root of the screen's ratio to 1280x720, in 0.25 steps: 1280x720 at 1, 1920x1080 at 1.25, 2560x1440 at 1.5, 3840x2160 at 1.75 (`uiViewport`, asserted by `UiViewportTest.SixteenNineSizesFollowTheSquareRootCurveAtNeutral`); the player can change it with `ui_scale_percent` (default 100) and a restart. P-CFG-11 and P-HUD-27 show the sizes.
Options: (1) keep the square-root curve and the default 100 %; (2) keep the curve but ship a different default percent (for example 125 % at 4K); (3) change the curve (for example linear in the ratio, or a lower cap).
