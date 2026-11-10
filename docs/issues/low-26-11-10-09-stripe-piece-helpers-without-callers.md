# Stripe-piece and frustum helpers without callers

Area: render-3d
Where: `src/unbound/render/entity_renderer.hpp` `addOrientedFrustumSide`, `addOrientedStripe` (with `m_stripe_mesh` and `k_entity_stripe_sides` in `entity_renderer.cpp`); `src/unbound/render/tube_path.hpp` `tubeMitredPoint`

Striped tubes draw as one tube skin (`tube_skin.hpp`, `addSkinnedTube`), so `addOrientedFrustumSide`, `addOrientedStripe` and `tubeMitredPoint` have no production caller left; `tubeMitredPoint` is still exercised by `tube_path_test.cc`. Done when each is either used again or deleted together with what serves only it (`m_stripe_mesh`, `k_entity_stripe_sides`, the mitred-point tests).
