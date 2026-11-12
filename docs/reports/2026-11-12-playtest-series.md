# Playtest series (2026-11-12)

Next: D4, O4

Plans in order: `PLAN-map-switch-hold`, `PLAN-map-switch-panel`, `PLAN-map-load-box`, `PLAN-loadout-repick-held`, `PLAN-tutorial-wall-ride`, `PLAN-linux-server-dist`, `PLAN-sdl-wayland-pipewire`, one at a time.

## Decisions (D)

- D1: STATUS was at its 45 KB cap; to fit the map-switch line I cut the part-layout sentence from the snapshot bullet (the layout lives in `sync/record_delta`'s header).
- D2: map-switch-panel: the plan's fixed line "switching map to <map> (<mode>)" overflows the 240 px voice-menu element for long stems (acceptance criterion 5). Round 1 makes the poll panel's question wrap at spaces to the element width, rows below moving down; a one-row question draws as before. Unphotographed: the scene viewer cannot stage a map switch (the plan's Out of scope), so P-HUD-43 carries the visual check.
- D3: map-load-box merges without pictures: the scene viewer has no staging for the map load box (only the connecting box); P-SHELL-06 carries the visual check.

## Open points (O)

- O1: playtests from this series, roughly in order of value: P-NET-39 (map switch countdown), P-HUD-43 (map change panel, unphotographed), P-SHELL-06 (map load box, unphotographed), P-FUNNEL-17 (loadout re-pick while held), P-MOD-70 (tutorial wall; `cp -f bazel-bin/maps/tutorial.fpsmap maps/` first), P-WIN-11 to -14 (docker packaging and a Wayland desktop; nobody ran `tools/package-linux.sh` this series).
- O2: the map change panel and the map load box have no scene-viewer staging, so no critic saw them; issue 26-11-11-03 (b) now names both. Decide whether staging is worth a small plan before the next HUD work.
- O3: `docs/STATUS.md` sat at its 45 KB cap through the whole series; every merge needed a cut of code pointers (snapshot part layout, damage details, crossbow lengths, buckler mesh paths). Consider a planned pruning pass rather than per-merge trims.

## Plans

### PLAN-map-switch-hold

Every map change, forced or voted, is held 3 s on the host with a broadcast chat countdown; a newer map command replaces it. One contract-gap round (header only: when a passed vote's hold starts), which the budget does not count; the reviewer was not rerun on that Doxygen-only diff, the tester was. Not visible on screen, so no art critic; chat behaviour goes to P-NET-39.
MERGED 37c2fcd, unit suite and 2 smoke green.
Checklist: STATUS touched (Server, admission, commands; snapshot bullet trimmed, D1); issues unchanged (none filed or closed); PLAYTEST touched (P-NET-39); KEYS touched (vote paragraph); MAP unchanged (no header added or moved); plan deleted; worktree and branch removed; journals none.
Runs: coder 27 calls 5.7 min + 7 calls 1.1 min; tester 19 calls 3.7 min + 16 calls 1.4 min; reviewer 14 calls 2.2 min; 8 files changed.

### PLAN-map-switch-panel

While the host holds a map change, every poll panel shows "MAP CHANGE / switching map to <map> (<mode>)" with the seconds left, ahead of a vote and ready; the panel's question now wraps at word breaks (D2). One fix round (the wrap) plus the tester's release-send test; merged without pictures, since the viewer cannot stage a switch (P-HUD-43 carries it). Nits for the developer: the Doxygen says "wrapped at spaces" while ImGui also breaks after punctuation; one trailing inline comment in `game_host_poll_test.cc`'s release-send test.
MERGED c78484f, 693 unit and 2 smoke green.
Checklist: STATUS touched (Server, admission, commands: poll panel); issues touched (26-11-11-03 (b): stage a wrapped question and a map switch); PLAYTEST touched (P-HUD-43); KEYS unchanged (no binding); MAP unchanged (headers only modified); plan deleted; worktree and branch removed; journals none.
Runs: coder 24 calls 8.8 min + 11 calls 1.7 min; tester 37 calls 4.1 min + 5 calls 0.7 min; reviewer 14 calls 1.6 min + 23 calls 2.5 min; 15 files changed.

### PLAN-map-load-box

Whenever the client swaps to the session's announced map, a centred "loading <map> (<mode>)" box is presented the frame before the blocking load and held a second after. Round 1 fixed a first join reading "(roam)": a joiner now names the mode only after a match state arrived for that map (new `MatchViewState::mode_announced`, outside the plan's "no session change" scope), so a vote that changes map and mode shows no mode (noted in issue 26-11-03-15). Unphotographed (D3), P-SHELL-06.
MERGED fbd2626, 694 unit and 2 smoke green.
Checklist: STATUS touched (HUD, menus, UI; damage bullet trimmed for the cap); issues touched (26-11-03-15 note); PLAYTEST touched (P-SHELL-06); KEYS unchanged (no binding); MAP touched (shell: `map_load_notice.hpp`); plan deleted; worktree and branch removed; journals none.
Runs: coder_low 32 calls 3.2 min + 16 calls 3.4 min; tester 14 calls 1.6 min + 20 calls 2.5 min; reviewer_low 9 calls 0.8 min + 4 calls 0.6 min; 13 files changed.

### PLAN-loadout-repick-held

A loadout pick from L, M or the spawn screen while the own body is spawn-held or a respawn is awaited now re-publishes that body at the remembered spot in the new loadout; a live released body waits for the next death. No fix round; nits only (the updateDeath Doxygen's "ends map-edit mode" holds only when it publishes). Not visual; P-FUNNEL-17.
MERGED a1ab024, 694 unit and 2 smoke green.
Checklist: STATUS touched (Server, admission, commands; weapons bullet trimmed for the cap); issues unchanged (related 26-09-30-03, 26-09-30-35, 26-10-03-07 stay open); PLAYTEST touched (P-FUNNEL-17); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.
Runs: coder_low 18 calls 3.3 min; tester 46 calls 4.9 min; reviewer_low 4 calls 0.6 min; 8 files changed.

### PLAN-tutorial-wall-ride

Leg A's floating wall now spans roof + 3 m to roof + 13 m (z 39 to 49 m); tests find it by "lower edge above the roof by more than the tallest suit" instead of fixed heights, and lock a rider of every suit at the bottom and the top of the band (east face only). Art critic: mergeable, no artefacts; from the exact spawn eye point the wall's lower corner touches pillar A's stopper ring in view (a step aside separates them, checked with an extra shot), now a judge line in P-MOD-70; pre-existing taste points: the wall seen edge-on from the spawn, no shadow under floating structures, one flat grey for every structure.
MERGED 7e02c52, 694 unit and 2 smoke green.
Checklist: STATUS unchanged (it names no wall heights); issues unchanged; PLAYTEST touched (P-MOD-70); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none. Shots in `generated/sv/tutorial-wall-ride/`.
Runs: coder_low 14 calls 2.8 min; tester 36 calls 4.7 min; reviewer_low 4 calls 0.8 min; art-critic 11 calls 1.2 min; 5 files changed.

### PLAN-linux-server-dist

`//dist:unbound_server_linux_tar` packs the dedicated server with its own maps, configs, README and an empty `replays/`, without SDL; `tools/package-linux.sh` builds and `ldd`-checks both tarballs in the dev image. No fix round; nit: the layout tests copy the preset filter of `//configs:default_cfgs` in three places. Nobody ran the docker script or the server from a foreign directory: P-WIN-11 and P-WIN-12.
MERGED 1074622, 695 unit and 2 smoke green.
Checklist: STATUS touched (Build, run, test: packages); issues unchanged; PLAYTEST touched (P-WIN-11, P-WIN-12); KEYS unchanged; MAP touched (dist); plan deleted; worktree and branch removed; journals none.
Runs: coder_low 15 calls 1.4 min; tester 9 calls 1.1 min; reviewer_low 6 calls 0.7 min; 4 files changed.

### PLAN-sdl-wayland-pipewire

The Linux SDL build now finds the multiarch pkg-config files and carries Wayland, X11, PipeWire, PulseAudio and ALSA backends, loaded at run time (`//third_party/sdl3:backends_test` checks names and that only libc and libm are linked); the dev image installs the headers and `tools/package-linux.sh` fails when a backend is missing. Issue 26-09-03-06 closed. No fix round; nits: the `PKG_CONFIG_PATH` is x86-64 only without saying so, one long Dockerfile comment line, the allowed `ldd` extras are not in the BUILD comment. Docker and a Wayland session were not available: P-WIN-13, P-WIN-14.
MERGED 10b77b9, 696 unit and 2 smoke green.
Checklist: STATUS touched (Build, run, test: SDL; buckler bullet trimmed for the cap); issues touched (26-09-03-06 deleted by the coder, no link dangles); PLAYTEST touched (P-WIN-13, P-WIN-14); KEYS unchanged; MAP unchanged (no module added); plan deleted; worktree and branch removed; journals none.
Runs: coder_low 26 calls 3.5 min; tester 9 calls 0.9 min; reviewer_low 3 calls 0.7 min; 6 files changed.

## Points of attention

- Plans whose visible result the scene viewer cannot stage (two of three visible plans here) merge without a critic; a plan that adds a HUD element should name its staging, or say why none.
- Two plans assumed a published value was valid when it was not yet (`match.mode` before the first match state; the panel width for the longest map stem). Both were caught in review; planners could check "valid on the first frame" and "longest string fits" explicitly.
- `coder_low` ran all four `Pair: low` plans without a fix round except map-load-box; its reports were complete and honest about what it could not run.
- The STATUS cap costs a trim on almost every merge (O3).
