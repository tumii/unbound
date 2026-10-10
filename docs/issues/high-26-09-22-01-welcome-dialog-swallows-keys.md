# WELCOME dialog swallows every key including Escape

Area: config/front-end
Where: app/main.cpp tutorial-dialog event filter (~1634-1640)

While the tutorial WELCOME dialog is open, the tutorial-dialog event filter in `main.cpp` swallows every KEY_DOWN, Escape included: no menu and no quit except closing the window. Done when Escape (at least) reaches the menu while the dialog is open.
