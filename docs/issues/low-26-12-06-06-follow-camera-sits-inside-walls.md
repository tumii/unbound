# The spectator follow camera and the replay's default camera lose a bot inside a base

Area: ui-spectator, capture
Where: `src/unbound/ui/spectator_camera.hpp` the spectator's own follow camera (`k_follow`, not clipped against the map; free fly is, via `clippedFlyMove`; capture-track eyes are, via `clippedTrackEye`); the replay's default third-person camera

In the advent video 2 route captures the replay's default camera loses the bot for about 0.6 s inside the dangerous crossing flag base (route replay `dangerous_crossing_t2`, recording 63840 to 64440 ms): first full-white frames as the eye passes through the carried flag's glowing panel, then the grey inside corner of the base walls with no bot. A probe found the boom eye itself clear with a clear line to the bot there, so the loss is the boom's aim and length, not only geometry.
Done when the default replay camera and the spectator's follow camera keep the followed bot in view and their eye out of solid geometry.
- Capture tracks too: a follow eye placed on the closed side of a pillar's stopper ring (ubd_tutorial pillars A, C and D) is pushed out of the geometry and ends pressed against it, hiding the subject (video 08 design-note clips; fixed there by moving the eyes to the rings' open side).
