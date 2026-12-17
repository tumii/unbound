# Lesson attention box vanishes on bright or green footage

Area: presentation
Where: tools/capture/advent/lesson.py (box drawbox in the split filter)

- [ ] The box is a 4 px pale-mint outline with no dark rim. Drawn over yellow, cyan, green or white it almost vanishes; only over black does it read. In real 07 captures the key caps sit over light grey terrain and the floor grid lines are nearly the box's green. The smoke test paints a black rectangle under the box, so it does not show this. The speed mark beside it already has a dark rim (`lesson.mark_svg`), which is the model for the fix.

Done when one box drawn around a key cap on a real 07 or 08 capture reads clearly over sky, white HUD caps and the green floor grid, e.g. with a dark edge on both sides of the outline.
