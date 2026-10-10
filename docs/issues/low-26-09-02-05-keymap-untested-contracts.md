# Keymap contracts without tests: up-jump-jet no body, v5 blob

Area: config/front-end
Where: input/keymap.hpp k_up_jump_jet; serialization.hpp

Two contract items have no test because the headers do not pin them: `k_up_jump_jet` with `has_body == false` should do nothing (keymap.hpp's `\detail` says only "otherwise a jet-up"), and a version-5 blob must be rejected (serialization.hpp exposes no version). Decide the first in the header and test it; test the second once the version constant is public.
