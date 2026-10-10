# Tester agent write guard blocks _test.py files

Area: tools
Where: .claude/agents/tester.md

The tester agent's guard regex `GUARD_ALLOW_RE='(_test\.cc|BUILD\.bazel|...)$'` blocks Write/Edit on `_test.py`; the tester worked around it with Bash heredocs. Add `_test\.py` to the regex.
