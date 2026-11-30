# Fix visuals of attached bolts, grenades and blasts

Area: render-3d
Where: render of attached bolts; render of attached sticky grenades; render of attached bolts and blasts

Rendering of projectiles attached to players/surfaces. Done when each item below is fixed.

- [ ] (a) [render of attached bolts] An attached imploder bolt turns with its carrier's walking direction and draws a flight trail: pose and trail follow velocity. Imploder stuck and attached bolts use the +x fallback axis, so a floor-stuck bolt reads as a stick lying flat. Orient from the stuck normal / stored direction and suppress the trail while attached.
- [ ] (b) [render of attached sticky grenades] A sticky grenade on a player sits mostly inside the capsule, is red on a red-team suit, and shows no countdown cue. Draw it on the surface, with a contrasting colour and a fuse cue.
- [ ] (c) [render of attached bolts and blasts] The attached bolt is a ~15 px stub at 5 m and gone at engagement range; blasts start at radius 0 so a shot 50 ms after detonation shows nothing. Set a minimum drawn size and a nonzero initial blast radius.
