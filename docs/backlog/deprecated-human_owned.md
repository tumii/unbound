
this file is deprecated, stop reading here.

## Human-owned Backlog -> to feed the ORCHESTRATOR

NOTE: AI may never write this file
If issues are done, they will be marked as done in ISSUES and a human will remove both after review.
For each of the multi-bulletpoint tasks, first start a planner (Opus) to generate a PLAN- .md.
This plan is then to be implemented by a cheaper model (preferably Sonnet5, if tasks is complex try Opus4.6) and reviewed by an Opus agent (or you, if you are Opus).

- on hold: add task (this one can be done in addition to the single task you should usually schedule) for one simple agent to scour every single line of code with the following simple set of instructions
  - read every function
  - make sure it does not use pointers if not strictly necessary (prefer references or optionals)
  - add doxygen-style comments.
  - Comments must be short and concise
  - Take special care to add @pre preconditions if the function has some assumptions
  - make sure all internal comments are pruned to a functional minimum, do refactors only if they are guaranteed to not have functional changes, but do them if they improve readability without comments
  - use pragma once instead of custom include guards
  - make sure no test tests a pinned fixed value (we do not want to pin a value, but make sure a function works, so a getter shall just be tested to get a value, maybe the exact value we put in with a setter, but never test any constants, this is just noise)
