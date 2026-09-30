# Orchestration

How this repo is developed with agents, who owns which file, and how to run it.
The agent definitions themselves live in `.claude/agents/`; this page is the
human-facing description and the place to change the setup deliberately.

## Roles

| Role | Model / effort | Runs as | May write | Enforced by |
|---|---|---|---|---|
| planner | Opus 5.5, high | main session with the developer (`claude --agent planner`) | `docs/plans/PLAN-*.md` | path guard hook, read-only Bash guard |
| orchestrator | Opus 5.5, high | main session with the developer (`claude --agent orchestrator`) | `docs/STATUS.md`, `ISSUES.md`, `PLAYTEST.md`, `KEYS.md`, `MAP.md`, plan lifecycle, `.handover/`; merges into `main` on its own once tests and review pass | instruction; history rewrites denied in `.claude/settings.json` |
| coder | Opus 5.5, low | subagent, own worktree and branch, `acceptEdits` | code, BUILD files, existing tests only to follow an API change, `.handover/` | worktree isolation, path guard (no `docs/`, `csvs/`, `configs/active.cfg`, map sources; `configs/default.*.cfg` allowed since 2026-09-03) |
| tester | Opus 5.5, low | subagent in the coder's worktree, `acceptEdits` | `*_test.cc`, `*_test.py`, `BUILD.bazel`, `.handover/` | path guard; Read/Grep/Bash guards keep `.cpp` files out of view |
| reviewer | Opus 5.5, medium | subagent in the coder's worktree | nothing | Write/Edit disallowed, read-only Bash guard |
| coder_high | Opus 5.5, medium | as coder, but only on request or as tie-breaker (since 2026-09-15); the orchestrator passes `isolation: worktree` for a fresh run, none for a tie-breaker on an existing branch | as coder | same guards as coder |
| reviewer_high | Opus 5.5, high | as reviewer, but only on request or as tie-breaker; writes the brief coder_high works from | nothing | same guards as reviewer |
| art-critic | Opus 5.5, medium | subagent in the coder's worktree, after the reviewer, only when the plan changes what a player sees | nothing in the repo; reference images under `screenshots/reference/` (gitignored) | Write/Edit disallowed, Bash guard against mutating git and deleting source directories |
| debt-critic | Opus 5.5, medium | subagent from the main session, on request or offered at session start when the last run is over two weeks old | nothing | Write/Edit disallowed, read-only Bash guard |

Human-owned, never written by any agent: `docs/TARGET.md`, `docs/backlog/`,
`csvs/`. Nobody pushes; `git push` is denied in `.claude/settings.json`.

The guards are `.claude/hooks/guard-paths.sh` and `guard-bash.sh`, wired as
`PreToolUse` hooks in each agent's frontmatter. They block the ordinary ways of
doing the wrong thing and tell the agent why; they are not a security boundary.

## Lifecycle of one feature

1. You write a rough draft into `docs/backlog/<slug>.md`.
2. `claude --agent planner`: together you refine it into
   `docs/plans/PLAN-<slug>.md` following `PLAN-TEMPLATE.md`, until
   `Status: ready` with no open questions. The plan carries the public API
   sketch with Doxygen and the test contract; that is what makes the coder and
   the tester independent of the conversation.
3. `claude --agent orchestrator`: it asks which ready plan to run, spawns the
   coder into a fresh worktree (`.claude/worktrees/<name>`, branch
   `worktree-<name>`, branched from your current local `main`), then enters that
   worktree to run the tester, the reviewer and, when the plan changes what a
   player sees, the art critic on a screenshot batch. Must-fix findings go back
   to the same coder, at most two rounds. If those two rounds end in an impasse
   it runs the high pair once as a tie-breaker (below); otherwise, or if that
   also fails, it escalates to you.
4. Merge: since 2026-09-03 the orchestrator merges without asking, as soon as
   the tests are green and the review verdict is mergeable, and fixes the rest
   on the way (open should-fix items go to `ISSUES.md` or the next coder round
   on `main`). That is the throughput rule: merge early, minimise interaction.
   It will not merge while `main` has uncommitted changes of yours. It merges
   with `--no-ff`, runs `tools/run_tests.sh` and `python3 scripts/unused_deps.py --check` on `main`, writes the docs back,
   removes the worktree and branch, and reports what landed and what to
   playtest. It never rewrites history: no rebase, amend, reset or force
   anywhere; a bad merge is reverted with a new commit.
5. You playtest on `main` whenever you like; the agents never touch `main`'s
   working tree except for that merge. Report findings to the orchestrator in
   chat, by `PLAYTEST.md` step number where one exists. It files defects into
   `ISSUES.md`, strikes confirmed steps, and hands feature ideas back to you for
   the backlog.

Two coders can run in parallel on plans with disjoint file sets; the
orchestrator says so in each brief. More than two is not worth the Bazel cost.

## The high pair

Added 2026-09-15. `coder_high` (Opus 5.5, medium effort) and `reviewer_high`
(Opus 5.5, high effort) have exactly the tasks, tools, guards and outputs of
`coder` and `reviewer`; since 2026-09-22 all roles run on Opus 5.5, so the pair
differs from the normal pair in effort (one level up each), in a few lines of
prompt, and in when they run. They are the expensive pair and run in
exactly two cases:

1. **You ask for it.** A plan whose header says `High pair: yes` runs with
   `coder_high` and `reviewer_high` in place of `coder` and `reviewer` from the
   start; tester and art critic are unchanged. Say so in chat instead if the
   plan is already in flight.
2. **Tie-breaker.** When the two normal fix rounds end in an impasse (the
   branch is still not mergeable and coder and reviewer disagree on what is
   wrong: findings answered with reasons instead of fixes, or the same finding
   returning reworded), the orchestrator does not start a third normal round.
   It spawns `reviewer_high` in the worktree with the plan, the merge base and
   both rounds' findings and replies. That review ends with a "Brief for
   coder_high": what the branch has to do and does not, what is sound and
   stays, whether the changed code is patched or rewritten and why, and the
   acceptance criteria the result is judged by. A complete rewrite of the
   plan's code is an ordinary outcome here. `coder_high` then continues the
   same branch from that brief (new commits; no reset or rebase), and the
   tester and `reviewer_high` run once more. If that is still not mergeable
   the orchestrator stops and puts it to you. The tie-breaker is one run, not
   a new budget of rounds, and the merge summary says it was used.

The prompt differences that remain: `coder_high` carries an explicit "only
what the plan or the brief calls for" line against over-engineering and states
the rewrite permission as scope rather than as a step list. `reviewer_high`
states goal and boundaries up front instead of a checklist, puts the verdict
first, grounds every finding in the diff and command output of this session
rather than in the earlier rounds' descriptions, and ends with a fixed-shape
brief so the coder can act on it without the review conversation.

## The two critics

Added 2026-09-05. Both read only and report to you through the orchestrator.

**Art critic** (`art-critic`, Opus 5.5). The code reviewer no longer judges
pictures: too much questionable rendering was greenlit on the strength of
clean code. The art critic looks at screenshots only, after the reviewer, and
judges four things: clarity (nothing clutters, text legible, every asset
identifiable at a glance), rendering artifacts (gaps, clipping, z-fighting,
seams, popping), fidelity to the Tribes lineage and the unbound vision
(rolling hills, clean futuristic structures, faction colour roles and
silhouettes, and whether a visual survives both the coming cinematic mode and
the competitive mode with player-chosen outlines and grid lines), and, for
maps ported from Tribes 1/2/Ascend, scale, orientation and base placement
against the originals. Its knowledge base is `csvs/` (the artwork prompt
draft, fluff, hud, menus), the colour-handling backlog draft and `TARGET.md`;
the cinematic/competitive vision is carried in the agent file as an interim
until you write it into `csvs/` or `TARGET.md`, then the agent file should
point there instead.

Pictures come from the orchestrator: it builds `//tools/scene_viewer` in the
worktree, runs it outside the sandbox (no display inside) and hands over one
directory of PNGs with the scene scripts; the script switches the HUD or a
menu on when the plan touches them. Your own in-game screenshots (PrintScreen
writes `screenshots/`) join the batch when you have some. The critic may
request one extra batch. (PNG output and HUD/menus in the viewer are the
backlog items `add-png-screenshots` and `add-hud-and-menus-to-scene-viewer`,
first in the queue as of 2026-09-05; until they land the orchestrator converts
BMPs with `magick` and asks you for HUD and menu screenshots.) For ported maps it searches the
web for screenshots and overviews of the original and keeps what it used
under `screenshots/reference/<map>/` with a `SOURCES.txt`; that directory is
gitignored and never redistributed. Its blockers are must-fix findings on par
with the reviewer's; taste-level findings reach you in the merge summary.

**Debt critic** (`debt-critic`, Opus 5.5). A bookkeeping audit the
orchestrator spawns on your request, and offers at the start of a session when
the last run recorded in `ISSUES.md` is older than two weeks. It reads
`ISSUES.md`, `PLAYTEST.md`, the plans and backlog, the git log since the last
run, and answers three questions, at most five items each: what is overdue
(unconfirmed playtest steps, deferred decisions with no follow-up, stalled
plans), what was decided without a decision (numbers or behaviours nothing in
`csvs/` or the docs backs, deferrals that later plans built on), and which
related findings should become one backlog item (a draft title, the entries
it absorbs, the decision you have to take first). Backlog remains yours to
write; the orchestrator only re-dates playtest steps, cross-references issues,
and records the run and your accept/dismiss under "Debt critic" in
`ISSUES.md`.

## Running it

Use the CLI inside the VS Code integrated terminal: the CLI has every command
and the `!` shell shortcut, VS Code shows the diffs and lets you open a worktree
folder as a second workspace. Sessions are shared between the two, so
`claude --resume` picks up either.

- Start: `claude --agent orchestrator` (or `--agent planner`) from the repo
  root. The agent file sets model and effort; `/model` and `/effort` still work
  for the session.
- Permissions: `.claude/settings.json` pre-approves `bazel`, read-only `git`,
  `git add/commit`, `git merge --no-ff` and the read tools, and denies
  `git push`, `git rebase`, `git reset --hard` and `git commit --amend`: the
  orchestrator may merge, never rewrite. Coder and tester run in
  `acceptEdits`; your own session runs in whatever mode you start it in.
- Bazel in worktrees: each worktree has its own output base, so the first build
  there is a full build. `.bazelrc` sets `--disk_cache` to a shared directory
  under `~/.cache/bazel`, so later worktrees reuse compiled objects. Baked maps
  are build products and come with `bazel build`.
- Spend: `scripts/usage_gauge.py` (the `PostToolUse` hook in
  `.claude/settings.local.json`) prints an advisory figure from local
  transcripts. It is a proxy, not a gate.

## Crash survival

Sessions can end mid-tool-call. Two rules keep that cheap, and every agent
carries them:

- Order edits so the tree is always buildable: include, BUILD dep, declaration
  first; the code that uses them second. Small commits on the worktree branch.
- Journal at milestones into `.handover/<slug>.md` (gitignored, per checkout)
  when something expensive to re-derive is established. The orchestrator folds
  journals into `STATUS.md` / `ISSUES.md` when the work lands and deletes them.
  Journals go stale when several agents share a tree: verify a claim before
  acting on it.

## When something is stuck

- Orphaned worktree: `git worktree list`, then `git worktree remove <path>`, `git branch -D
  worktree-<name>`. A locked worktree needs `git worktree unlock <path>` first.
- Red `main` after a merge: the orchestrator's first task is to fix forward or
  revert the merge (`git revert -m 1 <merge-commit>`), before any new plan.
- A guard blocks something legitimate: the agent reports it in its final
  message; adjust the regex in the agent's frontmatter rather than routing
  around the guard.

## Changing models

Edit the `model:` and `effort:` lines in `.claude/agents/<role>.md`. Since
2026-09-22 every role runs on Opus 5.5 (`claude-opus-5-5`); effort is the lever
between roles: high for orchestrator, planner and reviewer_high; medium for
reviewer, coder_high and the two critics; low for coder and tester. Opus 5.5
thinks always and its API default effort is medium, so each file sets effort
explicitly. The bodies follow Anthropic's prompting guidance for Opus 5.5: plain
instructions at normal volume with the reason beside each constraint, goals and
criteria rather than step scripts, an explicit scope line (deliver what the plan
asks, report the rest as follow-ups), no extra verification passes or
"summarize every few tool calls" scaffolding (reports still claim only what a
tool result showed; the orchestrator is told when to write a line for you
between tool calls), and review prompts that ask for every finding with
severity and confidence so the orchestrator filters (a severity filter in the
prompt depresses recall). Lower effort before adding "be brief" or "think less"
prose. The high pair keeps the normal pair's tasks and guards; when you change
`coder` or `reviewer`, mirror the change in `coder_high` and `reviewer_high`.
When you move a role to a different model, re-read that model's "behavioral
shifts" notes in the `claude-api` skill's `shared/model-migration.md` and
`shared/prompt-audit.md`, and adjust the body.

## The Doxygen round trip (by design)

The tester may read headers only, so the header's Doxygen is the whole contract. When a plan names a behaviour the header does not promise, the tester does not take it from the plan's Design section; it reports a **contract gap** (and lists anything it **pinned from outside the header**). The reviewer confirms or rejects each gap and looks for the defect the missing sentence hides. Confirmed gaps go to the coder as must-fix header work with fix round 1, and the tester pins the new sentences in a short follow-up. A round that only closes gaps does not count against the two-round budget. This back-and-forth is the mechanism that keeps the headers good enough to test from; it found real defects (an event gated on `removed > 0` that let a zero-energy carrier keep the flag), so it is not to be shortened by letting the tester read more.

When a behaviour change forces the coder to rewrite existing suites, the coder lists them; the tester audits them against the headers before adding its own, and the reviewer verifies them as contract tests.

The path guards on the tester and the coder are nudges, not boundaries (a shell variable gets past the Bash guard). The discipline rests on the agent files.

## Write-back checklist

After every merge the orchestrator records, in the run log or the report, one line per owned artefact as "touched" or "unchanged: reason": STATUS, ISSUES, PLAYTEST, KEYS, MAP, plan file, worktree and branch, journals. MAP is prompted mechanically from the merge's added, moved and deleted headers. The MERGED line is written before the write-back starts.
