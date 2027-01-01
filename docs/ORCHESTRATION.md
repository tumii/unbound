# Orchestration

How this repo is developed with agents, who owns which file, and how to run it.
The agent definitions themselves live in `.claude/agents/`;
this page is the human-facing description and the place to change the setup deliberately.

## Roles

| Role | Model / effort | Runs as | May write | Enforced by |
|---|---|---|---|---|
| planner | Opus 5.6, high | main session with the developer (`claude --agent planner`) | `docs/plans/PLAN-*.md` | path guard hook, read-only Bash guard |
| orchestrator | Opus 5.6, high | main session with the developer (`claude --agent orchestrator`) | `docs/STATUS.md`, `docs/status/`, `docs/issues/`, `PLAYTEST.md`, `KEYS.md`, `MAP.md`, `guidance/deviation-*.md` and `guidance/under-playtest-*.md` (only on the developer's word), plan lifecycle, `.handover/`; merges into `main` on its own once tests and review pass | instruction; history rewrites denied in `.claude/settings.json` |
| coder | Opus 5.6, low | subagent, own worktree and branch, `acceptEdits` | code, BUILD files, existing tests only to follow an API change, `.handover/` | worktree isolation, path guard (no `docs/`, `guidance/`, `configs/active.cfg`, map sources; `configs/default.*.cfg` allowed since 2026-09-03) |
| tester | Opus 5.6, low | subagent in the coder's worktree, `acceptEdits` | `*_test.cc`, `*_test.py`, `BUILD.bazel`, `.handover/`; lines for `scripts/unused_deps_allow.txt` and shared helpers under `src/unbound/testing/` go to the coder through its report | path guard; Read/Grep/Bash guards keep `.cpp` files out of view |
| reviewer | Opus 5.6, medium | subagent in the coder's worktree | nothing | Write/Edit disallowed, read-only Bash guard |
| coder_low | Sonnet 5.6, medium | as coder, but only when the plan says `Pair: low` | as coder | same guards as coder |
| reviewer_low | Opus 5.6, low | as reviewer, but only when the plan says `Pair: low` | nothing | same guards as reviewer |
| coder_high | Opus 5.6, medium | as coder, but only on request or as tie-breaker (since 2026-09-15); the orchestrator passes `isolation: worktree` for a fresh run, none for a tie-breaker on an existing branch | as coder | same guards as coder |
| reviewer_high | Opus 5.6, high | as reviewer, but only on request or as tie-breaker; writes the brief coder_high works from | nothing | same guards as reviewer |
| art-coder-ultra | Fable 5.2, medium | as coder, but only when the plan says `Pair: art-ultra` | as coder | same guards as coder |
| art-critic | Opus 5.6, medium | subagent in the coder's worktree, after the reviewer, only when the plan changes what a player sees | nothing in the repo; reference images under `screenshots/reference/` (gitignored) | Write/Edit disallowed, Bash guard against mutating git and deleting source directories |
| art-critic-ultra | Fable 5.2, high | as art-critic, but only when the plan says `Pair: art-ultra` | as art-critic | same guards as art-critic |
| debt-critic | Opus 5.6, medium | subagent from the main session, on request or offered at session start when the last run is over two weeks old | nothing | Write/Edit disallowed, read-only Bash guard |
| prober | Sonnet 5.6, medium | subagent of the planner (or the orchestrator), own throwaway worktree, `acceptEdits`, never commits | the brief's probe files in its worktree; `probes/<slug>-<n>/` in the main checkout | path guard as coder (and no `configs/`), Bash guard against staging, commits and branch changes |

Human-owned: `docs/TARGET.md`, `docs/backlog/`, `docs/background/`, the CSVs in `guidance/`; no agent writes them.
The orchestrator alone writes `guidance/deviation-*.md` and `guidance/under-playtest-*.md` (below).
Nobody pushes to main; denied in `.claude/settings.json`.

The guards are `.claude/hooks/guard-paths.sh` and `guard-bash.sh`, wired as `PreToolUse` hooks in each agent's frontmatter.
A main-session agent's frontmatter hooks also fire on its subagents' tool calls, so the planner's guards carry `GUARD_AGENT=planner` and pass any call whose hook input names another `agent_type`; the prober then answers only to its own guards.
The three coders share one contract and the three reviewers another, written once as the skills `.claude/skills/coder-contract/SKILL.md` and `.claude/skills/reviewer-contract/SKILL.md` and preloaded through each agent's `skills:` frontmatter; the agent files carry only what differs.
They block the ordinary ways of doing the wrong thing and tell the agent why; they are not a security boundary.

## Lifecycle of one feature

1. You write a rough draft into `docs/backlog/<slug>.md`.
2. `claude --agent planner`: together you refine it into `docs/plans/PLAN-<slug>.md` following `PLAN-TEMPLATE.md`, until `Status: ready` with no open questions.
   The plan carries the public API sketch with Doxygen and the test contract; that is what makes the coder and
   the tester independent of the conversation.
   When a premise needs a measurement on a built tree, the planner runs a probe through the `prober` within the same session (below).
3. `claude --agent orchestrator`: it asks which ready plan to run, spawns the coder of the plan's pair (below) into a fresh worktree (`.claude/worktrees/<name>`, branch `worktree-<name>`, branched from the session's current `HEAD`, so it spawns coders only while standing on `main`, or on the feature branch's worktree for a plan with a `Branch:` line, below), then enters that
   worktree to run the tester, the reviewer and, when the plan changes what a
   player sees, the art critic on a screenshot batch.
   Must-fix findings go back to the same coder, at most two rounds.
   If those two rounds end in an impasse it runs the high pair once as a tie-breaker (below);
   otherwise, or if that also fails, it escalates to you.
4. Merge: since 2026-09-03 the orchestrator merges without asking, as soon as the tests are green and the review verdict is mergeable, and fixes the rest on the way (open should-fix items become issue files with code links, or go to the next coder round on `main`).
   That is the throughput rule: merge early, minimize interaction.
   Your uncommitted changes on `main` do not stop a merge as long as it touches none of your files; if it touches one, it waits.
   When another branch landed after this branch's base, it first merges `main` into the coder's worktree and runs the suite there, since two branches that each passed can still break `main` together.
   It judges every gate by its exit code, not by its last lines.
   It merges with `--no-ff`, runs the unit stage (below), `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` on `main`, updates the knowledge docs, removes the worktree and branch, and reports what landed and what to playtest.
   Tests run in two stages. The unit stage is `bazel test //...`, run at every coder step. The smoke stage is `//:smoke`: wall-time probes, and every test that has timed out in a full run at its size or whose full-run wall time exceeds half its timeout. Those tests are tagged `manual` and `smoke`, and every test tagged `smoke` is listed in the suite. `tools/run_tests.sh` runs both stages.
   **Per plan, on `main` and on a feature branch alike, only the unit stage runs**: `bazel test --config=quiet //...` with cached results, by the coder and the tester before they report, by the reviewer, and by the orchestrator at the merge; plus `tools/shaders/recompile.sh --check` when a shader changed, and by label each smoke test the plan adds or changes.
   **Smoke runs once, at the end of a series or before a push**, whichever comes first, as part of the full merge gate (`tools/merge_gate.sh --config=quiet`, all four gates, one line each). A single plan that belongs to no series waits for the next push. The orchestrator names in its report which merges no smoke run has covered yet.
   **Uncached runs** (`--nocache_test_results`) belong in the full merge gate, or where there is a stated reason to expect trouble (a suspected flake, a claim that a test fails on `main` too), never in ordinary work or a small fix.
   It never rewrites history: no rebase, amend, reset or force anywhere; a bad merge is reverted with a new commit.
5. You playtest on `main` whenever you like; the agents never touch `main`'s working tree except for that merge.
  Report findings to the orchestrator in chat, by `PLAYTEST.md` step ID (`P-<AREA>-<NN>`) where one exists.
  It files defects as issue files (with code links), deletes confirmed steps, rewrites or deletes failed ones, and hands feature ideas back to you for the backlog.

A series too large for one plan (a runway, `docs/plans/PLAN-RUNWAY-*.md`) runs on a feature branch instead of `main`; see "Feature branches" below.

Two coders can run in parallel on plans with disjoint file sets; the orchestrator says so in each brief.
More than two is not worth the Bazel cost.

**Lanes and worktrees.** Agents spawned without `isolation` (tester, reviewer, art critic) run in whichever worktree the orchestrator's session stands in, and `EnterWorktree` on another worktree takes their write access away mid-run.
With two plans in flight only one of them runs at a time; coders, with their own isolation, are unaffected.
Resuming follows the same binding the other way round: a coder resumes only after `ExitWorktree` (keep), a tester, reviewer or critic only from inside its worktree.
Two Bazel commands in one worktree restart each other's server, so the orchestrator builds there only when no agent does, and a bench criterion gets a slot of its own.

CPU perf gate: after a merge that changes code under `src/` or `unbound/`, the orchestrator runs `python3 tools/bench/perf_gate.py check dev` on `main` in a slot of its own (no agent builds). Exit 0 passes. Exit 1 (a scope regressed past both thresholds on its mean) makes the regression the next task, like a red suite: fix forward through a coder or revert. Exit 3 (another CPU or a busy machine) is retried when the machine is quiet. A merge that is meant to move costs (a speed-up, or a deliberate new cost the plan accepts) re-records with `perf_gate.py record dev` and commits `tools/bench/baselines/dev/` in the same doc commit.
GPU perf gate: after a merge that changes `src/unbound/render/`, `src/unbound/app/offscreen_renderer.*`, `tools/scene_viewer/` or `maps/`, the orchestrator runs `python3 tools/bench/perf_gate.py check dev --render igpu`, then `--render dgpu`, on `main` outside the sandbox (it needs `/dev/dri`), in a slot of its own. Exit codes as for the CPU gate; a deliberate cost change re-records `dev-igpu` and `dev-dgpu` and commits `tools/bench/baselines/dev-igpu/` and `dev-dgpu/`.
Agents' hand-backs sometimes never arrive; the orchestrator then reads the branch and runs the gate itself instead of waiting.

## Feature branches

A runway (a series of plans that together make one feature) runs on its own branch for a day or longer, and merges into `main` once, at its end.
Several feature branches can be open at once, and the planner and orchestrator sessions that serve them change in between: whoever picks a branch up starts cold, from what the branch itself holds.

**Names.** Branch `feature/<slug>`, runway `docs/plans/PLAN-RUNWAY-<slug>.md`, worktree `.claude/worktrees/<slug>`; the runway's header names the actual branch and worktree, which is what counts when an older branch differs.
Open branches: `git branch --list 'feature/*'` and `git worktree list`; a branch's state without entering it: `git show feature/<slug>:docs/plans/PLAN-RUNWAY-<slug>.md`.

**The branch holds its own plans.** The runway and every plan of the series live and are committed on the branch only, never on `main` (an untracked copy in `main`'s checkout is a second truth that drifts).
Each plan of the series carries `Branch: feature/<slug>` under its `Status:` line.
`main`'s checkout keeps only plans that run on `main`.

**The runway is the handover.** It follows `docs/plans/PLAN-RUNWAY-TEMPLATE.md`; a cold planner or orchestrator continues the series from it alone, after the usual cold start.
The planner owns its goal, decisions, measured facts and pieces; the orchestrator owns its state sections ("Branch state", "In flight", "Resume here", "Leftovers for the cleanup plan", "Held playtest steps") and rewrites them at every merge into the branch and before it leaves the branch, then commits them on the branch.
State that lives only in a session's context or in `.handover/` is lost when the session changes.

**Planner.** Stands in the branch worktree while it plans a piece: started there (`cd .claude/worktrees/<slug> && claude --agent planner`) or switched there from `main` with `EnterWorktree` (and back with `ExitWorktree`, keep), so every file it reads is the branch's code and every probe branches from the branch's head.
It cannot create the branch or worktree: when a plan on `main` turns out feature-sized, it asks the orchestrator for them (`MAKE-BRANCH`, Session messages), or, with no orchestrator running, hands the developer a `!` command; then it enters them.
It writes plans into that worktree's `docs/plans/`; the orchestrator commits them on the branch.

**Orchestrator.** One session can serve several branches, one at a time: it enters a branch's worktree (`EnterWorktree`, or a session started there), and spawns that branch's coders from there, so they branch from the feature head (`worktree.baseRef: head`).
Testers, reviewers and critics run in the coder's worktree as on `main`; a reviewed branch merges into the feature branch with `--no-ff`, inside the feature worktree.
The lane rules hold across branches: one non-isolated agent at a time, worktrees switched only between their runs.
A `main` plan is never spawned from a feature worktree, and a feature plan never from `main`.
Knowledge docs (STATUS, `docs/status/`, MAP, KEYS, issues) are kept current on the branch at each merge into it, as on `main`; new playtest steps go into the runway's "Held playtest steps", not into `PLAYTEST.md`, until the branch end.
Merging `main` into the branch during the series is allowed unless the runway forbids it (a branch that pins its own kernel does).

**Smoke deferred.** A feature branch carries a `.smoke-deferred` file in its root from its first commit; while it is there, `tools/run_tests.sh` runs the SPIR-V check and the unit stage and skips `//:smoke` with a note.
Coders and testers still run the smoke tests they add or change by label.
The full suite with smoke runs once, at the branch end, preferably in the cloud (below); the rule on uncached runs is the same as on `main` ("Lifecycle of one feature", step 4).
On `main` the file fails `tools/run_tests.sh`, so it cannot be merged by mistake.

**Branch end.** When every piece of the runway is done, in this order, on the branch:
1. Merge `main` into the branch and run the unit gate there.
2. Reconcile the docs against `main` (orchestrator): every held playtest step and every `PLAYTEST.md` change of the branch is checked against `main`'s list.
   A step that duplicates or is superseded by one on `main` is merged or dropped; a step a machine can check is either checked now by the orchestrator (scene viewer, `scene_trace`, a headless run, a test by label) and dropped when it holds, or listed for the cleanup plan to turn into a test or scene; what remains is the human part, written to the `PLAYTEST.md` rules.
   STATUS, `docs/status/`, MAP and KEYS: no bullet twice, the version block matches the merged code.
3. The cleanup plan, always the last piece: the planner writes `PLAN-<slug>-cleanup.md` from the runway's "Leftovers for the cleanup plan" (review nits, deferred should-fix items, critic taste notes the developer accepted), the issue files the branch opened, and the step conversions from 2; usually `Pair: low`.
   Leftovers that do not fit stay or become issue files, so the branch closes clean.
   It runs through the normal loop on the branch.
4. Delete `.smoke-deferred`, commit, and run the full gate with smoke: the cloud gate (push the branch, `gh workflow run gate.yml --ref feature/<slug>`), or locally `tools/merge_gate.sh --config=quiet` when the cloud is unavailable.
   A red gate goes to a coder on the branch like a red `main`.
5. Merge into `main` on the developer's word (or on its own when the runway's "Branch end" section says so): `git merge --no-ff feature/<slug>` on `main`.
   When `main` has not moved since step 1, the merge commit's tree is the tree the cloud gate judged (the run's summary prints it): compare `git rev-parse HEAD^{tree}` and skip the local suite.
   When `main` moved, merge `main` into the branch again and rerun the gate there first.
   The CPU and GPU perf gates run on `main` as after any merge.
6. Docs commit on `main`: the held playtest steps go into `PLAYTEST.md` (cap rule applies), the runway is deleted (or trimmed to its unplanned follow-ups, which then live on `main`), the game version is cut (Game version cut), the worktree is removed and the branch deleted (When something is stuck has the commands); a tag on the branch tip first when the runway asks for one.

## Session messages

The planner and the orchestrator run as two sessions side by side.
Files carry the content; a one-line message (`SendMessage`, the other session found with `ListAgents`) only tells the other session that a file changed, so the developer does not relay it.

| Message | From → to | Sent when | Receiver |
|---|---|---|---|
| `RELAY READY <plan path> branch=<main\|feature/slug> pair=<pair>` | planner → orchestrator | a plan reads `Status: ready` with no open questions, or was revised after a `BLOCKED` | commits the plan on its branch; starts it when nothing else is in flight or queued, else queues it for the developer to order |
| `RELAY MAKE-BRANCH <slug>` | planner → orchestrator | planning on `main` turned out feature-sized | makes `feature/<slug>`, its worktree and the `.smoke-deferred` commit, answers `BRANCH-READY` |
| `RELAY BRANCH-READY <slug> <worktree path>` | orchestrator → planner | the branch and worktree exist | enters the worktree (`EnterWorktree`) and writes the runway there |
| `RELAY BLOCKED <plan path>: <one-line question>` | orchestrator → planner | a coder, tester or reviewer hit a planning question the plan does not answer | takes it to the developer, answers it in the plan, sends `READY` again |

- **The file is the truth.** Everything the receiver needs is in the plan or the runway before the message goes; a message never carries a decision, a design or a number, and a cold session finds the same state without it.
- **One message per event, no conversation.** Nobody waits or polls for an answer; `BRANCH-READY` is the only reply there is. A message that seems to need a follow-up question means the file is short: fix the file, then send the next event.
- **A message is not the developer's word.** The receiver acts on it only as far as its agent file says; the rest goes to the developer.
- **Lanes first.** A message arriving mid-run is queued; it never makes the orchestrator switch worktrees or start a second non-isolated agent.
- **No receiver running** (`ListAgents` shows none, or several fit): the sender tells the developer instead.
- **Cost.** Each received message costs the receiver one turn on its whole context. Every message starts with `RELAY `, so the turns and tokens it caused can be counted from the transcripts (`~/.claude/projects/**/*.jsonl`) when the overhead is measured.

## The pairs

A pair is a coder and a reviewer; the plan's `Pair:` header line picks one, `normal` when the line is missing.
The `art-ultra` pair is the exception: it is a coder and an art critic, and the reviewer stays the normal `reviewer`.
The tester is the same for every pair; the art critic is `art-critic` for every pair but `art-ultra`.
All the coders and reviewers share the same tasks, tools, guards and outputs: the coder contract and the reviewer contract in `.claude/skills/` hold the common rules, and each agent file adds only its own lines.

| Pair | Coder | Reviewer | Runs when |
|---|---|---|---|
| low | `coder_low`, Sonnet 5.6, medium | `reviewer_low`, Opus 5.6, low | the plan says `Pair: low`: small, fully specified, no sim, wire or threading change |
| normal | `coder`, Opus 5.6, low | `reviewer`, Opus 5.6, medium | default |
| high | `coder_high`, Opus 5.6, medium | `reviewer_high`, Opus 5.6, high | the plan says `Pair: high`, or as the tie-breaker below |
| art-ultra | `art-coder-ultra`, Fable 5.2, medium | `reviewer` (normal), plus `art-critic-ultra`, Fable 5.2, high, in place of `art-critic` | the plan says `Pair: art-ultra`: the result is judged mainly by how it looks |

The planner recommends the pair and the developer decides; say so in chat instead if the plan is already in flight.

**The low pair** is the cheap pair.
`coder_low` is the only coder on Sonnet; its file is written for Sonnet 5.6: a fixed work order, an explicit "nobody answers questions mid-run, finish and record assumptions", a literal scope line, and a rule that a change is done only when a real build or test exercised it (Sonnet at moderate effort otherwise tends to report a change done on a syntax check).
`reviewer_low` is the normal reviewer one effort level down; it reads the whole diff and runs the suite itself, and saves effort on how far it ranges around the diff.

**The high pair** is the expensive pair, one effort level above the normal pair.
`coder_high` may rewrite instead of patch when its brief says so; `reviewer_high` grounds every finding in this session's diff and command output rather than in earlier rounds' descriptions, and in the tie-breaker writes a fixed-shape brief so the coder can act on it without the review conversation.

**The art-ultra pair** puts the strongest model on both ends of a picture.
`art-coder-ultra` follows the coder contract and adds a reading list of the art documents, the two presentation modes and the 720p rule, and it reports which cameras show each visible change.
`art-critic-ultra` has the art critic's inputs, criteria and output unchanged, at a higher effort.
The code review is not part of what the pair changes, so a plan with this pair is reviewed by `reviewer`; a tie-breaker on such a plan runs the high pair like any other.

**Tie-breaker.**
When the two fix rounds of any pair end in an impasse (the branch is still not mergeable and coder and reviewer disagree on what is wrong:
findings answered with reasons instead of fixes, or the same finding returning reworded), the orchestrator does not start a third round.
It spawns `reviewer_high` in the worktree with the plan, the merge base and both rounds' findings and replies.
That review ends with a "Brief for coder_high":
what the branch has to do and does not, what is sound and stays, whether the changed code is patched or rewritten and why, and the acceptance criteria the result is judged by.
A complete rewrite of the plan's code is an ordinary outcome here.
`coder_high` then continues the same branch from that brief (new commits; no reset or rebase), and the tester and `reviewer_high` run once more.
If that is still not mergeable the orchestrator stops and puts it to you.
The tie-breaker is one run, not a new budget of rounds, and the merge summary says it was used.

## The two critics

Both read only and report to you through the orchestrator.

**Art critic** (`art-critic`, Opus 5.6; `art-critic-ultra`, Fable 5.2 at high effort, for a plan with `Pair: art-ultra`, same job).
The code reviewer no longer judges: too much questionable rendering was greenlit on the strength of code.
The art critic looks at screenshots only, after the reviewer, and four things: clarity (nothing clutters, text legible, every asset at a glance), rendering artifacts (gaps, clipping, z-fighting,, popping), fidelity to the Tribes lineage and the unbound vision(rolling hills, clean futuristic structures, faction color roles and, and whether a visual survives both the coming cinematic mode and competitive mode with player-chosen outlines and grid lines), and, for ported from Tribes 1/2/Ascend, scale, orientation and base placement the originals.
Its knowledge base is `docs/background/` (setting, suits, factions), `guidance/` (hud, menus), the color-handling backlog draft and `TARGET.md`;
cinematic/competitive vision is carried in the agent file as an interim you write it into `guidance/` or `TARGET.md`, then the agent file should there instead.

Pictures come from the orchestrator: it builds `//tools/scene_viewer` in the, runs it outside the sandbox (no display inside) and hands over one of PNGs with the scene scripts; the script switches the HUD or a on when the plan touches them.
Shots are 1280x720, where game detail has to read; only HUD and menu scenes are also shot at 1920x1080, because their placement depends on the resolution.
The orchestrator writes shots, scene scripts and its other temporary files under `generated/` (gitignored, inside the sandbox, visible in the IDE), never `/tmp`; screenshots land in `generated/sv/<slug>/` of the main checkout, also when they are shot from a worktree.
Your own in-game screenshots (PrintScreen `screenshots/`) join the batch when you have some.
The critic may one extra batch.
(PNG output and HUD/menus in the viewer are the items `add-png-screenshots` and `add-hud-and-menus-to-scene-viewer`)
For ported maps it searches the web for screenshots and overviews of the original and keeps what it used `screenshots/reference/<map>/` with a `SOURCES.txt`; that directory is and never redistributed.
Its blockers are must-fix findings on par the reviewer's; taste-level findings reach you in the merge summary.

**Debt critic** (`debt-critic`, Opus 5.6).
A bookkeeping audit the spawns on your request, and offers at the start of a session when the last run is older than two weeks.
It reads `docs/issues/`, `PLAYTEST.md`, the plans and backlog, the git log since the last, and answers three questions, at most five items each: what is overdue(unconfirmed playtest steps older than three weeks, steps a test now asserts or whose setup no longer runs, deferred decisions with no follow-up, stalled), what was decided without a decision (numbers or behaviors nothing in `guidance/` or the docs backs, deferrals that later plans built on), and which findings should become one backlog item (a draft title, the entries absorbs, the decision you have to take first).
Backlog remains yours to; the orchestrator only re-dates playtest steps, cross-references issues, files accepted clusters as issues and tells you the rest.

## Probes

A probe is a throwaway measurement a plan rests on: a reach or clearance over real poses, a rule's outcome on a built tree, a search premise.
The planner cannot build or write code, so it spawns the `prober` (`Agent(prober)` is the one subagent its tools allow) and gets the numbers back in the same session.

- **The planner writes the code, the prober runs it.** Nobody reviews a probe and its numbers go straight into a plan, so the prober applies the brief's files verbatim, fixes only what stops them compiling, and stops and reports when a fix could move a number. Every brief carries a sanity line that reproduces a known value; a failed or missing one keeps the result out of the plan.
- **Nothing persists but the artefacts.** The prober works in a worktree of the planner's `HEAD`, never stages or commits, and writes `output.txt`, `probe.patch` (the whole probe as one patch against `BASE`) and `BASE` to `probes/<slug>-<n>/` of the main checkout. It ends with `bazel clean --expunge` and reverses its patch, so neither the worktree nor its output base outlives the run. `probes/` is git-ignored and Bazel-ignored: nothing under it is built in the main checkout; to rebuild a probe, apply its `probe.patch` in a worktree.
- **Rounds carry state as a patch.** A rule tried on a scratch tree over several rounds is not a long-lived branch: round n+1 applies round n's `probe.patch` as its base and saves a cumulative one.
- **Plans cite, not carry.** A plan quotes a probe's results, its `probes/` path and `BASE`; the probe source stays out of the plan, because every coder reads every line of it. A function meant to become the implementation is quoted alone.
- The planner names the question and the expected run time to you before spawning; with two coders building, a probe is a third Bazel server.

The orchestrator may spawn the prober the same way for a plan that still carries a probe to run.

## Running it

Use the CLI inside the VS Code integrated terminal: the CLI has every comman the `!` shell shortcut, VS Code shows the diffs and lets you open a worktree folder as a second workspace.
Sessions are shared between the two, so`claude --resume` picks up either.

- Start: `claude --agent orchestrator` (or `--agent planner`) from the repo root.
  The agent file sets model and effort; `/model` and `/effort` still work for the session.
- Permissions: `.claude/settings.json` pre-approves `bazel`, read-only `git`, `git add/commit`, `git merge --no-ff` and the read tools, and denies changes to main `git push`, `git rebase`, `git reset --hard` and `git commit --amend`: the orchestrator may merge, never rewrite.
  Coder and tester run in `acceptEdits`; your own session runs in whatever mode you start it in.
- Bazel in worktrees: each worktree has its own output base and Bazel server, so removing a worktree includes `bazel clean --expunge` in it.
  `.bazelrc` sets `--disk_cache` to a shared directory  under `~/.cache/bazel`, so a worktree's first build reuses compiled objects and takes seconds to a minute.
  Build time is set by how many targets a change invalidates, which is why plans carry a "Blast radius" and are split by where the change lands.
  Baked maps are build products and come with `bazel build`.
- Agent output: every agent calls Bazel and `tools/run_tests.sh` with `--config=quiet` (`.bazelrc`: no progress, errors and failing tests' logs only, terse summary), reads files by range after a `grep -n`, and sends long script output (searches, sweeps, tables) to a file under `.handover/` and reads only the rows it needs.
  A tool result stays in an agent's context for the rest of its run and is paid for on every later turn; these rules are in the coder and reviewer contracts.
  So is every extra turn: agents batch independent tool calls into one turn, and a coder past about 400k tokens of context hands over at its next commit.
- Prompt cache: the main session's cache lasts an hour, a subagent's five minutes by default.
  `coder` and `coder_high` set `experimental.cacheTtl: 1h` in their frontmatter, since their fix rounds and long builds idle past five minutes; the other agents stay on the default, where an hour's write price does not pay back.
- Map editor: after a merge that touches `maps/tools/editor/`, `serve/map_editor_api` or the editor tab of the configure page, run `python3 maps/tools/editor_check/check.py` outside the command sandbox (`bazel build //src/unbound/app:main //src/unbound/world:map_compile` first; about a minute; exit 0 and `0 failed`).
- Spend: `/usage` shows the plan's usage and each subagent type's share; `scripts/usage_gauge.py` prints an advisory figure from local transcripts when run by hand.
  Both are proxies, not gates.

## Cloud gate and releases (GitHub Actions)

The repository is public, so GitHub-hosted runners cost nothing: 4 vCPU, 16 GB RAM, a 6-hour job limit, 10 GB of Actions cache per repository.
Both workflows build in the same environment as `tools/docker/run.sh` where they can.

- `.github/workflows/gate.yml` runs `tools/merge_gate.sh` (the whole merge gate, smoke included, with every test timeout doubled for the slower cores) in the dev image.
  It runs on every push to `main`, which also saves the Bazel disk cache that every branch restores (a branch can read `main`'s caches, never another branch's), and on demand: `gh workflow run gate.yml --ref feature/<slug>` (`-f stage=smoke` for `//:smoke` alone).
  Watch it with `gh run list --workflow gate.yml --branch feature/<slug> --limit 1`, then `gh run watch <id> --exit-status` (in the background) and, when red, `gh run view <id> --log-failed`; failed tests' logs are the run's artifact `gate-logs`.
  The job summary lists each gate's PASS/FAIL line and the tree id it judged.
  The repository variable `UNBOUND_GATE_RUNNER` moves the job to another runner label (a self-hosted machine keeps its cache in the docker volume instead).
- `.github/workflows/release.yml` builds the packages and uploads them to a draft release: Linux client and server tarballs, the classic map packs and the raw map source zips through `tools/package-linux.sh`, the Windows zip through `tools/windows/build.ps1 -Package` with LLVM 21 installed on the runner.
  `gh workflow run release.yml --ref <ref> -f tag=<name> -f map_set=all|playtest`, or push a tag `release-*` (every map) or `playtest-*` (`--config=playtest`).
  Publishing the draft is the developer's step: a published release of a public repository is public.
- What a session needs: the `gh` CLI, logged in (`gh auth login`); pushing a feature branch (`git push origin feature/<slug>`, never `main`) and `gh` run outside the sandbox, or with `api.github.com` and `~/.config/gh` allowed in its settings.
  Workflow changes reach `workflow_dispatch` only once they are on GitHub's `main`, which only the developer pushes.
  A branch forked before a workflow change has it after step 1 of the branch end.
- When the cloud is unavailable (no `gh`, no network, the workflow broken), the same gate runs locally: `tools/merge_gate.sh --config=quiet` with `UNBOUND_SMOKE=1` on a branch that still carries `.smoke-deferred`.

## Crash survival

Sessions can end mid-tool-call.
Two rules keep that cheap, and every agent carries them:

- Order edits so the tree is always buildable: include, BUILD dep, declaration  first; the code that uses them second.
Small commits on the worktree branch.
- Journal at milestones into `.handover/<slug>.md` (gitignored, per checkout)  when something expensive to re-derive is established.
The orchestrator folds journals into `STATUS.md`, `docs/status/` / issue files when the work lands and deletes them.
  Journals go stale when several agents share a tree: verify a claim before  acting on it.

## When something is stuck

- Orphaned worktree: `git worktree list`, then (outside the sandbox) `git worktree remove <path>`, `git update-ref -d refs/heads/worktree-<name>`.
A locked worktree needs `git worktree unlock <path>` first.
Deleting the ref with `update-ref` instead of `git branch -d` keeps git from rewriting `.git/config`, which the sandbox guards.
- `.git/config.lock`: an empty read-only file there is the sandbox's placeholder guarding `.git/config`; it is expected, and left in place.
- Red `main` after a merge: the orchestrator's first task is to fix forward or  revert the merge (`git revert -m 1 <merge-commit>`), before any new plan.
- A guard blocks something legitimate: the agent reports it in its final  message; adjust the regex in the agent's frontmatter rather than routing  around the guard.

## Changing models

Edit the `model:` and `effort:` lines in `.claude/agents/<role>.md`.
Every role runs on Opus 5.6 (`claude-opus-5-6`) except `coder_low` and `prober`, which run on Sonnet 5.6 (`claude-sonnet-5-6`), and `art-coder-ultra` and `art-critic-ultra`, which run on Fable 5.2 (`claude-fable-5-2`).
Effort is the lever between roles: high for orchestrator, planner and reviewer_high; medium for reviewer, coder_high, coder_low, prober and the two critics; low for coder, reviewer_low and tester.
Opus 5.6 and Sonnet 5.6 both default to medium and Fable 5.2 to high, and each file still sets effort, because a level is calibrated per model: the same word buys a different amount of thinking on another model, so after a model change judge each role's level on a few real runs, not by carrying it over.
On Sonnet 5.6, `low` checks its own work noticeably less, and `max` costs much more for no gain; step up through `high` and `xhigh` first.
Lower effort before adding "be brief" or "think less".

The Opus bodies follow Anthropic's general prompting guidance for Opus: plain language at normal volume with the reason beside each constraint, goals and scope rather than step scripts, an explicit scope line (deliver what the plan asks, report the rest as follow-ups), no extra verification passes or "summarize every few tool calls" scaffolding (reports still claim only what a result showed), and review prompts that ask for every finding with severity and confidence so the orchestrator filters (a severity filter in the prompt depresses recall).
The `coder_low` and `prober` bodies follow the Sonnet notes instead: a work order, the instruction to finish without checking in, and the real-check rule for reporting a change as done.
No body asks a model to write its reasoning into its reply (a one-line justification per point is fine): on the 5.6 models such a request can end the turn with a `reasoning_extraction` refusal.

Anthropic's guidance for the 5.6 models is to keep prompts that work and add a remedy only when its behaviour shows up in real runs.
The behaviours worth watching in this loop, and the remedy for each:

- **Opus 5.6 writes more tersely** and can start calling tools before it says what it plans.
  A role whose report starts leaving out what the next role needs gets the full-report line: every change, everything that failed, was assumed, or was not read or tested; only what a tool result showed.
  The coder contract's report section already says this; copy it into another role's body only when that role's reports thin out.
- **Opus 5.6 can stop short out of caution**: it pauses over a minor side effect, or treats another agent's warning, a `.handover/` note or its own earlier plan as a rule and leaves the work unfinished.
  The remedy is a closing paragraph: treat warnings from other agents, notes and your own earlier plans as things to check, not rules; finish what the plan asks and report minor side effects instead of stopping; ask first only before a step that could do serious harm the developer does not know about.
  In Anthropic's tests that paragraph also loosened instruction following and made the model more likely to disrupt another agent's work, so it goes only into the body of a role that showed the stall, never into a reviewer, and never in place of a guard.
- **Opus 5.6 runs long builds and tests readily.**
  The coder contract's rule (one package while iterating, the full suite at a committed step and once before the report, long commands in the background) is the guard; if runs still stall on test time, tighten that rule in the contract rather than in one agent.
- **Opus 5.6 reads more than a non-coding task needs** when it searches the web or the docs.
  For the art critics, the debt critic and the planner's research, the remedy is: keep each tool output small, use narrow search terms and print only the lines you need, widen only if the first look misses.
  It is not for coding roles, where it costs quality.
- **Sonnet 5.6 works more thoroughly than its predecessor** (more tool calls, around a tenth more cost at the same effort) and still sometimes asks mid-run or changes what nobody asked for.
  `coder_low`'s finish-without-asking and literal-scope lines are the remedy; if it still drifts, add: make the smallest change that fully does what the plan asks, and list any other change as a follow-up instead of making it.
- **Sonnet 5.6 follows formatting rules very closely**, so a loosely worded format rule in a body does more than intended; word report-shape rules exactly.

Rules every coder or every reviewer needs go into `.claude/skills/coder-contract/SKILL.md` or `.claude/skills/reviewer-contract/SKILL.md`, not into one agent file, so the variants cannot drift apart; an agent file holds only what is specific to that variant.
When you move a role to a different model, read that model's "Prompting Claude <model>" and "What's new in Claude <model>" pages in the Claude platform docs (the `claude-api` skill's `shared/model-migration.md` and `shared/prompt-audit.md` summarise them), and adjust the body.

## The Doxygen round trip (by design)

The tester may read headers only, so the header's Doxygen is the whole contract.
When a plan names a behavior the header does not promise, the tester does not take it from the plan's Design section; it reports a **contract gap** (and lists anything it **pinned from outside the header**).
The reviewer confirms or rejects each gap and looks for the defect the missing sentence hides.
Confirmed gaps go to the coder as must-fix header work with fix round 1, and the tester pins the new sentences in a short follow-up.
A round that only closes gaps does not count against the two-round budget.
This back-and-forth is the mechanism that keeps the headers good enough to test from; it found real defects (an event gated on `removed > 0` that let a zero-energy carrier keep the flag), so it is not to be shortened by letting the tester read more.

When a behavior change forces the coder to rewrite existing suites, the coder lists them; the tester audits them against the headers before adding its own, and the reviewer verifies them as contract tests.

The path guards on the tester and the coder are nudges, not boundaries (a shell variable gets past the Bash guard).
The discipline rests on the agent files.

## Knowledge conventions

Code comments and the knowledge docs (STATUS and `docs/status/`, MAP, KEYS, PLAYTEST, issues) describe the project as it is and the work ahead, never how it got here; git holds history.
No plan names, dates, run-log ids, commit hashes, reviewer/developer attributions or references to the design CSVs in code comments.
`python3 scripts/check_docs_refs.py --check` enforces it and is part of the merge gate beside `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` (a new edge needs a rule line with a comment saying why, in the same branch); `--orphans` lists issues no code links to; it also checks `docs/PLAYTEST.md` (`scripts/playtest_check.py`), and `--playtest PATH` runs only that pass on any file.
Plans and `docs/reports/` may still name things by plan; code may not.

**Issues**: one file per open issue, `docs/issues/<sev>-<YY-MM-DD>-<NN>-<slug>.md`.
- sev: crit = crash, hang, data loss, desync or determinism break, network-reachable security hole, red build or test, unplayable feature; high = wrong behaviour in normal play, netcode correctness, broken feature or tool, a header contract that lies; low = minor defect, edge case, missing test or Doxygen, tech debt with a concrete cost, accepted TODO; nit = cosmetic, wording, naming.
- `YY-MM-DD` is the day it is filed; `NN` two digits, the next free number for that date (`ls docs/issues/*-YY-MM-DD-*`).
  The ID is `<YY-MM-DD>-<NN>` without the severity, so re-rating is a rename that breaks no link.
- Body: `# <title>`, `Area: ...`, `Where: <paths/symbols>`, then present tense what is wrong and how one knows it is done.
- Closed issues are deleted, never marked closed.
- Code links: `/// \todo ISSUE <id> <title>` in the symbol's Doxygen block (C++), `// ISSUE <id> ...` above a statement, `# ISSUE <id> ...` in Python, shell and BUILD.
  The branch that deletes an issue file removes every link to it; `check_docs_refs.py` fails on a dangling link.
  A coder fixing an issue its plan names deletes the file and its links in its own branch.
  The orchestrator files new issues (review leftovers, should-fix items deferred at merge, playtest failures) and adds the code link in the same commit.
  A reviewer finding that becomes deferred work is an issue file, not a note in STATUS or a plan.
- Cold start: MAP.md, STATUS.md, the `docs/status/<area>.md` files for the areas the task touches, then the issues relevant to the task (`ls docs/issues`, `grep -l` by area or path, `grep -rn 'ISSUE <id>'`).
  Nobody reads all issues.

**STATUS.md** is a cold-start handover for agents, not a journal: what each feature does, where it lives, the invariants that bite, the version pins.
It is an index everyone reads whole (hard cap 30 KB): build and run, versions, constraints, and a few lines per feature area naming its detail file `docs/status/<area>.md`, which holds the area's full state and is read only by agents touching that area (same rules, no size cap per file, but split an area file that passes about 15 KB).
A behaviour change rewrites the bullet in the area file, and the STATUS summary only when it no longer holds; a new area gets a file and an index entry.
When a merge changes behaviour, rewrite the affected bullet in place; never append a dated or per-plan entry.

**PLAYTEST.md** is a lean checklist with step IDs `P-<AREA>-<NN>`; you report by ID.
A confirmed step is deleted, never struck through; a failed step becomes an issue file and the step is deleted or rewritten.
Human playtest time is the scarcest resource in the loop, so the list holds only what a human must see, and few enough steps that a session can clear a section.
- **Only what no machine can check.** A step is for feel, taste, tuning, real hardware, a real network link or audio perception. A criterion that a unit or loopback test asserts, that a `scene_trace` run can check, that the art critic judged on a scene batch at merge, or that a bench threshold guards gets no step. When part of a check is automatable, the step keeps only the human part, often one line ("in motion, at 60 Hz: no pop").
- **Absolute expectations.** Correct, wrong and over-corrected are stated in absolute terms (heights, speeds, shares, what is on screen). Never "as before", "than before" or "on the previous build": nobody can compare against a build that is gone.
- **Decisions are not steps.** "Judge whether", "acceptable?", "Decide: ..." questions become a `Decide: ...` issue, or a `guidance/under-playtest-*.md` file when the game keeps the change meanwhile. A step may point at it ("judge for ISSUE <id>") but is not where the question lives.
- **Setup that runs.** Every step sits under its own area's heading with all its bullets directly below it. Its setup names maps the game loads that way (internal maps through `/dev_test_map`, not `/force map`), keys as `KEYS.md` lists them, chat commands as the game parses them, and fixture files that exist on a fresh checkout. `check_docs_refs.py --check` checks this half mechanically (headings, step and issue references, paths, maps, chat commands, keys) together with the relative wordings above; a merge whose docs commit leaves a finding fails the gate.
- **A merge retires what it replaces.** A merge that replaces a part, renames a key, command, map or file, re-tunes a number or closes an issue greps `PLAYTEST.md` for the old name, the old number, the issue ID and the step IDs it touches, and rewrites or deletes those steps in the same docs commit. A new step on a feature first deletes the older steps it supersedes.
- **No net growth.** The target is at most 150 open steps. While the list is longer, a merge adds no more steps than it retires or converts, and the merge report gives the open-step count.
- **Steps move to machines.** When an automation route exists for a step (a `scene_trace` expectation, a scene batch for the critic, a loopback or browser test, a bench threshold), the step is converted into that test or scene in a plan and deleted. While the tools are being built, `docs/plans/PLAN-RUNWAY-playtest-automation.md` tracks which route serves which steps.
- **Steps expire.** A step that nobody has confirmed for three weeks is put to you by the debt critic: confirm, drop, or turn it into a `Decide:` issue.

**`guidance/`** holds the human-owned design CSVs and `guidance/deviation-<slug>.md`, one per accepted deviation of the game from a CSV:
`# <title>` / `CSV: <file> — "<row>"` / `Code: <what the game does instead>; where: <paths>` / `Why: ...` / `Confirmed by the developer: yes|no`.
A deviation still awaiting your decision is a `Decide: ...` issue, not a deviation file.
The orchestrator writes deviation files only on your word (or when migrating ones marked "Confirmed: no"); the CSVs stay human-owned.
`guidance/under-playtest-<slug>.md` parks a small change or a likely deviation that is not finally decided: the game keeps it while playtests judge it, and it is neither a defect nor a `Decide: ...` issue.
Same shape as a deviation, with `Playtest: <what is being judged>` in place of the confirmation line.
It ends as a deviation file, or by the game following the CSV, and the file is deleted either way.
The planner checks `guidance/deviation-*.md` and `guidance/under-playtest-*.md` for every CSV row a plan touches; an under-playtest file is not binding, so a plan may change it, and says so.

## Update checklist

After every merge the orchestrator reports one line per owned artefact as "touched" or "unchanged: reason": STATUS (affected bullets rewritten in place), issues (leftovers filed with code links; closed ones deleted), PLAYTEST, KEYS, MAP, plan file, worktree and branch, journals.
MAP is prompted mechanically from the merge's added, moved and deleted headers.

## Game version cut

The game version (`unbound/common/game_version.hpp`, format YYCWA: `date +%g%V` plus a letter A, B, ... for the week's releases) is cut only at the end of a plan series or feature branch, never at an in-between merge.
At a series end the orchestrator appends a row to `k_game_versions` (version, both `kernel_identity_test` hashes, `k_snapshot_format_version`) only if one of these differs from the newest row: the two kernel hashes, the snapshot format version, the replay header or record layout (`replay_codec.cpp`, `replay_format.hpp` changed since that row), or a net message layout (`net/messages.cpp` or `net/game_events.cpp` changed since that row).
A series that changed none of these keeps the version.
In mid-series `main` keeps the newest row's name even after a sim merge re-pinned the hashes; the snapshot byte and the HUD commit tell such builds apart.

