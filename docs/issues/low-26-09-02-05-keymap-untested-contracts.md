# Keymap contract without a test: up-jump-jet with no body

Area: config/front-end
Where: input/keymap.hpp k_up_jump_jet

`k_up_jump_jet` with `has_body == false` should do nothing, but keymap.hpp's `\detail` says only "otherwise a jet-up", so no test pins it. Decide it in the header and test it.
