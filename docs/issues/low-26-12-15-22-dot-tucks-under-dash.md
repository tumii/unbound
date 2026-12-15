# Logo lettering: a dot after a dash slides under the dash

In the logo lettering (`tools/logo/alphabet.py`), a `.` (or `,`) after a `-` tucks under the start of the dash: "a-.b" renders the same as "a.-b", and ",-." loses its order.
The zero-width dot has no sample within the letter gap of the dash vertically, so `_kern` places it by the box rule against the glyphs before the dash, not after the dash.

Seen in the art critic's glyph check render (`make_message.py --size 1280x720 --line 'a-.b ,-. a.-b'`).

Fix direction: a glyph placed by the box rule should never start before the previous glyph's right edge, or the box rule should apply to the immediately preceding glyph.
Correct: the dot sits after the dash, one letter gap from its end.
