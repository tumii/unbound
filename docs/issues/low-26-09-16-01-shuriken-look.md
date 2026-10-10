# Fix shuriken round, launcher and trail look

Area: render-3d
Where: shuriken round/launcher colours, trail; render/visuals.hpp; shuriken projectile render; projectile trail render; disc/shuriken render

Shuriken visuals. Done when each item below is fixed or decided.

- [ ] (a) [shuriken round/launcher colours, trail] The near-white round and its launcher (141,157,166 shaded) sit ~10 % luminance from an overcast sky; a blue-tinted core or darker rim would separate it from cloud. Edge-on in flight the body is light grey-blue (0.65 of the palette) and the trail carries no hue (the disc's is blue): both fine over dark terrain, lost against sky. Developer call on the colours.
- [ ] (b) [render/visuals.hpp] The shuriken launcher is 4-6 % thinner than the disc launcher of the same size, so unlikely to read as a distinct family at range (unphotographed; `--camera side --distance 5000` on the two L rows would show it). `render/visuals.hpp` gives the melee box pure white; at a glance the shuriken launcher box and the melee box are the same colour.
- [ ] (c) [shuriken projectile render] A direct hit has no impact visual: the trail ends in mid-air and the nameplate bar is the only feedback. Add shatter fragments or a flash.
- [ ] (d) [projectile trail render] The trail from the receiving end is a broad translucent cone; trails are world-anchored and outlive the round by 150 ms+; "stack of coins" ribbing.
- [ ] (e) [disc/shuriken render] The white shuriken L face-on reads as a blown-out round ball; body shade does not help a white colour. Add a rim/edge treatment so the star shape reads.
