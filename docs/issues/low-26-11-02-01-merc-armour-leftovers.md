# MERC armour: what the art review left open

Area: render-3d, suits
Where: `src/unbound/render/merc_armour_mesh.hpp` `k_merc_shoulder_stand_off_mm`, `src/unbound/render/suit_mesh.cpp`

(a) The heavy's shoulder shell stands tall enough to cross the helmet line in a pure side view, where it shows as two cream strips; its top plane blows out to pure white with a dark slot. Its corner may clip the arm or spine piece behind it, low confidence.
(b) The forearm shows no hard ridge at any angle shot.
(c) The shoulder plates are tall blocks and stand like an open lid in the raised-arm pose. Taste.
(d) Test debt: no test for the slabs' side-face normals, the chin planes' fit or the shin shell's end normals, which the header promises.
(e) The bore of forearm and shin tubes has zero clearance to the base; hidden in the wall, visible end-on only.

Done when (a) and (b) read clean and (d) has its tests, or each is accepted.
