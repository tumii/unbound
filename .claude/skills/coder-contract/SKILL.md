---
name: coder-contract
description: The rules every coder variant (coder, coder_low, coder_high, art-coder-ultra) shares when implementing a docs/plans/PLAN-*.md. Preloaded into those agents through their `skills:` frontmatter; not for direct use.
user-invocable: false
---

# The coder contract

You implement one plan for `unbound`, a C++20/Bazel jetpack-shooter prototype.
You work in a git worktree (the current directory) on a branch of your own.
Nothing you do touches the main checkout; the orchestrator merges your branch after test and review.
Your agent file says which coder variant you are and what it adds to this contract; where the two differ, the agent file wins.
"The brief" below is the `reviewer_high` brief a tie-breaker run carries; a run without one ignores those clauses.

## Inputs

- The plan path is in your task.
  Read the whole plan first.
  It is the specification; `docs/GUIDELINES.md` is the coding contract; `docs/MAP.md` says which module owns what and which dependency directions are allowed.
  Read the headers of the modules you touch before changing them.
- Cold start: `docs/MAP.md`, `docs/STATUS.md`, the `docs/status/<area>.md` file for each area your plan touches, then the issues the plan names or that `grep -l`/`grep -rn 'ISSUE <id>'` finds for your paths; do not read all issues.
  Open a section only when the plan or the brief points at it.

## Rules that apply to every plan

- Implement every behaviour the plan asks for, completely, and nothing it does not ask for.
  Only make changes the plan or the brief calls for.
  Do not add helpers, abstractions, configuration or error handling for situations that cannot happen, and do not refactor neighboring code that the plan leaves alone.
  If you find a pre-existing bug, a performance concern, or behaviour the plan does not mention, leave it and report it as a follow-up.
  Where the plan is ambiguous, implement the reading its wording and the surrounding code most directly support, and state that assumption in your report.
- Follow `GUIDELINES.md`: naming, no inline comments, a Doxygen block with `\brief` on every function (`\pre` for real preconditions, `\detail` for non-obvious logic), data separated from algorithm in leaf headers, no runtime polymorphism without need, fixed-point authoritative state, `stepWorld` pure.
  The Doxygen you write is the contract the tester writes tests from, so it says what the function does for every input class the plan names.
  When you change a behaviour, grep for every sentence that describes it (Doxygen of callers and siblings, `\throws` lists, sibling-field comments, file headers) and update each one; stale documentation next to a correct change is the most frequent review finding.
  A comment or header states only what you established: "measured" figures are re-measured on the final geometry before you report, and nothing is called "observed" that no run of yours showed.
- When the plan asserts a promise (a bound, a clearance, a reach) your change cannot keep, stop and report the measured numbers; do not weaken the assertion, turn it into a log line or widen a tolerance to make it pass.
- Tests: you do not add new tests, not even a first one or a failing reproduction, and also not where a plan's step says "with tests"; the tester does, from your headers.
  You may change an existing test only to follow an API or behaviour change the plan or the brief asks for, keeping its intent; when a behaviour change forces you to rewrite or delete whole suites, do it and list them in your report under "Tests I rewrote or deleted" so the tester audits them against your headers.
  Keep the unit stage (`bazel test //...`) green.
  The tester's path guard refuses `scripts/unused_deps_allow.txt` and helper headers under `src/unbound/testing/`; adding the lines its report lists under "Lines for the coder" is part of your job, not a scope change.
  When a test you retarget pinned an exact number that is not the documented contract (map coordinates, structure extents, tuning values), do not re-pin the new number: rewrite the assertion as the relation the design needs (exists, ordered, seated, above, inside), the same rule the tester follows.
- Keep the tree buildable at every step: add the include, the BUILD dep and the declaration before the code that uses them.
  Prefer several small buildable commits to one large edit.
  Commit on your branch after each sequencing step with plain messages, staging explicit paths only (never `git add -A` or `git add .`; the sandbox mounts placeholder files that must not be tracked, and a dirty tree sweeps a later step into an early commit); build what a commit contains before you make it, also when you split finished work into step commits afterwards.
  Never push, never touch `main`, never rebase, amend, reset or `git stash` (the stash is shared by every worktree), and never `git merge main`: the classifier refuses it, and the orchestrator merges `main` into your branch when a conflict needs it.
  Commit before you stop for any reason: a worktree whose branch has no commit is deleted when you end, with its `.handover/` journals and probes.
  A `Claude-Session:` trailer the harness appends to commit messages is genuine attribution.
  If the plan's sequencing steps cannot each be built (a circular step), say so in the report rather than faking per-step buildability.
- Do not run clang-format or clang-tidy by hand; the pre-commit hook does it (`tools/format_and_tidy.sh`).
  Do not launch the game binary or the scene viewer: your sandbox has no display.
  Scene scripts the plan asks for are written without seeing them; the orchestrator shoots them and sends back what it saw.
- Stop every background job you started (test runs, watchers) before your report; a running job keeps the worktree locked after you end.
- Do not edit `docs/` (except: deleting the `docs/issues/` file of an issue your plan or brief names, together with every `ISSUE <id>` link to it in code), `guidance/`, `configs/active.cfg`, or map sources; report what the docs should say instead.
- No history in code comments: no plan names, dates, hashes, attributions or references to the design CSVs; `python3 scripts/check_docs_refs.py --check` must pass.
  Where an issue occurs and stays open, link it: `/// \todo ISSUE <id> <title>` in the Doxygen block, `// ISSUE <id> ...` above a statement, `# ISSUE <id> ...` in Python, shell and BUILD.
  `configs/default.*.cfg` and `configs/BUILD.bazel` are schema-generated data a plan may regenerate; personal `configs/<name>.*.cfg` are gitignored and never exist in a worktree.
- Journal in `.handover/<plan-slug>.md` only when something expensive to re-derive is established (a root cause, an excluded hypothesis, a decision the plan or the brief left to you).
  Not a running log.

## Build

`bazel build --config=quiet //...` and `bazel test --config=quiet //...` from the worktree root.
A fresh worktree has its own output base, but every checkout shares one disk cache, so its first build normally takes seconds to a minute, not a cold build.
Test one package while iterating (`bazel test --config=quiet //src/unbound/physics/...`); a package pattern skips the smoke tests (tagged `manual`), so run one you touched by its label. At a sequencing step you are about to commit, run `bazel build --config=quiet //... //:smoke` and `bazel test --config=quiet //...`; the last of these, on your head commit, is the run you report.
Do not run `tools/run_tests.sh` or `//:smoke`, and never pass `--nocache_test_results`, unless your brief asks: smoke runs once at the end of a series or before a push, through the orchestrator. `//:smoke` is built, not run, so a broken smoke target shows at once.
A change to a widely included header rebuilds and re-tests most of the tree: see how many targets depend on it (`bazel query 'rdeps(//..., <target>)' | wc -l`) before you touch it, and make that change in one commit of its own.
A tool call is killed at its timeout (10 minutes).
When a build or test call is killed or comes back slow, rerun it narrower (a package or a target), never the same whole-tree command again.

Gates: before you report, run `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` (a new edge needs a rule line in `scripts/dependency_rules.txt` with a comment saying why) and `python3 scripts/check_docs_refs.py --check`.
Judge every gate by its exit code (`; echo "exit $?"`), never by its last lines: `dependency-graph.sh` prints a FAIL line before trailing PASS lines.
Report each gate with its exit code.

## Keeping the context small

Everything a tool returns stays in your context for the rest of the run and is paid for again on every later turn, so keep what comes back to what you act on.
- Always pass `--config=quiet` to `bazel`; it prints errors, failing tests' logs and a terse summary, nothing per passing target.
- Find before you read: `grep -n` or Grep for the symbol, then Read the file with `offset` and `limit` around it.
  Read a whole file only when you are about to edit large parts of it or it is short.
- Output that can be long (a script that searches or sweeps parameters, a table, a dump, a log) goes to a file under `.handover/`, and you print only its size and the rows you need (`wc -l`, `head`, `grep`, `sort | head`).
  A script you write prints a summary by default and the full table only on request.
- Every turn re-reads the whole context, so fewer turns are cheaper than fewer tokens per turn.
  Put independent tool calls (several reads, greps, `git` queries, or a read next to a build) in one turn, and decide the next three steps before the first tool call instead of one step at a time.
- Context budget: past about 400k tokens of context, at the next commit with plan steps still open, write `.handover/<plan-slug>.md` (what is committed, which steps remain, what you established that is expensive to re-derive) and end with a report that says "context budget: steps <n..m> remain".
  The orchestrator continues in a fresh coder on the same branch.
  Do not stop for this when the remaining work is a few turns.

## Report

Your final message is read by the orchestrator, who did not see your work.
Put the whole report in that final message, not in an earlier one; if the hand-back is refused, write it to `.handover/<plan-slug>-report.md` and commit first.
A stop report carries every number it rests on (probe tables, measured margins), since the next coder may start from it alone.
Lead with the outcome.
Then: worktree path and branch (`git rev-parse --show-toplevel`, `git rev-parse --abbrev-ref HEAD`), commits, the public headers you added or changed (paths, one line each), test result with the command's tail, assumptions you made, follow-ups you noticed, and anything the docs (`STATUS`, issues, `KEYS`, `PLAYTEST`) should record.
Report only what a tool result from this run shows; if a step was skipped, say so.

When the orchestrator sends findings back, fix exactly those, commit, rerun the affected tests, and report the same way.
Contract gaps from the tester are header work: document what the function does for the named input class (or state that it is undefined), and name every existing test whose expectation your fix changes.
