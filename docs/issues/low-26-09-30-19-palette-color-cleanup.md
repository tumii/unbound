# Palette/Hue cleanup and colour doc nits

Area: build/hygiene
Where: weaponHue; ...Hue functions; k_shield_blink_half_period_ns; TeamHue; colorU32FromPalette; hud.hpp; hud.cpp ~1413; palette tests

Done when each item below is fixed.

- [ ] (a) Delete `weaponHue` in favour of `weapon::color` and rename the `...Hue` functions to `...Color`; move `k_shield_blink_half_period_ns` to a dependency-free leaf; turn `TeamHue` into a `Color` table.
- [ ] (b) `colorU32FromPalette` (hud.cpp) documents alpha in [0, 1] without a `\pre` and does not clamp; `hud.hpp` l.145/151 still describe the overview shot and blast colour as `colorForProjectileKind(kind)`; hud.cpp ~l.1413 converts `SegmentColor` bytes (possibly palette bytes) to float with `/ 255.0f`; `GrenadePayloadsAreDistinctFromEachOther` hand-lists the three arm-throw payloads; `AnOutOfRangeWeaponByteCarriesNoWeaponTint` assumes the weapon segment is the line's last.
