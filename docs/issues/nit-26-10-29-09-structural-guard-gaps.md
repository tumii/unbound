# Structural guards 17 and 19: spellings and shapes they miss

Area: scripts, build
Where: `scripts/check_structural_deps.sh` (assertions 17 and 19)

- (a) Assertion 17 (OS headers stay behind `platform/`) matches the header names case-sensitively, so `#include <Windows.h>` or `<WinSock2.h>`, common in Windows code and accepted by clang-cl, gets past it.
- (b) Assertion 19 (no genrule runs a bare interpreter) only catches a `cmd` string that starts with the interpreter on the same line; `cmd = "cd x && python3 ..."`, a `cmd` split across lines and `cmd_bash` pass. No such genrule exists today.

Done when both guards cover these shapes or the gaps are consciously accepted.
