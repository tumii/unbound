# Lesson pointers cannot reach the lowest HUD rows

Area: presentation
Where: tools/capture/advent/lesson.py _check_pointers

- [ ] A pointer's text baseline must end at or above y 1040, so a one-line pointer reaches at most y 1031 and a two-line one y 999. In the 07 keys HUD the weapon rows are centred at about y 919, 951, 983, 1015 and 1047: the bottom row (the grenade slot) is out of reach, and for two-line text the row above it too.

Done when a pointer can point level at any HUD row of an 08 capture (for example by putting the text above the arrow when it does not fit below), measured on an 08 still.
