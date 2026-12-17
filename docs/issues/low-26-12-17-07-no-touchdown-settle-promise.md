# No promise bounds how far the legs are down at touchdown

Area: animation
Where: `src/unbound/render/landing_approach.hpp` (`landingApproach`), `src/unbound/animation/body_motion_drive.hpp` (`resolveBodyMotion`)

`near_surface` starts the approach to the landing pose from a 1.5 m / 0.4 s straight-line forecast, and the drawn feet follow at the 120 ms smoothing; an accelerating fall reaches the ground sooner than forecast, so nothing bounds the residual at contact. With a held forward key the swing-to-tuck path is longer and 75-85 mm (about 5 degrees of leg) remains at touchdown. `leg_swing_smoke_test` therefore checks only the approach rate. Done when the header promises a touchdown outcome (e.g. a share of the approach distance, or a minimum approach time) and the smoke test asserts it, or the residual is accepted in the header.
