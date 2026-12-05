# CORE yoke's rear-outer shelf under the shoulder draws plain

Area: render-3d, suits
Where: `src/unbound/render/mail_pattern.hpp` `k_skin_cap_fade_start` / `k_skin_cap_fade_end` (the rough skin's end-cap fade, mirrored in `shaders/entity.frag`) on the yoke, whose ring runs along `k_neg_y`

On CORE suits the yoke's rear-outer shelf below the shoulder is a smooth slab in the shots of `main` and of the shoulder-cap skin (`generated/sv/backside-leftovers-caps/arm/before/shb_t1_medium`, `after/shb_t1_medium`, `after/sq_t1_light_r`): it faces along the ring axis, so the end-cap fade turns it plain, and it is not up-facing enough for the flat top mapping. With the shoulder caps now pebbled it is the only bald patch between two pebbled surfaces.
Done when the shelf carries the pebbles like its neighbours, or the developer accepts the look.
