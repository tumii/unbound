# Thruster trunks flip in one step

Area: render-3d, suits
Where: `src/unbound/render/entity_effects.hpp` `thrusterPodPoses`, `src/unbound/render/entity_effects.cpp` `darkPodAxis`

`thrusterPodPoses` holds no state, so a pod's drawn axis follows its demand at once. On a thrust reversal every trunk and flame goes from the jet-up pose to the jet-down pose inside one 20 ms shot interval (shots in `generated/sv/thruster-tentacles/r2/jump/core/`), which short stalks hid and long bowed trunks show. A dark pod under a lit demand also jumps when its exhaust crosses a forbidden cone, or `exhaust dot chord` crosses zero, or the nearest allowed jet changes (read from the code, not observed). P-REN-53 calls a trunk snapping between poses wrong.

Done when trunks swing through a change over a few frames while flames may switch at once, or the snap is accepted after P-REN-53. Easing needs per-agent pose state, as `body_motion_drive` has.
