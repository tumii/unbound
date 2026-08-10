#!/usr/bin/env bash
# Drives the periodic Claude Code orchestration run for this repo.
#
# cron calls `orchestrator.sh run` every 30 minutes (:00 and :30). A run proceeds
# only when all three gates open:
#   1. the enable flag exists (~/.claude/orchestrator.enabled), toggled by start/stop
#   2. scripts/usage_gauge.py --eta exits 0, i.e. the rolling window is already
#      below the target fraction of the budget
#   3. no earlier run still holds the lock
#
# Every outcome is timestamped into ~/.claude/orchestrator.log, including the
# skips -- a gate that closes silently is indistinguishable from a cron that
# never fired, which has bitten us before.
#
# Usage: orchestrator.sh {start|stop|status|log [N]|run}
# Typically invoked through the ~/.local/bin/orchestrator shim, so that it is
# reachable from any terminal and from cron.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
# Normally the repo is the script's parent; ORCHESTRATOR_ROOT lets a copy living
# outside the checkout (the shim's fallback) still find scripts/usage_gauge.py.
root="${ORCHESTRATOR_ROOT:-$(cd "$here/.." && pwd)}"

budget="${CLAUDE_WINDOW_TOKEN_BUDGET:-38562681}"
eta="${ORCHESTRATOR_ETA:-0.40}"
prompt="${ORCHESTRATOR_PROMPT:-Follow docs/ORCHESTRATION.md.}"
claude_bin="${CLAUDE_BIN:-$HOME/.local/bin/claude}"

flag="$HOME/.claude/orchestrator.enabled"
log="$HOME/.claude/orchestrator.log"
lock="$HOME/.claude/orchestrator.lock"

# Record to the log, and mirror to the terminal when there is one, so an
# interactive `run` is never mistaken for a no-op.
note() {
  printf '[%s] %s\n' "$(date -Is)" "$*" >>"$log"
  if [ -t 2 ]; then printf 'orchestrator: %s\n' "$*" >&2; fi
}

# Prints the gauge's own output; its exit code is the gate.
gauge() {
  cd "$root"
  CLAUDE_WINDOW_TOKEN_BUDGET="$budget" /usr/bin/python3 scripts/usage_gauge.py --eta "$eta" 2>&1
}

case "${1:-status}" in
  start)
    touch "$flag"
    echo "orchestrator: ENABLED -- next attempt at the next :00 or :30"
    ;;

  stop)
    rm -f "$flag"
    echo "orchestrator: DISABLED -- cron still fires but the run exits immediately"
    ;;

  status)
    if [ -f "$flag" ]; then echo "state:    ENABLED"; else echo "state:    DISABLED"; fi
    echo "cron:     $(crontab -l 2>/dev/null | grep -c 'orchestrator run') entry(s), */30 (:00 and :30)"
    if [ -x "$claude_bin" ]; then
      echo "claude:   OK  $claude_bin"
    else
      echo "claude:   MISSING  $claude_bin"
    fi
    rc=0; out="$(gauge)" || rc=$?
    if [ "$rc" -eq 0 ]; then
      echo "gauge:    PASS  $out"
    else
      echo "gauge:    BLOCKED rc=$rc  $out"
    fi
    echo "script:   $here/$(basename "$0")"
    echo "log:      $log"
    ;;

  log)
    tail -n "${2:-40}" "$log"
    ;;

  run)
    if [ ! -f "$flag" ]; then
      if [ -t 2 ]; then echo "orchestrator: DISABLED -- run 'orchestrator start' first" >&2; fi
      exit 0
    fi
    exec 9>"$lock"
    if ! flock -n 9; then
      note "skip: earlier run still active"
      exit 0
    fi
    rc=0; out="$(gauge)" || rc=$?
    if [ "$rc" -ne 0 ]; then
      note "skip: gauge rc=$rc ($out)"
      exit 0
    fi
    if [ ! -x "$claude_bin" ]; then
      note "error: claude not executable at $claude_bin"
      exit 1
    fi
    cd "$root"
    note "run: start (gauge $out)"
    # Interactive runs mirror Claude's output to the terminal; cron runs only log.
    rc=0
    if [ -t 1 ]; then
      "$claude_bin" -p "$prompt" 2>&1 | tee -a "$log" || rc=$?
      rc=${PIPESTATUS[0]}
    else
      "$claude_bin" -p "$prompt" >>"$log" 2>&1 || rc=$?
    fi
    note "run: end exit=$rc"
    ;;

  *)
    echo "usage: $(basename "$0") {start|stop|status|log [N]|run}" >&2
    exit 2
    ;;
esac
