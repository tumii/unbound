# Unused-deps allowlist keeps a line for a test that no longer exists

Area: scripts
Where: `scripts/unused_deps_allow.txt` (the `//src/unbound/ui:join_prompt_test` line), `scripts/unused_deps.py`

The allowlist names `//src/unbound/ui:join_prompt_test` and `src/unbound/ui/join_prompt_test.cc:126`; neither the target nor the file exists (`SpawnPickRefusal` now lives in `ui/funnel_panels.hpp` and its test). `unused_deps.py --check` does not notice an entry whose target or file is gone. Done when the line is deleted and the checker rejects allowlist entries that name a missing target or file.
