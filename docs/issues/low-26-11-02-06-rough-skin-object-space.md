# CORE rough skin is mapped around a part's axis

Area: render-3d, shaders
Where: `src/unbound/render/mail_pattern.hpp` `roughSkinAt`, `src/unbound/render/shaders/entity.frag`, `src/unbound/render/suit_mesh.cpp` `clearSkinPastEnd`

The pattern is cylindrical around the part's `k_neg_y` axis with one `girth` per part, so columns converge where a part narrows (the pelvis V pinches like a wrist) and rows restart at the knee. The rest is patched: a fade on faces turned along the axis, an unjoined thigh and shin, a plain forearm end with a cell-stepped edge.

Sampling from `v_model_position`, as `k_plate_mail` does, removes the mapping and with it the fade, the unjoin and `clearSkinPastEnd`. It changes `roughSkinAt`'s contract, so it wants a plan.

Done when the pattern has no pinch at the pelvis, or the pinch is accepted.
