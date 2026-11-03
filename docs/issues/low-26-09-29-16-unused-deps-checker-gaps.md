# Close unused_deps.py allowlist and blind spots

Area: build/hygiene
Where: scripts/unused_deps_allow.txt; scripts/unused_deps.py

Done when the allowlist of "used without include" lines is empty and stale allowlist lines are reported.

- [ ] (a) 44 allowlist lines in the unused-deps checker are "used without include": add the missing includes themselves (each line names symbol and file:line) and drop the lines.
- [ ] (b) Neither the include scan nor the name sweep sees free functions or templates reached transitively (see the docstring "limits"), and stale allowlist lines are never reported. Report stale allowlist lines at least.
