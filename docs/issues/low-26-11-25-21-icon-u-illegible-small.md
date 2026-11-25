# The window icon's U merges with the rim at 32 px and below

Area: app, tools
Where: src/unbound/app/app_icon.hpp k_app_icon_sizes; tools/logo/make_logo.py icon rule

The rim band and the U's bands have the same width and colour, and the black gap between them is the thinnest element (about 1.3 px at 32). At 32 px the left leg reads as a second rim line and the bowl fuses with the rim along both lower diagonals; at 16 to 24 px (Windows taskbar at 100 %, title bars) only a green shield with a dark notch survives. Native 16 px renders look the same as the 64 px base downscaled, so more native sizes in a Windows `.ico` would not help; the small sizes need a simplified variant (heavier U, wider gap). Done when at 32 px the U is one light shape visibly heavier than the rim, with a dark gap at least as wide as the rim all the way round, and P-WIN-16's 100 % step passes.
