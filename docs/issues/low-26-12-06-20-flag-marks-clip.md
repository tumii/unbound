# Flag marks clip to a 255 channel and drift in hue

Area: render-effects
Where: `src/unbound/render/flag_mesh.hpp` `flagMarkGlow`, the flag mark draw in `src/unbound/render/renderer3d_impl.cpp`

The flag's T-bar marks and pole stripes still clip, as the patch did before it was drawn with `flagPatchColor`: DEEP marks read (255,174,87) to (255,194,97), hue 31-37° against the player colour's 20°, so marks and the amber patch are nearly one hue; CORE stripes read (129-152,255,255), hue 180° against 192°, and spill 1-6 codes onto the patch within about 10 px (shots under `generated/sv/flag-patch/`). Related, same shots: the CORE patch shows above its T-bar in the notch between the arms; the first-person carrier never sees the patch although the renderer comment says it does; the amber objective bracket and "RETURN" label fuse with the DEEP patch at 30 m.
Done when no flag mark has a 255 channel and each keeps its player hue within a few degrees.
