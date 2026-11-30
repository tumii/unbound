# Decide: the window icon's U reads filled, not hollow

Area: app, tools
Where: tools/logo/make_logo.py ICON_OUTLINE, ICON_GLOW_SIGMA

The icon promises a hollow glowing U, but with an outline of 9 and a glow sigma of 6 logo units the blurred glow fills the U's core (4.4 units between the glow bands since the U shrank to scale 2.8; the measurements below were taken at the older 8.4-unit core and need a re-run) to about 70 % (green 150 of the band's 214 at every size), and where the core widens in the two spikes it goes dark, so 64 and 128 px show two dark specks. Measured core green on the straight leg at 64 / 128 / 256 px: 9/6 (current) 154/151/151; 8/4 92/81/76; 8/3 60/38/37; 7/3 35/17/18. At 7/3 the channel is evenly black and the specks disappear, at the cost of a 1.52 px band at 64 px (rule: about 1.7) and a tighter halo; 8/3 keeps the band at 1.74 px with a less even channel. Only those two constants and the regenerated header change; no test pins them. Previews: `bazel run -c opt //src/unbound/app:app_icon_preview -- <dir>`. Decide: 7/3, 8/3, or keep 9/6 and drop "hollow" from the promise.
