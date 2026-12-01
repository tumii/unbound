# DEEP: the tube-root socket's rounded top corners tear the scale skin

Area: render-3d, suits
Where: `src/unbound/render/spine_foot.hpp` `tubeRootSockets` (16 mm rounding) under the DEEP ridge slot's skin mapping in `src/unbound/render/suit_mesh.cpp`

On DEEP medium and heavy the highlight band along the socket's rounded top edge breaks into ragged, torn-looking patches at the upper corners, where the scale skin runs over a tight rounding (`generated/sv/backside-leftovers-deep/r2_t2_medium_chevron_close`, around x 790-900, y 350-420 and x 1100-1210, y 390-430; fainter on `r2_t2_heavy_socket_top`). Visible only close up; invisible at 2 m in 720p.
Done when the band ends cleanly at the corners.
