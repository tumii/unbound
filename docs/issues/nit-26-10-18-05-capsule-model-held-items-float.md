# Capsule suit model: held items float outside the capsule

Area: render-3d
Where: `src/unbound/render/renderer3d_impl.cpp` held-weapon and arm-item draws for `SuitModel::k_capsule`

With `suit_model = capsule` (and `--suit-model capsule` in the scene viewer) the held weapon, the heavy's launcher and its beam are posed for the body model and float beside the capsule. Done when capsule mode places held items on the capsule or hides them by decision.
