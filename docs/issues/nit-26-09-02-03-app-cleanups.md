# App main.cpp comments, session-test literals and tidy include path

Area: build/hygiene
Where: app/main.cpp; app session tests; clang-tidy

Done when each item below is fixed.

- [ ] (a) Inline `//` comments in `main.cpp` bodies violate the GUIDELINES comment rule.
- [ ] (b) Session tests hard-code `GameHost(..., 256, 5)` and a 2 s wall-clock deadline.
- [ ] (c) The pre-commit clang-tidy prints "mp-units/framework.h not found" for the header-only library (tidy include path).
