# PLAN-stats-weapon-order: the stats page lists the weapon families in the developer's order

Status: ready
Pair: low (one tuple in one Python file; every value written below)
Backlog source: none (developer request in the planning session of 2026-11-30)
Concept sources: none (presentation of the info page; no CSV row)
Depends on: `PLAN-weapon-rename-imploder.md` merged (the ex-tip family key is `imploder` there; at `ac23b32` it is still `impaler_ex`)
Owner of the plan: planner + developer.

## Goal

The info page's stats tab draws the damage-over-time viewer and the weapon table in one family order. The developer wants that order to be **Disc, Chain, GrenL, Imploder, ShuriL, Impaler, Mortar, Revolver, Shotgun**.

## Scope

- In: the row order of the viewer matrix and of the weapon table's graphed part (both come from `graph_rows`).
- Out: titles, columns, the side-arm grouping (`SIDEARM_ROWS`: pistol with the chainguns, thumper with the grenade launchers, unchanged), the equipment tab's card order, hidden weapons.

## Current state

- `src/unbound/serve/info_page/make_info_page.py`:
  - `SIDEARM_ROWS = {'thumper': 'grenade_launcher', 'pistol': 'chaingun'}` (line 463).
  - `LEAD_FAMILIES = ('disc_launcher', 'chaingun', 'grenade_launcher')` (line 464).
  - `graph_rows` puts the LEAD_FAMILIES rows first in that order, then the rest by the first appearance of their non-sidearm weapons in the `info_stats` weapon list, side-arm-only rows at their side arm's position. It raises `ValueError` when a LEAD_FAMILIES entry names no graphed family.
  - `weapon_table` lists the `graph_rows` rows first, in matrix order.
- Graphed families at `ac23b32` (from `bazel-bin/src/unbound/serve/info_stats.json`, `graphed` true, flag excluded), in today's row order: `disc_launcher`, `chaingun` (+ pistol), `grenade_launcher` (+ thumper), `shuriken_launcher`, `impaler` (+ wrist crossbow), `impaler_ex` (+ ex-tip wrist crossbow), `mortar`, `revolver`, `shotgun`. So today only the ex-tip row is out of place: it must move from sixth to fourth.
- After `PLAN-weapon-rename-imploder.md` the ex-tip family key is `imploder`, its title "Imploder", and the XS side arms join the `impaler` and `imploder` rows by family as today.

## Design

In `make_info_page.py`, replace the tuple with the full order:

```python
LEAD_FAMILIES = ('disc_launcher', 'chaingun', 'grenade_launcher', 'imploder', 'shuriken_launcher',
                 'impaler', 'mortar', 'revolver', 'shotgun')
```

The developer's labels map to these keys as: Disc `disc_launcher`, Chain `chaingun`, GrenL `grenade_launcher`, Imploder `imploder`, ShuriL `shuriken_launcher`, Impaler `impaler`, Mortar `mortar`, Revolver `revolver`, Shotgun `shotgun`.

`graph_rows` code and docstring stay as they are. Its rule ("LEAD_FAMILIES first, in that order, then the rest") already gives the order. A family added later appears after the nine. The comment above the tuple (if any) says only what it is: the stats tab's family order.

### Public API sketch

No function changes. Contract of the data, for the tester:

```python
# The stats tab's family order: graph_rows lists these families' rows first, in this order
# (the viewer matrix and the weapon table's graphed part); a graphed family not named here
# follows in first-appearance order.
LEAD_FAMILIES = (...)
```

### Blast radius

`//src/unbound/serve:info_page` (genrule) has 16 dependents (`bazel query 'rdeps(//..., //src/unbound/serve:info_page)'`). One file changed, one module, about 5 coder turns.

### Derived data

The generated `info.html` and `info_page_html.hpp` are rebuilt by Bazel. Nothing is checked in.

## Acceptance criteria

1. `make_info_page.py` `LEAD_FAMILIES` equals the tuple above.
2. In the built `info.html`, the viewer's matrix rows and the weapon table's graphed rows run in the family order Disc Launcher, Chaingun, Grenade Launcher, Imploder, Shuriken Launcher, Impaler, Mortar, Revolver, Shotgun (by row title).
3. `bazel test //src/unbound/serve/...` and `tools/run_tests.sh` pass.

## Test contract

- `graph_rows` on the real `info_stats.json` (an end-to-end test beside `info_page_table_test.py`, data `:info_stats.json`): the row titles, in order, are the family titles of `LEAD_FAMILIES` in order, and `len(rows) == len(LEAD_FAMILIES)` while no other family is graphed. Assert the relation to `LEAD_FAMILIES`, not a literal list of titles.
- The existing fixture tests of `graph_rows` (patched LEAD_FAMILIES) stay unchanged.
- Do not test: the tuple's literal content (that is acceptance 1, read in review).

## Playtest steps

- P-WPN-92 Stats order: open `/info` (`./play --configure`, then the panel's info link), stats tab. The damage viewer's rows and the weapon table read Disc, Chaingun (with Pistol), Grenade Launcher (with Thumper), Imploder (with Imploder XS), Shuriken Launcher, Impaler (with Impaler XS), Mortar, Revolver, Shotgun. Wrong: Imploder after Impaler.

## Sequencing

1. After `PLAN-weapon-rename-imploder.md` is on `main`: change the tuple and run `bazel test //src/unbound/serve/...`. One commit.

It touches only `make_info_page.py`, so it runs beside any plan except the rename.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch: data contract stated.
- [x] Every number has a source (none).
- [x] Current state cited from `make_info_page.py` and the built `info_stats.json`.
- [x] No geometric premise. Derived data: none checked in.
- [x] P-WPN-92 free.
- [x] No new dependency edge.
- [x] Blast radius filled in.
- [x] Simulation invariants untouched.
- [x] Criteria and test contract cover the scope.
- [x] Open questions empty.
