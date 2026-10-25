# PLAN-ship-v0: Linux + Windows client executables

Status: in-progress (umbrella — it orders the ship-gating plans; each has its own status)
Backlog source: none (developer 2026-08-03; decisions refreshed 2026-09-02)
Concept sources: `docs/TARGET.md` "Deployment shape"; `csvs/unbound - gametypes.csv` (`roam`, `duel`, `tdm`)
Owner of the plan: planner + developer. The orchestrator strikes lines as they land.

## Goal

A version of the prototype that ships to **Linux and Windows machines as a client executable**, with the browser-based configure/host/connect front end, rough edges in physics and graphics ironed out. Not polished.

## Decisions (developer, 2026-09-02)

- **Modes that gate the ship: `roam`, `duel`, `tdm`.** Uneven teams are worked around by **F5 auto-join** (PLAN-auto-join-team.md), not enforced.
- **Players: 8** (`max_players` default 8), playtested with at least three real joiners on a real link.
- **Artifacts: client only**, both OSes. The client's `--host` / `--serve` cover hosting. The dedicated server artifact is post-v0 (PLAN-packaging.md decision 7).
- **A tutorial map is required before ship** and is authored content: the developer writes `docs/backlog/add-tutorial-map.md`; it is planned from that draft (ISSUES "Tutorial mission map" is the placeholder).
- No code signing, no version stamp, dev magic + matched pair (PLAN-packaging.md decisions 5–6).

## Gating order

| # | Item | Where | State |
|---|---|---|---|
| 1 | Attach grip brake + fresh-grab refusal | STATUS "Structure-face attach"; ISSUES "Physics / movement feel" | **landed 2026-09-02**, playtested; feel follow-ups (hum/arrow on walkable faces, angle-forgiving refusal, slow ramps) in ISSUES; PLAYTEST §P open |
| 2 | Hermetic SDL3 + shader pipeline | STATUS "Build & run" | **landed 2026-09-02**; PLAYTEST §O open (nobody has launched the Bazel-built SDL yet) |
| 3 | F5 auto-join | STATUS "F5 auto-join"; KEYS | **landed 2026-09-02**; PLAYTEST §Q open |
| 4 | Windows port | PLAN-packaging.md Phase 2 | built on Windows 2026-09-17 (`8ac26bc`); Internet join failed → **PLAN-win1 … win4**, run consecutively |
| 5 | Tutorial map | backlog draft owed by the developer → plan | not started |
| 6 | Distribution artifacts (client tarball + zip, glibc floor, README) | Windows: **PLAN-win5, PLAN-win6**; Linux: PLAN-packaging.md Phase 3 | after 4 |
| 7 | Playtest confirmations that gate combat legibility on a joined client | PLAYTEST.md §L steps 55–66, §N 19–21, 54 | human, any time on `main` |
| 8 | Movement work landed but unconfirmed | PLAYTEST.md §M 14–18 | human |
| 9 | Attach hum continuity + authoritative pitch input | ISSUES "Sound" (user-high) | not planned; follow-up of #1 (the grip's exerted rate is the metric) |
| 10 | UDP snapshot fragmentation bound | STATUS "Netcode" | **landed 2026-10-26** (fragmentation, wire bounds, chat cooldown); open before a public v0: issue 26-10-26-01 (out-of-band reflection amplification) |

Nice-to-have, judged after #7: trajectory traces (ISSUES "Projectile/trail rendering rework").

## Not gating (decided)

- Key-mapping module: **landed 2026-09-02** (STATUS "Input → commands", KEYS, PLAYTEST §R open).
- Arm weapon / thrown grenade on F: **landed 2026-09-03** (STATUS "Weapons", KEYS, PLAYTEST §S open — playtest pending).
- Inventory system: slots, weapon variants, loadouts as data: **landed 2026-09-03** (STATUS "Inventory", PLAYTEST §T open); PLAN-loadout-screen builds on it.
- Melee attack on E: **landed 2026-09-03** (`30c58bf`; STATUS "Melee attack on E", KEYS, PLAYTEST §U open). The arm HUD/throw-origin task **landed 2026-09-03** (`f85fa9d`; STATUS "The arm slot", PLAYTEST §S 104–105). Night order 2026-09-03 (developer: "full speed ahead"): melee → arm task → housekeep-architecture (alone, per its own Status line: right after the plans in flight merge, before anything else starts) → loadout-screen → hud-layout → weapon-models.
- Loadout screen on N + nine loadouts as config: **landed 2026-09-03** (`9165190`; STATUS "Loadout screen", KEYS, PLAYTEST §V open).
- HUD layout as data + browser editor: **landed 2026-09-03** (`701ce36`; STATUS "HUD as data", PLAYTEST §W open, plan deleted). Weapon-models Phase A (scene_viewer): **landed 2026-09-03** (`4e39580`; STATUS "Scene viewer", PLAYTEST §X open); Phase B (boxes, muzzle spawn): **landed 2026-09-03** (STATUS "Weapon boxes", PLAYTEST §Z open; plan deleted). Jetpack-blast Phase A (ground effect): **landed 2026-09-03** (`82392de`; STATUS "Jet ground effect", PLAYTEST §Y open); Phase B `ready`. Scene-viewer HUD/menus: **landed 2026-09-05** (`b40da4f`; plan deleted). PNG screenshots: **landed 2026-09-05** (`a16dd03`; plan deleted). Tutorial-map part 1: **landed 2026-09-05** (`89c9345`; STATUS "Tutorial course", KEYS tutorial note, PLAYTEST §AQ; plan deleted; part 2 is a follow-up plan). Deployables: **landed 2026-09-05** (`78f14a6`; STATUS "Deployables"; plan deleted; playtest via the tutorial map). Classic-maps-t1-ta: **done 2026-09-04** (`f891fed`; STATUS "Eleven classic maps", PLAYTEST §AO; plan deleted). Add-minimap: **landed 2026-09-04** (`5ff0f5b`; STATUS "Map overview + minimap", PLAYTEST §AK open; plan deleted). Add-fov: **landed 2026-09-04** (`0f4f888`; STATUS "Field of view", KEYS updated, PLAYTEST §AJ open; plan deleted). Classic-maps: **done 2026-09-04** (`93f84c7`; three maps + skies, STATUS "Skybox" → Three classic maps, PLAYTEST §AI; plan deleted). Engine half: **landed 2026-09-04** (`f2c4c84`; STATUS "Skybox"; the three maps wait on the `maps/<name>_source/` ownership call). Weapon-models-2: **landed 2026-09-04** (`d5ae478`; STATUS "Weapon boxes" → Models v2, PLAYTEST §AE open; plan deleted). Jetpack-blast Phase B (modelled thrusters): **landed 2026-09-04** (`72bccec`; STATUS "Jet ground effect" → Modelled thrusters, PLAYTEST §AD open; plan deleted). HUD editor v2: **landed 2026-09-04** (`1bf5071`; STATUS "HUD as data" → Editor v2, PLAYTEST §AC open; plan deleted). Weapons-balance: **landed 2026-09-03** (`2f36e21`; STATUS "Weapons balance", PLAYTEST §AB open; plan deleted). Housekeep-config-files: **landed 2026-09-03** (`0bcea13`; STATUS "Wheel bindings and slot keys by loadout position", KEYS updated, PLAYTEST §AA open; plan deleted).
- Weapon box mockups + `scene_viewer` (PLAN-weapon-models.md, ready): Phase A (the viewer) any time after its one `main.cpp` factor-out; Phase B after the arm-slot origin task and melee merge (shares `projectile.*`, entity effects).
- Architecture re-cut: **landed 2026-09-03** (`508941b`; MAP.md rewritten; `scripts/dependency-graph.sh --check` is part of every merge from now on; leftovers in ISSUES "Refactor / architecture"). The two `docs/backlog/housekeep-*.md` drafts it consumed are the developer's to archive.
- Per-mode scoreboard scoring (closed back to backlog; ISSUES keeps "top speed total = max").
- Unified prediction buffer (closed to ISSUES as a design note).
- Even-teams enforcement, spawn protection, netcode simplification (ISSUES).

## Open questions

(none)
