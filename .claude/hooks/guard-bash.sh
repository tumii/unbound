#!/usr/bin/env bash
# PreToolUse guard for Bash: keeps a read-only agent read-only, and keeps a
# header-only agent away from implementation files.
#
# Configure through the environment of the hook command:
#   GUARD_READONLY=1   block shell constructs that create or change files
#                      (redirects, heredocs, in-place edits, mutating git,
#                      rm/mv/cp/touch/mkdir). `bazel build/test/query`,
#                      `git diff/log/show/status`, grep and friends pass.
#   GUARD_DENY_RE      extended regex; when set, the whole command must NOT
#                      match it (e.g. '\.cpp\b' for a header-only agent)
#   GUARD_DENY_MSG     reason appended to a GUARD_DENY_RE refusal; defaults
#                      to the header-only wording used by the tester
#   GUARD_LABEL        short name of the agent, for the refusal message
#   GUARD_AGENT        agent name the guard belongs to; when set, a call made
#                      by another agent (a subagent of this session, whose
#                      hook input carries its own agent_type) passes, so a
#                      main-session agent's rules never reach its subagents
#
# Heuristic by design: it stops the ordinary ways of writing, not a determined
# adversary. Exit 2 blocks the call with the stderr text as the reason.
set -u
command -v python3 >/dev/null 2>&1 || exit 0
parsed="$(python3 -c 'import json,sys
try:
    d = json.load(sys.stdin)
    print(d.get("agent_type") or "")
    print((d.get("tool_input") or {}).get("command") or "")
except Exception:
    print("")' 2>/dev/null)"
agent="$(printf '%s\n' "$parsed" | sed -n 1p)"
cmd="$(printf '%s\n' "$parsed" | sed 1d)"
if [ -n "${GUARD_AGENT:-}" ] && [ -n "$agent" ] && [ "$agent" != "$GUARD_AGENT" ]; then
  exit 0
fi
[ -n "$cmd" ] || exit 0
label="${GUARD_LABEL:-this agent}"

if [ "${GUARD_READONLY:-0}" = "1" ]; then
  # Redirections into files (but not 2>&1 / >/dev/null), heredocs, and the
  # usual file-mutating commands.
  if printf '%s' "$cmd" | grep -Eq '>[[:space:]]*([^&/[:space:]>]|/([^d]|d[^e]))' \
     || printf '%s' "$cmd" | grep -Eq '<<' \
     || printf '%s' "$cmd" | grep -Eq '(^|[;&|[:space:]])(tee|rm|mv|cp|touch|mkdir|chmod|chown|ln|install|truncate|dd|patch)([[:space:]]|$)' \
     || printf '%s' "$cmd" | grep -Eq 'sed[[:space:]]+(-[a-zA-Z]*i|--in-place)' \
     || printf '%s' "$cmd" | grep -Eq '(^|[;&|[:space:]])git[[:space:]]+(-C[[:space:]]+[^[:space:]]+[[:space:]]+)?(add|am|apply|checkout|switch|restore|commit|merge|rebase|reset|revert|stash|push|pull|fetch|clean|cherry-pick|worktree|branch[[:space:]]+-[dDm]|tag)([[:space:]]|$)' \
     || printf '%s' "$cmd" | grep -Eq '(^|[;&|[:space:]])bazel[[:space:]]+(run|clean|sync|fetch|shutdown)([[:space:]]|$)' \
     || printf '%s' "$cmd" | grep -Eq '(^|[;&|[:space:]])(python3?|perl|ruby|node)[[:space:]]+(-c|-e|-)([[:space:]]|$)'; then
    echo "blocked: $label is read-only and this command would create or change files. Put findings in your final message; do not edit, commit or write files." >&2
    exit 2
  fi
fi

if [ -n "${GUARD_DENY_RE:-}" ] && printf '%s' "$cmd" | grep -Eq "$GUARD_DENY_RE"; then
  echo "blocked: $label must not run this command (matches '$GUARD_DENY_RE'). ${GUARD_DENY_MSG:-Work from the public headers and their Doxygen only.}" >&2
  exit 2
fi
exit 0
