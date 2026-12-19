# PLAN-RUNWAY-<slug>: <title>, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/<slug>`, worktree `.claude/worktrees/<slug>`
Concept rows: guidance/<file>.csv rows "<quoted row>", ... (and the guidance/deviation-*.md touching them), or "none" with the reason.
Source: docs/backlog/<file>.md, or the developer's request quoted.
Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").
A planner or orchestrator that picks the series up starts cold from the usual cold start plus this file, read on the branch; nothing that matters may live only in a session or in `.handover/`.

## Goal of the series

What the player or developer has when the branch merges into `main`, and what must not change (gameplay, kernel hash, wire, performance budgets).

## Decisions that bind

The developer's decisions, each with its date and the probe or reason behind it. Plans of the series quote these; a plan that would break one goes back to the planner.

## Measured facts

Probe results the plans rest on: `probes/<slug>-<n>/`, BASE, the numbers. Dependent counts of the headers the series changes.

## Branch rules

- Merges from `main`: allowed whenever the orchestrator likes | only at the branch end | never, with the reason (a pinned kernel, recordings that must keep playing).
- Kernel hash and snapshot format: may change | must stay at <values>.
- Issue IDs and playtest step IDs taken on the branch (a range or area that cannot collide with `main`'s), when the branch files any.
- Smoke: deferred (`.smoke-deferred` on the branch) until "Branch end".

## Pieces

One entry per plan, in order, with its id, plan file, pair, dependencies and state: `planned` (not written), `ready`, `in flight` (see below), `done` (merged into the branch; the merge commit) or `follow-up, not planned`.
The last piece is always the cleanup plan (`PLAN-<slug>-cleanup.md`), written at the branch end.

## Branch state (orchestrator)

- Forked from `main` at <commit>; `main` last merged in at <commit> or never.
- Branch head after the last merge: <commit>; unit gate green there: <count> tests.
- Open issue files the branch filed: <ids>.

## In flight (orchestrator)

Every coder worktree and branch of the series that is not merged: plan, worktree path, branch, pair, fix round, what it waits for. Empty when nothing runs.

## Resume here (orchestrator)

The next action, written for a cold session: which plan runs next and what its brief must add (drift since the plan was written, numbers taken by a parallel lane), or what the planner has to write next, or which branch-end step is next.

## Leftovers for the cleanup plan (orchestrator)

Appended at every merge into the branch: review nits, deferred should-fix items that got no issue file, critic taste notes the developer accepted, with file and symbol. The cleanup plan takes them from here.

## Held playtest steps (orchestrator)

Steps the branch's merges would have added to `PLAYTEST.md`, written to its rules (absolute expectations, setup that runs), with the step IDs they retire on `main`. They move into `PLAYTEST.md` at the merge into `main`, after the branch-end reconciliation pruned or self-tested what a machine can check.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches", plus what this series adds: a tag on the branch tip, recordings to re-capture, whether the orchestrator may merge into `main` without the developer's word.

## Open decisions for the developer

None, or each with the piece it blocks.
