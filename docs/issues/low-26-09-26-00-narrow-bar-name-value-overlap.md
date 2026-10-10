# User-authored narrow bar: name and value overlap

Area: hud/ui
Where: render/hud.cpp drawBarElement

On a user-authored narrow horizontal bar the left-aligned name and the right-aligned value can overlap on the caption row. Truncate or drop one when they do not fit.
