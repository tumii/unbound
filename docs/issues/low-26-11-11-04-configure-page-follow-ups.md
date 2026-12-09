# Configure page follow-ups: in-game menu parity, unsaved mark

Area: config/ui
Where: `serve/config_page/config_page.html` (`renderCfgBar`); `app/config_menu.cpp`

One unit of work: the configure page's leftovers. Done when every item below is fixed or explicitly decided.

- [ ] (b) The in-game config menu has neither the page's one-line help tooltips (`FieldDescriptor::help`) nor its mode filter (`fieldAppliesToMode`).
- [ ] (c) The page has no "unsaved changes" mark now that saving is per bar.
