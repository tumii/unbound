# Female MERC pelvis plate's top stands proud of the abdomen plate

Area: presentation (suit armour, render)
Where: `render/suit_mesh.cpp` `mercPartArmour`, the `k_abdomen` / `k_pelvis` case (each plate fitted on its own part by `fitFacets`)

- [ ] On a female MERC medium and heavy, the pelvis plate's top edge shows as two short bright dashes (a thin V-shaped lip) on the abdomen plate's lower half, seen from the front at close range; invisible at 720p from 2.5 m. The male has none.
  Measured at the keel (`x = 0`, body frame, forward mm) at the pelvis plate's top row: abdomen 130.1 / pelvis 134.6 (medium female, 4.5 proud), abdomen 162.7 / pelvis 164.0 (heavy female, 1.3 proud); the male medium and heavy pelvis tops sit 1.4 and 4.5 behind. The female pelvis fit clears the female pelvis and seat and lands 3.7 to 4.6 mm further forward than the male's, while the female abdomen plate sits 1.3 to 2.1 mm further back. The light has neither plate.
  Ways out: lift the female abdomen plate by an amount derived from the pelvis fit (its envelope has 9.8 to 11.6 mm room), or lower the female pelvis plate's top row to the abdomen plate's lower edge (leaves a 6.8 mm step on the medium). Either changes the torso clause in `suit_mesh.hpp`.
Done when the female MERC medium and heavy show one unbroken abdomen surface where the pelvis plate meets it, as the male does.
