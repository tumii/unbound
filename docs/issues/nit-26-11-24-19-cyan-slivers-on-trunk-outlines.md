# Thin cyan slivers along thruster trunk outlines

Area: render-3d (striped tubes)
Where: src/unbound/render/shaders/entity.frag (the `k_tube_stripe` branch), src/unbound/render/tube_skin.hpp `tubeStripeEdgeWeight`, src/unbound/render/entity_renderer.cpp `addSkinnedTube` (the view direction of a tube piece)

Lines one or two pixels wide run along the outlines of CORE's striped tubes (trunks, tube arms) at 55 to 90 % of the stripe's cyan, some at full cyan; under an effect colour override they turn pale grey; they flicker along their length in motion. Seen on the shoulder trunks, the heavy's horizontal trunk and under the medium's left corner trunk (`generated/sv/backside-foot-art/o_medium_rest_back`, `o_heavy_rest_back`, `e1_medium_quarter`, `s_medium_-800_-1400`).

Cause: a stripe covers two of a tube skin's 24 sides. A stripe side within the last 15 to 30 degrees before the tube's outline projects narrower than a pixel and, being unlit emissive, rasterizes as a broken bright line on the outline. Back faces are culled, so it is the near stripe side seen edge-on.

A stripe fragment fades to the body colour by `tubeStripeEdgeWeight` of its facing `|n · v|`. That dims the slivers but does not remove them: `v` is one direction per tube piece (mean ring centre to camera), not the fragment's own, so on a long or bent piece and on a near camera the fade band sits off the true outline, and the fade ends at a facing of 0.17, where a stripe side can still be a pixel wide.

Done when no stripe shows along a tube's outline from any camera: the fade taken per fragment, or the stripe's edge-on sides left out of the skin.
