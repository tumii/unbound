# Configure page logo animation may stutter from its glow filter

Area: presentation/configure page
Where: `tools/logo/logo_anim.py` (`anim_svg`, the per-actor `filter="url(#anim-glow)"`), `docs/art/logo/unbound_anim.svg`, `src/unbound/serve/config_page/config_page.html`

Each of the 21 actor groups runs the glow filter over the whole view box on every frame, including hidden props. Headless Firefox 161 (software rendering, 820 px box) played 65-82 frames over the 11 s, with gaps up to 450 ms in the U and shield beats; with the glow references removed it held 16.7 ms frames. Unknown on a real GPU display and in Chromium (P-CFG-48).

Done when P-CFG-48's "smooth at 60 Hz" holds in Firefox and Chromium on a real display, or the glow is realised differently (e.g. one glow over the composited mark, or hidden actors dropped from the filter) without changing the pictures.
