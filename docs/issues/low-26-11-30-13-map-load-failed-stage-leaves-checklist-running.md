# Map load: a failed renderer stage leaves the checklist running during the hold

Severity: low. Area: app.

In `src/unbound/app/main.cpp`'s staged map change, if a renderer stage throws after the commit, the renderer is recreated and the load still counts as finished (1 s hold, "switched" log), as before. But the load progress is never finished: during the hold the box shows the failed stage as "[>] <stage>" with its time still counting, no total line and a part-filled bar, and stdout gets no `[load] ... total` line. P-SHELL-09 lists "a step stuck at [>]" as wrong; this happens only on the failure path.

Fix: on the fallback path finish the failed step (and skip or finish the remaining ones) before the hold, or drop the box and log the failure.
