# Decide: marker beam starts in mid-air at self_view none and low

Area: render-3d
Where: `src/unbound/render/renderer3d_impl.cpp` ego block, the marker-beam loop (`wristAnchoredBeam`); shots `generated/sv/self-view/self_view_a_levels/heavy_*_{none,low}/`, `extras/heavy_carrier_{none,low}`

At `self_view` none and low the wrist is not drawn, but marker beams still draw at every level (they carry game information) and stay anchored on the hidden wrist. The heavy's beam then starts in mid-air in the lower-left quadrant and runs into the crosshair. At none it reads as the stray line a player picked none to get rid of.

Decide one of: anchor the beam on an on-screen point when the wrist is not drawn (the held weapon or the screen edge); or accept the floating start (then this becomes a `guidance/` deviation or is closed as accepted).
