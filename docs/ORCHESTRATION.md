# Orchestration

How this repo is developed with agents, who owns which file, and how to run it.
The agent definitions themselves live in `.claude/agents/`; this page is the
human-facing description and the place to change the setup deliberately.

## Roles

| Role | Model / effort | Runs as | May write | Enforced by |
|---|---|---|---|---|
| planner | Fable 5.1, high | main session with the developer (`claude --agent planner`) | `docs/plans/PLAN-*.md` | path guard hook, read-only Bash guard |
| orchestrator | Fable 5.1, low | main session with the developer (`claude --agent orchestrator`) | `docs/STATUS.md`, `ISSUES.md`, `PLAYTEST.md`, `KEYS.md`, `MAP.md`, plan lifecycle, `.handover/`; merges into `main` | instruction + merge gate |
| coder | Sonnet 5, high | subagent, own worktree and branch, `acceptEdits` | code, BUILD files, existing tests only to follow an API change, `.handover/` | worktree isolation, path guard (no `docs/`, `csvs/`, `configs/active.cfg`, map sources; `configs/default.*.cfg` allowed since 2026-09-03) |
| tester | Sonnet 5, xhigh | subagent in the coder's worktree, `acceptEdits` | `*_test.cc`, `BUILD.bazel`, `.handover/` | path guard; Read/Grep/Bash guards keep `.cpp` files out of view |
| reviewer | Opus 4.6, high | subagent in the coder's worktree | nothing | Write/Edit disallowed, read-only Bash guard |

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
   worktree to run the tester and the reviewer. Must-fix findings go back to the
   same coder, at most two rounds, then it escalates to you.
4. Merge gate: the orchestrator shows a five-line summary and asks for your go.
   It will not merge while `main` has uncommitted changes of yours. On go it
   merges with `--no-ff`, runs `bazel test //...` on `main`, writes the docs
   back, removes the worktree and branch, and tells you what to playtest.
5. You playtest on `main` whenever you like; the agents never touch `main`'s
   working tree except for that merge. Report findings to the orchestrator in
   chat, by `PLAYTEST.md` step number where one exists. It files defects into
   `ISSUES.md`, strikes confirmed steps, and hands feature ideas back to you for
   the backlog.

Two coders can run in parallel on plans with disjoint file sets; the
orchestrator says so in each brief. More than two is not worth the Bazel cost.

## Running it

Use the CLI inside the VS Code integrated terminal: the CLI has every command
and the `!` shell shortcut, VS Code shows the diffs and lets you open a worktree
folder as a second workspace. Sessions are shared between the two, so
`claude --resume` picks up either.

- Start: `claude --agent orchestrator` (or `--agent planner`) from the repo
  root. The agent file sets model and effort; `/model` and `/effort` still work
  for the session.
- Permissions: `.claude/settings.json` pre-approves `bazel`, read-only `git`,
  `git add/commit`, and the read tools, and denies `git push`, `git rebase` and
  `git reset --hard`. `git merge` is deliberately not pre-approved so the merge
  prompt is a second gate. Coder and tester run in `acceptEdits`; your own
  session runs in whatever mode you start it in.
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

- Orphaned worktree: `git worktree list`, then `git worktree remove <path>`
  (`--force` if it has uncommitted work you do not want), `git branch -D
  worktree-<name>`. A locked worktree needs `git worktree unlock <path>` first.
- Red `main` after a merge: the orchestrator's first task is to fix forward or
  revert the merge (`git revert -m 1 <merge-commit>`), before any new plan.
- A guard blocks something legitimate: the agent reports it in its final
  message; adjust the regex in the agent's frontmatter rather than routing
  around the guard.

## Changing models

Edit the `model:` and `effort:` lines in `.claude/agents/<role>.md`. The bodies
are written to Anthropic's prompting guidance for the model named there (Opus
4.6: plain instructions, no emphatic "MUST"; Sonnet 5: literal instruction
following, state scope explicitly; Fable 5.1: state the goal and boundaries,
ground progress claims, lead with the outcome). When you move a role to a
different model, re-read that model's "behavioral shifts" notes in the
`claude-api` skill's `shared/model-migration.md` and adjust the body; the
reviewer prompt in particular asks for full coverage with confidence and
severity so the orchestrator can filter, which is the recommended shape for
review harnesses on the 5-series.
