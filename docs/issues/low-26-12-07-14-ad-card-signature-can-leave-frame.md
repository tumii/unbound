# The ad card's signature and body stack are not bounded by the frame

Area: presentation (offline video tooling)
Where: `tools/logo/make_ad.py` (`ad_layout`)

The signature's right edge is pinned to the body block's right edge, and its width is capped only at `BODY_MAX_SHARE` of the frame width. A signature much wider than the body lines (e.g. one line "a" and a signature of 0.85 of the width) puts its left edge outside the frame. Nothing checks that the heading, body lines and signature fit the frame height either, so many body lines push the heading top above the frame.
The committed ad text is far from both limits.
Done when `ad_layout` rejects (or shrinks) a card whose signature or vertical stack would leave the frame, with a test for each.
