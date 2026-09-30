# PLAN-win6-portable-verify: build the zip on the Windows PC, run it on a clean PC, host over the Internet

Status: draft (was done in most parts, needs to be re-phrased) 
High pair: no
Run mode: **interactive — developer + Windows tester, a second Windows PC (or VM) with no developer tools, two Internet connections.** No coder is briefed. Runs last in the series; every failure goes back to the orchestrator as a finding against the plan named in the row.
Backlog source: docs/backlog/housekeeping.md ("Windows pipeline", Internet test)
Concept sources: none in `csvs/`. PLAN-packaging Phase 3 acceptance: "a fresh machine with no dev tools unzips and runs the client; the browser launcher configures, hosts and connects from the shipped tree."
Owner of the plan: planner + developer.

## Goal

Prove the alpha can be handed to someone as a zip: built on the Windows PC, started by double-click on a machine that has never seen a compiler, joinable over the Internet without touching a router where UPnP is available.

## Scope

- In: the rows below, results written into this file. Out: fixing anything found.

## Steps and result table

Build PC = the tester's Windows machine. Clean PC = Windows 10 22H2 or 11, no Visual Studio, no VC++ redistributable installed by hand, no LLVM, no Git. A fresh VM counts if it has GPU acceleration; otherwise note "software GPU".

| # | Checks plan | Do | Correct | Wrong → finding | Result |
|---|---|---|---|---|---|
| 1 | win4 | Fresh clone into `D:\games\unbound-src` (not `C:\unbound`). Run `setup.ps1`, answer `y` to the shortcut, reboot, `build.ps1`, `test.ps1`, all without `-RepoPath`. | `SETUP OK`, `BUILD OK`, `TESTS OK`; shortcut on the real desktop (also when OneDrive redirects it) opens the browser panel. | Any path error naming `C:\unbound`; shortcut missing or dead. | |
| 2 | win1, win3, win5 | `build.ps1 -Package` | `dist-out\unbound-windows-x64.zip` exists; note size and build time. | Compile errors in `socket_windows.cpp`, miniupnpc, or LNK2038 runtime mismatch: send `windows-build-log.txt`. | |
| 3 | win5 | On the build PC: `& "$env:BAZEL_LLVM\bin\llvm-readobj.exe" --coff-imports dist-out\…\unbound.exe \| findstr /i "Name:"` (unzip first) | Imports list has `SDL3.dll` and Windows system DLLs only. | Any `VCRUNTIME140`, `MSVCP140`, `api-ms-win-crt-*`. | |
| 4 | win5 | Copy the zip to the clean PC via a **download** (cloud link), so Mark-of-the-Web is set. Unzip to `Desktop\unbound`. Double-click `unbound.exe`. | SmartScreen → More info → Run anyway; console + browser tab open. README steps match what happened. | "VCRUNTIME140.dll missing", no browser tab, image upside down (D3D12 y-flip: PLAN-packaging Phase 2 risk). | |
| 5 | win5 | In the panel: set a name, start local play. Play the tutorial's first zone. Quit. Start again. | Name persisted; `unbound\configs\` holds the new files; the child did not open a second panel. | Settings lost; files written elsewhere. | |
| 6 | win5 | Move the folder to another drive / USB stick, start. | Same settings, runs. | Absolute path baked in anywhere. | |
| 7 | win3 | Clean PC at site B, router UPnP **on**: panel → host. Read the console. | One `[net]` line with the public address and port; firewall prompt appeared and was allowed. | `no gateway` with UPnP on; no firewall prompt. Note the router model. | |
| 8 | win1, win3 | Developer at site A (Linux, same commit): `./play --connect <B public>`; play 5 minutes, both move and fire. | Connects in < 5 s; ping plausible; no drop. | Connecting-box checklist appears: record host console (is there a `first datagram` line?). | |
| 9 | win3 | Host quits cleanly; check the router's UPnP table. | Mapping gone. | Mapping remains (acceptable if lease-bound; record the lease). | |
| 10 | win3 | Router UPnP **off**, host again. | Console says to forward UDP by hand; with the manual forward from PLAN-win2 the join works. | Host hangs at start; misleading message. | |
| 11 | win3 | `upnp=0` in the server config via the panel, host again with UPnP on in the router. | No UPnP line, no mapping in the router. | | |
| 12 | ship-v0 | Three joiners at once if three people are available (PLAN-ship-v0 "at least three real joiners"). | Playable for 10 minutes. | Record only. | |

## Acceptance criteria

Rows 1–8 "correct", or each deviation filed as a finding. Rows 9–12 recorded. When 1–8 pass, the orchestrator strikes PLAN-ship-v0 gating rows 4 and 6 (Windows half) and PLAN-packaging Phase 2's remainder.

## Test contract

None (no code).

## Sequencing

Rows in order; stop at the first failing row among 1–4 (later rows depend on them).

## Open questions

(none)

## Ready checklist (planner)

- [x] No API, numbers or invariants. [x] Every earlier plan's Windows-only risk has a row. [x] Open questions empty.
