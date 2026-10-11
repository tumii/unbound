# Arm socket cup outside the pack on the light and medium

Area: arms/animation
Where: thruster_mount.hpp (`armSocketOutsideMm`), thruster_mount_test.cc (socket burial), arm roots in suit_geometry.hpp

The light's and medium's arm roots sit on the yoke's back face just above the pack top. The bottom of their socket cups lies 7.12 mm (light) and 12.45 mm (medium) outside the pack and about 32 mm outside the yoke; the test asserts burial on the heavy only and logs `[measured]` on the other two.
Options: re-search the roots with burial as a root constraint (a long search run, needs the developer's approval), change the socket geometry, or accept the gap.
Done when the cup bottom lies inside the drawn yoke or pack on every suit and the test asserts it, or the developer accepts the gap.
