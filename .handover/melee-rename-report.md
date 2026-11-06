Round 1 fixes: commit bd840b4 (on top of the tester's c8f9cf4). Comments and Doxygen only.
tools/run_tests.sh --config=quiet exit 0; check_docs_refs.py --check exit 0; acceptance greps A, B, C clean.

1. entity_effects.hpp:483 and renderer.cpp:1491: "the baton's announces the payload".
2. weapons.hpp weaponFromName doc: the sword's and the shock baton's former tokens name nothing ("melee" is the slot's and the category's name); the ("Pistol") line break is fixed.
3. weapons.hpp midair doc: "(sword, shock baton, protector, ...)".
4. weapon_pips_test.cc comment: entries default to k_sword through AgentLoadout's `weapons = k_all_melee_weapons`, not k_none.
5. loadout.hpp k_all_melee_weapons brief: history clause dropped.

Headers changed (docs only): unbound/common/weapon/weapons.hpp, unbound/game/loadout.hpp, src/unbound/render/entity_effects.hpp.
No test's expectations changed. An untracked .vscode directory sits in the worktree; it is not mine and is not staged.
