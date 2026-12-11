# Decide: Do the advent videos' logo fade timing and ad card layout stay as they are?
Area: presentation (advent videos)
Where: `tools/capture/advent/series.json` `"timing"` (`logo_hold_ms`, `logo_fade_ms`, `ad_ms`), `"ad"`; `tools/capture/advent/assemble.py`; `tools/logo/make_ad.py`

A viewer of an advent video sees it open on the logo glowing in a faction colour that blends into the unbound mint green, and close on an ad card ("Unbound", three lines, "- tumi").
The logo holds its start colour for 300 ms, then blends over 1000 ms (`series.json` `"timing"`: `logo_hold_ms` 300, `logo_fade_ms` 1000, `logo_ms` 2000, checked by `assemble.py` `load_series`); the ad card shows for 4000 ms (`ad_ms`) and holds 20 words. On the ad card the "y" of "my" sits close above the "l" of "regularly", and the heading sits well above the body (`make_ad.py`). P-REP-46 and P-REP-48 show them.
Options: (1) keep the timings and the ad layout; (2) change the hold or fade (values in `series.json`, then re-run `assemble.py`); (3) a longer `ad_ms`, more line gap, or the heading closer to the body in `make_ad.py`.
