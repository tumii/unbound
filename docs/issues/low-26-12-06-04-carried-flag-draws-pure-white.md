# A carried flag seen close up draws as a large pure-white rectangle

Area: render-entities, flags
Where: `src/unbound/render/flag_mesh.cpp` the faction flag builders (emissive tones; `buildDeepFlag` is the first guess, locus unconfirmed), the held-flag pose in `renderer3d_impl.cpp` (`heldFlagPose`)

In replay captures with the camera near a flag carrier (follow shots, the replay's default third-person camera before a capture) the carried flag is a pure white rectangle of about 390x390 px at 1080p (20 % of the width, 36 % of the height) with a yellow fringe; no colour or emblem survives and the white name plate on it is illegible. It hides the run home for seconds in the advent video 2 route clips. `docs/background/suit.md` asks for emissive only as a small glow; the emissive tone probably clips to white.
Done when a carried flag keeps its faction colour and shape at a close camera distance.
