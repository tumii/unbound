# The space before a word starting with j looks wider than before other words

Area: presentation
Where: `tools/logo/alphabet.py` (`layout`, the `spaces > 0` branch)

A space advances from the rightmost extent of the previous word to the next glyph's box start, `right + k * SPACE + (k + 1) * LETTER_GAP`. The j's box starts a small-foot width (SMALL_R) left of its stem, so the visible gap before "jelly" in "grey jelly fish" measures about 128 px against 100 px before "fish" at 1080p. Other glyphs whose ink starts right of their box start would show the same.
Done when a word gap measures the same at x-height whatever the next word's first letter (for example by placing the next word so its closest sampled ink sits a fixed distance from the previous word), checked on `make_title.py "a jet a fit"`.
