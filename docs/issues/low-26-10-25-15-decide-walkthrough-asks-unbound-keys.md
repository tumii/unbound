# Decide: should the key walkthrough still ask the side-view and zoom-out keys?

Area: app/key_picker, tutorial
Where: `src/unbound/app/key_picker.cpp` `k_key_picker_extras` (`bind_toggle_slice_view`, `bind_fov_hold_out`)

`bind_toggle_slice_view` (was X) and `bind_fov_hold_out` (was Left Alt) have no default key any more, but the tutorial's key walkthrough still asks for both, so a new player is prompted to bind two keys the shipped defaults deliberately leave free. `bind_voice_menu` is left out of the walkthrough.

Decide: drop the two from the walkthrough, keep them (a walkthrough is where optional keys get bound), or add `bind_voice_menu`. Done when the extras list and `keyPickerExtras`' Doxygen match the decision.
