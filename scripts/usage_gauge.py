#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Rough token-usage gauge over a rolling window, read from local Claude Code transcripts.

This is a PROXY, not an authoritative remaining-allowance figure: it counts tokens
observed in ~/.claude/projects/**/*.jsonl, which is what this machine happened to
record. Treat it as "how hard have I been hitting it lately", never as a hard gate.

Modes:
  --calibrate   print the busiest historical window, to seed a budget
  --hook        emit a Claude Code hook JSON payload (silent below --warn-at)
  (default)     print a one-line human summary
"""
import argparse, glob, json, os, sys
from datetime import datetime, timedelta, timezone

# Cache reads are far cheaper than fresh input; count them at a fraction so a
# long cached conversation is not mistaken for heavy new work. Adjust freely --
# the absolute number matters less than being consistent with the budget you
# calibrate against.
W_INPUT, W_CACHE_CREATE, W_CACHE_READ, W_OUTPUT = 1.0, 1.0, 0.1, 4.0


def samples(since):
    root = os.path.expanduser("~/.claude/projects")
    cutoff_epoch = since.timestamp()
    for path in glob.glob(os.path.join(root, "**", "*.jsonl"), recursive=True):
        try:
            if os.path.getmtime(path) < cutoff_epoch - 3600:
                continue  # file untouched well before the window: cannot contribute
            with open(path, "r", errors="replace") as fh:
                for line in fh:
                    if '"usage"' not in line:
                        continue
                    try:
                        rec = json.loads(line)
                    except ValueError:
                        continue
                    usage = (rec.get("message") or {}).get("usage") or rec.get("usage")
                    stamp = rec.get("timestamp")
                    if not usage or not stamp:
                        continue
                    try:
                        when = datetime.fromisoformat(stamp.replace("Z", "+00:00"))
                    except ValueError:
                        continue
                    weighted = (
                        W_INPUT * usage.get("input_tokens", 0)
                        + W_CACHE_CREATE * usage.get("cache_creation_input_tokens", 0)
                        + W_CACHE_READ * usage.get("cache_read_input_tokens", 0)
                        + W_OUTPUT * usage.get("output_tokens", 0)
                    )
                    yield when, weighted
        except OSError:
            continue


def used_since(since):
    return sum(w for when, w in samples(since) if when >= since)


def calibrate(window_hours):
    """Busiest `window_hours` window on record -- a reasonable budget seed, since
    a window that ended in a limit error is by definition at or near the cap."""
    epoch = datetime.now(timezone.utc) - timedelta(days=30)
    pts = sorted(samples(epoch))
    if not pts:
        return 0.0, None
    best, best_end, span, i, run = 0.0, None, timedelta(hours=window_hours), 0, 0.0
    for j, (when, w) in enumerate(pts):
        run += w
        while pts[i][0] < when - span:
            run -= pts[i][1]
            i += 1
        if run > best:
            best, best_end = run, when
    return best, best_end


def eta_below(window_hours, budget, target_frac):
    """When the rolling window drops below target_frac, assuming NO new usage.

    Each sample ages out window_hours after it was recorded, so the answer is the
    first sample boundary past which the remaining suffix fits the target. Returns
    None if it never does (the tail alone exceeds the target)."""
    now = datetime.now(timezone.utc)
    span = timedelta(hours=window_hours)
    pts = sorted(samples(now - span))
    pts = [(w, v) for (w, v) in pts if w >= now - span]
    if not pts:
        return now
    target = target_frac * budget
    total = sum(v for _, v in pts)
    if total <= target:
        return now
    running = total
    for when, val in pts:
        running -= val               # this sample has aged out
        if running <= target:
            return max(now, when + span)
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--window-hours", type=float, default=5.0)
    ap.add_argument("--budget", type=float,
                    default=float(os.environ.get("CLAUDE_WINDOW_TOKEN_BUDGET", 0)))
    ap.add_argument("--warn-at", type=float, default=0.60)
    ap.add_argument("--stop-at", type=float, default=0.80)
    ap.add_argument("--calibrate", action="store_true")
    ap.add_argument("--eta", type=float, metavar="FRAC",
                    help="print when usage would fall below FRAC of budget with no new work")
    ap.add_argument("--hook", action="store_true")
    args = ap.parse_args()

    if args.calibrate:
        peak, end = calibrate(args.window_hours)
        print(f"busiest {args.window_hours:g}h window on record: {peak:,.0f} weighted tokens"
              + (f" (ending {end.isoformat()})" if end else ""))
        print(f"suggested budget: {peak:,.0f}  ->  export CLAUDE_WINDOW_TOKEN_BUDGET={peak:.0f}")
        return

    if args.eta is not None:
        if args.budget <= 0:
            print("no budget set; run --calibrate first", file=sys.stderr)
            sys.exit(2)
        when = eta_below(args.window_hours, args.budget, args.eta)
        if when is None:
            print("never (the window tail alone exceeds that target)")
            sys.exit(1)
        wait_s = max(0, int((when - datetime.now(timezone.utc)).total_seconds()))
        print(f"{when.astimezone().isoformat(timespec='seconds')} (in {wait_s // 60} min)")
        sys.exit(0 if wait_s == 0 else 3)

    since = datetime.now(timezone.utc) - timedelta(hours=args.window_hours)
    used = used_since(since)

    if args.budget <= 0:
        if not args.hook:
            print(f"used in last {args.window_hours:g}h: {used:,.0f} weighted tokens "
                  f"(no budget set; run --calibrate)")
        return  # hook stays silent with no budget -- never guess a threshold

    frac = used / args.budget
    if not args.hook:
        print(f"used in last {args.window_hours:g}h: {used:,.0f} / {args.budget:,.0f} "
              f"({frac:.0%})")
        return
    if frac < args.warn_at:
        return  # silence until it matters
    if frac >= args.stop_at:
        msg = (f"USAGE {frac:.0%} of the ~{args.window_hours:g}h budget estimate. "
               "Wind down now: finish or checkpoint the current item, make sure the tree "
               "is green and the docs are current, and do not start new work or dispatch "
               "new agents. This is a rough local estimate, not an authoritative limit.")
    else:
        msg = (f"USAGE {frac:.0%} of the ~{args.window_hours:g}h budget estimate. "
               "Prefer finishing the item in flight over starting another; avoid "
               "dispatching new agents. Rough local estimate, not an authoritative limit.")
    print(json.dumps({"hookSpecificOutput": {
        "hookEventName": "PostToolUse", "additionalContext": msg}}))


if __name__ == "__main__":
    main()
