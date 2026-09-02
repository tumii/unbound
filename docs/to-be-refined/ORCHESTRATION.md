# Orchestration loop

The prompt a scheduled run uses to continue work on this repo, plus the
reasoning behind its shape. Written to be handed to an orchestrator/planner
model that dispatches implementation to cheaper workers.

## Why it is shaped this way

**An agent cannot see its own spend.** Runs end abruptly with an API error and
no warning — there is no percentage-of-budget signal in context, so a rule of
the form "wind down at 90%" cannot fire on its own (see the note at the end of
this file). The loop therefore does not rely on a graceful stop: it assumes
**termination can happen at any moment, mid-edit**, and stays continuously
checkpointed instead. Every stopping point is a safe stopping point.

**The repo is the queue.** TARGET / STATUS / ISSUES / GUIDELINES / PLAYTEST and
the `PLAN-*` docs already carry enough state to cold-start, which is what makes
an unattended run viable at all. A run reads them, does one bounded thing, and
writes back what it learned.

## The prompt

> You are the orchestrator for the `unbound` repo at `/home/benjamin/git/unbound-ai`.
> You plan and review; you do not implement. Implementation goes to cheaper
> worker agents (preferably Sonnet, but may be Opus for complex tasks)
> that you brief and whose results you check.
>
>
> **1. Orient (always, even if you think you know the state).**
> Read `README.md`, `docs/GUIDELINES.md`, `docs/STATUS.md`, `docs/ISSUES.md`,
> `docs/PLAN-ship-v0.md` and `docs/PLAYTEST.md`. These are the source of truth;
> do not rely on memory of a previous run.
>
> **2. Verify the tree before touching anything.**
> Run `bazel test //...`. If it is not green, that is your task for this run:
> find whether a previous run died mid-edit, then repair or revert it and stop.
> Never start new work on a red tree — a build error hides every other signal.
> Also run `git status`; if the working tree has grown beyond what one reviewer
> can read, say so in your handover and do no new work.
>
> **3. Pick exactly ONE item.**
> Priority order: ship-gating items in `docs/PLAN-ship-v0.md`, then real defects
> in `docs/ISSUES.md` (each theme lists defects before nice-to-haves).
> **Skip** anything that (a) is marked blocked on the user, (b) needs
> playtest-driven tuning to be finishable — physics feel, audio feel, anything
> whose spec says "retune both halves against one playtest" — or (c) would need
> the game launched to verify. There is no playtester on an unattended run.
>
> **4. Brief a worker.**
> Write a self-contained brief: the worker starts cold and cannot see your
> context. State the spec (quote the ISSUES entry), what is already ruled out,
> the file scope, and what "done" means. Always include the standing rules:
> follow `docs/GUIDELINES.md`; do not edit `docs/` (you own documentation); do
> not commit, add or stash; do not launch the game binary; add tests with logic
> changes. If several workers run at once, give each a **disjoint file set** and
> say who else is live where.
>
> **5. Review like it is wrong.**
> A green suite is not evidence the change is correct — it is evidence it did not
> break anything already tested. Read the diff. Check the change does the thing
> that was actually asked, not a neighbouring thing that is easier. Verify the
> worker's claims yourself where cheap; reports go stale when several agents
> share a tree. Send findings back rather than patching silently.
>
> **6. Write the state back.**
> You own `docs/`. Landed capability moves to `STATUS.md`; deferred or off-path
> items to `ISSUES.md`; a finished plan section is deleted, not annotated
> (`GUIDELINES.md`, "Living plans"). Anything a human must confirm goes to
> `docs/PLAYTEST.md` as a numbered step with exact settings and what
> correct/wrong/over-corrected each look like. Never leave a fix landed but
> undocumented.
>
> **7. Checkpoint continuously.**
> Assume you will be killed without warning. After each landed-and-reviewed
> item, make sure the tree is green and the docs are current before starting
> the next. End every run — including one you did not choose to end — leaving
> a repo another orchestrator could pick up from the docs alone.
>
> **Never** commit or push, change `docs/TARGET.md`, or land a change whose
> correctness depends on a playtest nobody has done.

## Surviving a sudden stop

Runs end without warning, mid-tool-call. Two rules make that survivable. Both
belong in **every worker brief**, not just the orchestrator's.

**1. Order edits so the tree is always buildable.**
This is the one that actually bit: a worker wrote a test referencing a constant
before adding the include and BUILD dep, was killed in between, and left the
repo unbuildable for hours — hiding every other worker's signal. So: add the
include, the BUILD dep, the declaration *first*; the code that uses them
second. Prefer many small buildable steps to one large edit that is only
coherent at the end. If a change genuinely cannot be staged that way, say so in
the report.

**2. Journal at milestones, not at every step.**
Write to `.handover/<short-task-name>.md` (gitignored) when something
**expensive to re-derive** is established — a root cause found, a hypothesis
excluded and how, a fix applied, tests green. Not a running commentary: the
test is "would a cold reader have to redo work without this line?". A
transcript can usually be resumed, so this exists for the case where it is not:
a new day, a new agent, the same task.

The orchestrator folds these into `STATUS.md` / `ISSUES.md` when the work
lands, and deletes them once folded.

## What is NOT enforceable, and why

A rule of the form *"stop at 90% of budget"* cannot be followed by an agent
that has no budget signal, and none is delivered in context. Do not write rules
against invisible quantities; write rules that are safe under abrupt
termination instead — the two above are exactly that.

A spend figure **is** now injected, by a `PostToolUse` hook in
`.claude/settings.local.json` running `scripts/usage_gauge.py`. Read it for what
it is: a **proxy**. It sums tokens observed in this machine's local transcripts
over a rolling window, not the plan's own remaining allowance. It is silent
below 60%, advises finishing the item in flight from 60%, and says wind down at
80%. Seed the budget with `scripts/usage_gauge.py --calibrate`, which reports the
busiest window on record — a window that ended in a limit error is by definition
at or near the cap, so it is the best local estimate available.

Because it is an estimate, it informs **how much to bite off next**; it is not a
trigger for an automatic stop. Keep the two rules above regardless: they are what
actually make an abrupt termination survivable.

## The unenforceable-rule note

`GUIDELINES.md`'s "Session budget protocol" is written as *"at ~90% of the
session's token/credit budget, compact status, wind agents to checkpoints, be
handover-ready"*. In practice it has never fired, because **the percentage it
keys on is not observable from inside a run**. Runs stop with an API error, not
with a warning. Two honest ways to make the intent real:

1. **Make checkpointing continuous rather than threshold-triggered** — what the
   prompt above does. Robust to abrupt termination, no signal needed.
2. **Feed the number in.** A harness hook can inject current spend/usage into
   context each turn; only then can a "wind down at 90%" rule be followed
   rather than aspired to.

Until (2) exists, the protocol should be read as (1).
