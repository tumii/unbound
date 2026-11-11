# Configure page follow-ups: mesh-armour spelling, in-game menu parity, unsaved mark

Area: config/ui
Where: `serve/config_page/config_page.html` (`hookTutorialLock`, the model tab's `modelSpecText`); `app/config_menu.cpp`; `serve/model_shot_spec.hpp` (`mesh_armor`)

One unit of work: the configure page's leftovers. Done when every item below is fixed or explicitly decided.

- [ ] (a) The model shot's `mesh_armor` token is still spelled `on|off` while config bools are `true|false`.
- [ ] (b) The in-game config menu has neither the page's one-line help tooltips (`FieldDescriptor::help`) nor its mode filter (`fieldAppliesToMode`).
- [ ] (c) The page has no "unsaved changes" mark now that saving is per bar.
- [ ] (d) `hookTutorialLock` listens to `input` and `change` on the checkbox; `input` fires before the row's own `change` listener, so that first call sees the old `values.tutorial_completed` (the `change` call right after corrects it; nothing visible). Listen to `change` only.
- [ ] (e) No test checks that the shipped `default/rabbit/ftdm.server.cfg` stay in descriptor order (`config/default_config_files_test` checks the key set and a clean parse only).
