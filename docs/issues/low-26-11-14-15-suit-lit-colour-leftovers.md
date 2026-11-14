# Suit-lit colour leftovers after the exposure gain

Area: render-3d, art
Where: suit lighting (`render/entity_shader_uniforms.hpp` `k_suit_lighting`), undersuit tone, thruster and emissive tones

Seen by the art critic in `generated/sv/suit-exposure/{front,back}/<faction>_<suit>/100.png` (flat map, mesh suits, 3 m). Done when each item is fixed or decided.

- [ ] (a) DEEP's undersuit draws at about 29,31,33 against plates at about 54, roughly half, so it reads near-black rather than "a shade darker than the plates" (`docs/background/deep.md`); on the light suit the abdomen and thighs read black against the night sky (`front/deep_light`). Cause: the undersuit tone scale.
- [ ] (b) Decide: suit-owned held items (gun, pack, the blue box at the head) draw with the suit lighting and so get the exposure gain, about 1.2 to 1.4 times brighter than before (gun 87,79,17 to 121,109,24). Keep, or draw them with the flat set.
- [ ] (c) CORE heavy shows large soft white highlight patches on the chest and both knees (peak about 232,237,245, `front/core_heavy`), polished-metal glare rather than CORE's grown skin. Present before the exposure gain as well.
- [ ] (d) Thruster nozzles and glows are cyan/teal on every faction, and MERC's undersuit lattice is cyan; the art docs give DEEP yellow/orange and MERC crimson/coral secondaries (three-colour rule).
- [ ] (e) DEEP's emissive chevrons and the heavy shell outlines draw pure white (255) instead of orange (`front/deep_*`, `back/deep_heavy`).
