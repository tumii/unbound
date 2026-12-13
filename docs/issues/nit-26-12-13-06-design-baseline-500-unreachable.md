# Design card "lines run past baseline 500" can never fire

Area: presentation
Where: tools/capture/advent/lesson.py DESIGN_LINE["last"] and its check in load_lesson

- [ ] At most six lines, first baseline 170 and pitches 64/54 put the last baseline at 490 at the deepest, so the refusal, its Doxygen sentence and the LESSON.md "Checks" bullet describe a check that cannot trigger, and no test can pin it.

Done when the rule is dropped, or the line limit or pitches change so that 500 is reachable and a test pins the boundary.
