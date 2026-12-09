# The "ROUND OVER" banner shows in killfeed-HUD captures

Area: capture / render
Where: `src/unbound/render/visuals.hpp` (`matchBannerFor`, `k_round_over`), the `--capture-hud killfeed` set built by `tools/capture/advent/04/gameplay.sh`

A replay capture with the killfeed HUD set (meant to show only the kill feed, without score and announce) still draws the centre "ROUND OVER" banner, and in `gameplay_long` also the next-round team panel, from the kill on (frame 208 of `generated/advent/04/cap_gameplay_*`). The banner is not a HUD element, so the HUD config cannot remove it, and it clutters the slowed kill shot.
Done when a capture HUD set can turn the match banner and the round-end panel off, and the advent killfeed set does.

Decided: make the centre match banner (and the round-end panel) a HUD element type, so a capture HUD set can drop it; the advent killfeed set drops it.
