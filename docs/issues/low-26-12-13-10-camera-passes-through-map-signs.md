# Cameras pass through map letter signs

Area: render-3d, capture
Where: `src/unbound/render/sign_mesh.hpp` (sign glyph mesh); first-person and track cameras

In the video 08 point-4 capture (`c4_pov` on ubd_tutorial) the first-person eye of a light dropping from 49 m onto the roof at (148188, -9984) passes through the roof's "E" sign, which hangs over (148.5 m, -11 m) at z 39–45 m: from raw about 5100 to 5470 a huge skewed white glyph sweeps the frame (art critic). The capture now ends before the sign. Nothing stops a camera, or a player's first-person view, from entering a sign.
Done when a first-person or track camera at a sign does not fill the frame with the sign's inside (the sign fades, or the eye is kept out), judged on the `s4` scene extended to rec 7000.
