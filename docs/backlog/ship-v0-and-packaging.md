# Ship v0 and packaging

Moved back from two plans on the developer's word (bookkeeping audit, docs/reports/2026-10-31-debt-critic.md). Go through the points with the planner and derive the tasks that are actually still open. Both former plans follow below unedited, so their binding decisions are not lost.

## Known stale or open, from the audit

- Row 5 says the tutorial is "not started", but the series has landed; what remains is `finish-tutorial-for-v0.md`.
- Rows 2, 3, 7, 8 and the "Not gating" lines cite PLAYTEST sections and numbers that no longer exist; PLAYTEST uses `P-<AREA>-<NN>` IDs now.
- Row 6: `dist/BUILD.bazel` has only `unbound_windows_zip`, no Linux tarball. Related: "how to release for linux" in `ZZZ-housekeeping.md`.
- PLAN-win6-portable-verify was deleted and nothing says what became of it. Windows is still unverified (P-WIN-05).
- Row 10: [26-10-26-01](../issues/high-26-10-26-01-oob-terrain-reply-amplification.md): Out-of-band terrain query is a reflection amplifier It gates a public v0 and has no plan.
- Playtests that gate v0: P-NET-13, then P-NET-01; P-NET-18 to -22; P-WIN-05; P-MOD-14 to -20 in order.

---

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

---

# PLAN-packaging: Windows port + distributables

Status: draft (Phase 2's port work landed via PLAN-organize-windows-test on 2026-09-09; what remains of Phase 2 waits on that plan's Stage B report from the Windows tester. Phase 3's prerequisite PLAN-hermetic-toolchain landed 2026-09-02)
Backlog source: none (developer, 2026-08-03; re-cut 2026-09-02 — the hermetic toolchain moved to PLAN-hermetic-toolchain.md)
Concept sources: `docs/TARGET.md` "Self-contained packaging", "Client / server split"; `docs/GUIDELINES.md` "runnable via linux (primary development platform) and windows (test platform with highest user count)"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

**2026-09-20: the Windows work is re-cut into the consecutive series PLAN-win1 … PLAN-win6** (connect diagnostics → Internet test → UPnP → pipeline fixes → portable zip → verification). Stage B ran on a real Windows box (fixes in `8ac26bc`); its Internet test failed with no port forwarded. This plan keeps only the binding decisions and Phase 3's Linux tarball + glibc floor; the Windows zip moved to PLAN-win5 (reuse its `rules_pkg` dep and `//dist:data` file group here), and the Phase 2 remainder (D3D12 y-up, cross-toolchain join) is checked by PLAN-win2 and PLAN-win6.

## Goal

`unbound` becomes downloadable artifacts for **Linux x86-64 and Windows x86-64** — for v0 the **client only** (developer 2026-09-02): the client carries `--host` / `--serve`, so hosting needs no second download. The dedicated `unbound-server` artifact is post-v0 (see "Server artifact", below). Feeds PLAN-ship-v0 §1–2.

## Scope

- In (Phase 2): the Windows build-and-test machine, the mp-units spike, the Windows arms of `src/unbound/platform/`, a Bazel Windows platform/toolchain config, the D3D12 y-up check, first-run friction documented.
- In (Phase 3): a Linux tarball and a Windows zip of the client with `maps/`, `configs/`, SDL beside the binary; a glibc floor via an old-distro build container; the README lines for SmartScreen and the firewall prompt.
- Out: `unbound-server` artifacts, the web-configurable standalone server (needs a server-flavoured action set — its own backlog draft, see below), code signing, installers, AppImage, Android/ARM64 (evaluated, below), the version stamp (decision below).

## Landed (summary only — detail in STATUS.md)

Phase 0: `src/unbound/platform/` seam (`socket.hpp` + `socket_types.hpp`, `process.hpp`, `paths.hpp`; POSIX arms; `select()` on `@platforms//os` with no default arm), `app:server_main` linking no SDL, assets resolved relative to the executable, `app/net_launch` split into `cli_args` + `launch`. Phase 1 (hermetic toolchain) is **PLAN-hermetic-toolchain.md**. Phase 2's port (Windows arms of `platform/`, portable socket spellings in `net`/`serve`, `.bazelrc` split into `build:linux`/`build:windows` with clang-cl, `WINDOWS.md` + `tools/windows/*.ps1` for a non-developer tester) landed through **PLAN-organize-windows-test** on 2026-09-09; the old developer-facing checklist under `tools/toolchain/` was superseded and deleted.

## Binding decisions

1. Platform shims: one header, one `.cpp` per OS, `select()` with no default arm, no `#ifdef` above `platform/` (landed; Phase 2 adds `*_windows.cpp` only).
2. SDL ships **beside the binary** — `libSDL3.so.0` with `$ORIGIN` rpath on Linux (built shared by PLAN-hermetic-toolchain), `SDL3.dll` on Windows (SDL's prebuilt). Everything else static. This is the reading of TARGET's "static-link everything but the GPU/windowing driver layer" that exempts SDL; TARGET is not edited.
3. User-writable config moves to the OS location (`%APPDATA%` / `$XDG_CONFIG_HOME`) **only** when the install dir is read-only — Phase 3; today's "seed `configs/` in the working directory" stays right for a dev checkout.
4. Remote admin of a headless server = SSH tunnel to the loopback-bound panel. No network-exposed panel.
5. **No code signing for v0**; document the SmartScreen click-through.
6. **Version stamp: not for v0.** Dev magic stays; the download page states that client and server must come from the same release (the wire format already requires it). Revisit when a second release exists.
7. **Server artifact (post-v0): `unbound-server` links the browser config panel** (developer 2026-09-02: "standalone server should be configurable via web interface"). Linking `serve:config_server` is free (its deps are `config` + `net`, no SDL), but the panel's start actions are the client's front door (`local | host | connect | serve`); a headless server wants start/stop/restart, change map, kick — that action set is a design item and needs a backlog draft before it is planned. Until then the server reads `configs/` and is administered over the tunnel of decision 4.

## Phase 2 — Windows (remainder)

The port itself is landed (see "Landed"). The mp-units-on-clang-cl gate is no longer a separate spike: the tutorial's `build.ps1` run **is** the spike, against the whole tree. It is executed by the Windows tester as PLAYTEST.md's PLAN-organize-windows-test Stage B; the orchestrator records the outcome in STATUS. Until that report arrives nothing here is briefed.

Remaining, after Stage B:
- If the build fails on mp-units/clang-cl: re-plan (top risk below); do not work around it by dropping `-ffp-contract=off` or the optimisation level.
- Verify SDL_GPU NDC is y-up on D3D12 (GUIDELINES claims every backend; only Vulkan has been exercised) — a mirrored image is the failure mode. Stage B step 4 reports it.
- Whether `bazel run` finds `SDL3.dll` beside `main.exe` (Stage B step 4; a manual DLL copy is the reported workaround, the real fix is Phase 3).
- Acceptance: both binaries build and run on Windows; `bazel test //...` green there; **a Windows client joins a Linux `unbound-server` and plays** (first cross-toolchain proof of snapshot authority; Stage B step 6).

## Phase 3 — distribution artifacts (after PLAN-hermetic-toolchain)

- `rules_pkg` (on BCR): `pkg_tar` Linux client (`unbound-client`, `libSDL3.so.0`, `maps/*.fpsmap`, `configs/default.*.cfg`, `-Wl,-rpath,$ORIGIN` on the client link), `pkg_zip` Windows client (`unbound-client.exe`, `SDL3.dll`, same data).
- glibc floor: build the Linux artifact in an old-distro container (the usual reason a Linux game binary refuses to start elsewhere); record the floor in the README.
- README: SmartScreen "More info → Run anyway", Windows Firewall allow prompt on first UDP bind, matched-pair rule (decision 6).
- Acceptance: a fresh machine with no dev tools unzips and runs the client; the browser launcher configures, hosts and connects from the shipped tree.

## Android / ARM64 (decided 2026-08-03, unchanged)

Server first (a Termux-run cross-compiled ARM64 binary, days not weeks, after Phase 2; Linux ARM64 before it if both are wanted); 2D client a post-v0 stretch goal gated on a touch input design; 3D client dropped.

## Windows first-run friction (reference for Phase 3's README)

Mark of the Web propagates into files extracted from a downloaded zip; SmartScreen's modal defaults to "Don't run"; signing (OV ~$200–400/yr, EV ~$400–600/yr, hardware-key requirement since 2023) does not remove it immediately except EV; no Linux equivalent; the firewall prompt on first UDP bind silently breaks hosting if denied.

## Risks

- mp-units on clang-cl (top risk; the spike is the mitigation).
- D3D12 NDC orientation (loud failure; budget for it).
- glibc floor (only shows on someone else's machine; the container is the fix).
- A matched pair desyncing in the field (decision 6 documents it).

## Open questions

- Phase 2's coder brief (API sketch for the two Windows `.cpp` arms, test contract, `.bazelrc` config) is written **after** the spike result; until then this plan stays `draft`. Nothing else is open.
