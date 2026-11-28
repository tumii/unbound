# Bullet tracers saturate, so the heavy bullet's darker colour does not show in flight

Area: render
Where: `src/unbound/render/entity_visual_tuning.hpp` (cone tracer, `tracerHeadAlphaForProjectile`), the tracer shading that brightens the body colour

The revolver's heavy bullet is coloured `{204, 184, 41}`, 20 % darker than the light bullet's `{255, 230, 51}`, so a player can tell a revolver round from pistol and chaingun fire. In the scene viewer (light suit, side camera, 1280x720) the two tracers cannot be told apart:
- [ ] (a) At 10 ms after the shot both tracers are blown out to the same pale yellow, about (255, 255, 80), along their whole length; at 30 ms the revolver's core is (223, 204, 67) against the pistol's (233, 213, 69), about 4 % darker. The tracer's brightening saturates and eats the 20 % step. A fix shows the revolver tracer visibly darker and more ochre than the pistol's in the same frame.
- [ ] (b) Lightness alone is a weak cue: at range, against bright sky or snow, in competitive flat colours or with a player's enemy-projectile override it disappears. Whether the two rounds should also differ in hue or shape is a design choice for the developer.
Done when a side-by-side frame shows the two rounds apart at 720p, or the developer accepts the lightness-only difference.
