# Lesson callouts, spotlights and boxes vanish during a segment's hold

Area: presentation (lesson videos)
Where: `tools/capture/advent/lesson.py` (callout, spotlight and box windows end with the played span; the narration-grown hold draws none)

A segment's narration stretches its hold (`hold_ms`), but callouts, spotlights and boxes appear only inside the played span. In video 19, each capper callout ("+2700 (900 x 3)" and the others) is on screen for about 620 ms and is gone before the voice says the number. The ftdm spotlight and the rabbit box drop out during their holds while the narration is still about the board. Done when an overlay whose window reaches the end of the played span stays on through the hold, so a number is on screen while it is spoken.
