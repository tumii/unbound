#!/usr/bin/env bash
# PreToolUse guard for Write/Edit/NotebookEdit/Read: blocks a tool call whose
# target path is outside what the calling agent owns.
#
# Configure per agent through the environment of the hook command:
#   GUARD_ALLOW_RE  extended regex; when set, the path must match it
#   GUARD_DENY_RE   extended regex; when set, the path must NOT match it
#   GUARD_LABEL     short name of the agent, for the refusal message
#   GUARD_AGENT     agent name the guard belongs to; when set, a call made by
#                   another agent (a subagent of this session, whose hook
#                   input carries its own agent_type) passes, so a
#                   main-session agent's rules never reach its subagents
#
# Exit 2 blocks the call and feeds stderr back to the agent as the reason.
# Any other failure (no jq, no path) lets the call through: a broken guard
# must never turn into a silent write-block that costs a whole run.
set -u
command -v python3 >/dev/null 2>&1 || exit 0
parsed="$(python3 -c 'import json,sys
try:
    d = json.load(sys.stdin)
    t = d.get("tool_input") or {}
    print(d.get("tool_name") or "")
    print(t.get("file_path") or t.get("notebook_path") or "")
    print(t.get("glob") or "")
    print(d.get("agent_type") or "")
except Exception:
    print("\n\n\n")' 2>/dev/null)"
tool="$(printf '%s\n' "$parsed" | sed -n 1p)"
path="$(printf '%s\n' "$parsed" | sed -n 2p)"
glob="$(printf '%s\n' "$parsed" | sed -n 3p)"
agent="$(printf '%s\n' "$parsed" | sed -n 4p)"
label="${GUARD_LABEL:-this agent}"
if [ -n "${GUARD_AGENT:-}" ] && [ -n "$agent" ] && [ "$agent" != "$GUARD_AGENT" ]; then
  exit 0
fi

# Grep has no single target path; a header-only agent must narrow it by glob.
if [ "$tool" = "Grep" ]; then
  if [ -n "${GUARD_GREP_GLOB_RE:-}" ] && ! printf '%s' "$glob" | grep -Eq "$GUARD_GREP_GLOB_RE"; then
    echo "blocked: $label must pass Grep a glob matching '$GUARD_GREP_GLOB_RE' (got '${glob:-none}'), so implementation files stay out of view." >&2
    exit 2
  fi
  exit 0
fi
[ -n "$path" ] || exit 0

# Match rules against the repo-relative path: strip the main checkout prefix
# or a worktree prefix (.claude/worktrees/<name>/), so a worktree's own
# ".claude" segment never trips a rule written for the repo layout.
path="$(printf '%s' "$path" | sed -E 's#^.*/\.claude/worktrees/[^/]+/##')"
if [ -n "${CLAUDE_PROJECT_DIR:-}" ]; then
  path="${path#"$CLAUDE_PROJECT_DIR"/}"
fi
if [ -n "${GUARD_DENY_RE:-}" ] && printf '%s' "$path" | grep -Eq "$GUARD_DENY_RE"; then
  echo "blocked: $label does not own '$path' (matches deny rule '$GUARD_DENY_RE'). Report the need in your final message instead." >&2
  exit 2
fi
if [ -n "${GUARD_ALLOW_RE:-}" ] && ! printf '%s' "$path" | grep -Eq "$GUARD_ALLOW_RE"; then
  echo "blocked: $label may only touch paths matching '$GUARD_ALLOW_RE'; '$path' is outside that. Report the need in your final message instead." >&2
  exit 2
fi
exit 0
