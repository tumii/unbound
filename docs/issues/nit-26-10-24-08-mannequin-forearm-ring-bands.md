# Mannequin forearm shows white ring bands in first person

Area: render-3d
Where: `src/unbound/render/entity_effects.hpp` `addFirstPersonArms` (`k_body`, mannequin parts); shot `generated/sv/self-view/self_view_a_levels/heavy_body_med/pitch-89/1400.png`

Looking down in first person with `suit_model = body`, the heavy's forearm shows white ring bands. Minor; not introduced by the self-view levels. Done when the forearm reads as one surface or the bands are accepted as detail.
