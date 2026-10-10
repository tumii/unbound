# Dark humanoid-shaped patches on the back of mesh-mode legs

Area: render
Where: buildScaleMail (suit_mesh.hpp), thigh and shin scale mail

In mesh mode dark, humanoid-shaped patches show on the back of the thighs and calves of the medium and heavy (scene `thruster_orbs_b_close.sh` with `--suit-model mesh --distance 1500`, idle, back camera); the cause is unknown. On the depth-tapered body the patches are larger: elongated on the heavy's thighs and shins from the front and the side at look ±89 (arena, `--suit heavy --suit-model mesh --do 0:look:0,89@0 --at 600`, front and side cameras).
Done when the leg backs shade like the rest of the mesh, or the patch is identified as intended.
