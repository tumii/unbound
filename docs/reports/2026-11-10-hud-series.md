# HUD series run log

Next: D10, O2

Plans: hud-layout (merged before this log), hud-seed-sync, event-distances, poll-wire, eventlog-lines, poll-session, vote-hud.

## Decisions (taken without the developer)

- D1 The series includes poll-wire and poll-session, because vote-hud starts only after poll-session and poll-session only after poll-wire.
- D2 Order and lanes: hud-seed-sync (pair low) and event-distances run in parallel (disjoint files); poll-wire follows event-distances (both edit `net/messages` and `rules/match.hpp`); eventlog-lines after hud-seed-sync and event-distances; poll-session after poll-wire; vote-hud last (after poll-session and eventlog-lines, both edit `hud.cpp`).
- D3 hud-seed-sync ran without an art critic: its only visible change is the no-file fallback (judged equal to the shipped file from one `--hud default` shot by the orchestrator) and the F3 widget position (unphotographable, P-HUD-39).
- D4 hud-seed-sync's round 1 changed one Doxygen sentence (`drawDebugVectors3d` fallback); diff read by the orchestrator, no tester rerun: the claim has no public seam, confirmed untestable by tester and reviewer.
- D5 event-distances' round 1 was one deleted line (the uncallable `EventOrigins::operator==`) plus a doc sentence, as the reviewer prescribed; diff read by the orchestrator, no reviewer rerun; the tester added the two missing acceptance tests in the same round.
- D6 eventlog-lines: the flag symbol did not fade with its line (the plan asked for both `drawOverviewFlagSymbol` and the line's alpha); decided as must-fix: `drawOverviewFlagSymbol` got an alpha parameter defaulting to opaque.
- D7 eventlog-lines' round 1 (flag alpha plus three nits) was judged by the orchestrator from the diff, without reviewer, critic or tester reruns: the fix matches the finding exactly, drawing has no testable seam, and the viewer cannot age the staged log (the faded flag is a P-HUD-40 check).
- D8 The run continues past the HUD series on every ready plan (developer's word: unattended until no ready plan remains). Lanes by file overlap: poll-session with flag-team-zero (snapshot 80); config-bool-fields waits on poll-session (`app/main.cpp`), roof-walk on flag-team-zero (`map_fixtures.hpp`), configure-page on config-bool-fields, vote-hud on poll-session; hud-offset-default and loadout-id-scopes fill free slots.
- D9 loadout-id-scopes ran without a tester: its test contract asks for no new test (no public function changed; ImGui's id stack is off limits); reviewer_low only.

## Open points for the developer

- O1 Convert your personal, gitignored `configs/*.cfg` once, from the repo root, or a finished player set reads `tutorial_completed` as false (one warning) and starts the tutorial again:
  `sed -i -E -e 's/^(upnp|friendly_fire|record_replays|tutorial_completed) *= *1 *$/\1 = true/' -e 's/^(upnp|friendly_fire|record_replays|tutorial_completed) *= *0 *$/\1 = false/' -e 's/^(body_motion|death_debris) *= *on *$/\1 = true/' -e 's/^(body_motion|death_debris) *= *off *$/\1 = false/' configs/*.cfg`

## Plans

### hud-layout
Merged before this log: 8 px border, equal boxes, hugging weapons backdrop, aspect-fitted minimap, event log in the top-right corner.
MERGED 795b50c, 682 unit + 2 smoke.

### hud-seed-sync
`defaultHudLines()` and `GameConfig{}` now equal `configs/default.hud.cfg` line for line, pinned by tests; the F3 force widget sits left of the right speed bar; status bars default to 200 px. One header-only fix round.
MERGED a854ae3, 682 unit + 2 smoke.
Checklist: STATUS touched (HUD bullet, scene-viewer pitfall removed); issues unchanged (none left over); PLAYTEST touched (P-HUD-39); KEYS unchanged (no binding); MAP unchanged (no new header or module); plan deleted; worktree and branch removed; journals none.

### event-distances
Match events carry `distance_mm` (midair kill, air-catch pass, return to stand) and a crater detail for environment self-kills; replay format 7; nothing visible until eventlog-lines. One fix round. Queued after it: configure-page (ready, added during the run).
MERGED 53837f5, 684 unit + 2 smoke.
Checklist: STATUS touched (versions: replay 7; flag/kill events bullet; snapshot bullet trimmed for the cap); issues touched (26-09-23-03 wording, stays open); PLAYTEST unchanged (no step; P-HUD-40 comes with eventlog-lines); KEYS unchanged; MAP touched (rules: event_distances.hpp); plan deleted; worktree and branch removed; journals none.

### eventlog-lines
Event-log lines are short: bracketed bonus first, names with an arrow through the weapon tag, and a right-aligned skull/flag/blank column; font 13. Critic: mergeable; long 32-byte names lose the killer (issue 26-11-11-00), a teammate killing the viewer reads green (Decide issue 26-11-11-01); faded flag unphotographed. One fix round.
MERGED 27930d7, 685 unit + 2 smoke.
Checklist: STATUS touched (flag/kill events bullet; match bullet trimmed for the cap); issues touched (26-11-11-00, 26-11-11-01 filed with links); PLAYTEST touched (P-HUD-40 added, P-HUD-36 folded in and deleted, P-WPN-26/27 and P-HUD-05 wording); KEYS unchanged; MAP touched (render: feed_glyph); plan deleted; worktree and branch removed; journals none.

### poll-wire
The host sends each joiner its vote and ready standing (`k_poll_state`, on change) and takes `k_poll_action` (ballots, ready toggle) without the chat cooldown; clients ignore it until poll-session. One fix round (switch routing that sent server-authored types into the poll-action decoder; missing acceptance tests); reviewer rechecked.
MERGED 2875b94, 687 unit + 2 smoke.
Checklist: STATUS touched (chat commands/vote bullet; snapshot bullet trimmed for the cap); issues unchanged (none left over); PLAYTEST unchanged (P-HUD-41 comes with vote-hud); KEYS unchanged (no binding yet); MAP touched (game: poll_state); plan deleted; worktree and branch removed; journals none.

### flag-team-zero
The snapshot decoder accepts a team 0 (MERC) flag, so Rabbit Hole loads in local play; snapshot format 80, both kernel identity hashes re-pinned. No fix round; one stale test comment removed before merge.
MERGED ef5ba2f, 687 unit + 2 smoke.
Checklist: STATUS touched (versions: snapshot 80, both hashes); issues unchanged; PLAYTEST touched (P-NET-38); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree and branch removed; journals none.

### poll-session
`SessionView::poll` carries the vote and ready standing on client and host (local play: empty), and `ShellRequests::poll` sends ballots and ready toggles; nothing drawn until vote-hud. No fix round. Commit ae6718a lacks the attribution trailer (hook hiccup; history not rewritten).
MERGED 2f24211, 688 unit + 2 smoke.
Checklist: STATUS touched (vote bullet); issues touched (26-11-11-02 joiner spawn order undocumented, with link); PLAYTEST unchanged (P-HUD-41 with vote-hud); KEYS unchanged; MAP unchanged (types in existing headers); plan deleted; worktree and branch removed; journals none.

### hud-offset-default
A HUD or crosshair line without `offset=` parses with offset 0,0 (draws at its anchor) instead of failing; the config page's drag inserts the offset after `anchor=`. No fix round; reviewer nit on the JS token match (plan code verbatim) left for the planner.
MERGED e907f40, 688 unit + 2 smoke.
Checklist: STATUS touched (HUD bullet); issues unchanged; PLAYTEST touched (P-HUD-42); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.

### loadout-id-scopes
The loadout screen's row list and selected-row editor push separate ImGui id scopes, so a row named like an editor item no longer collides (red outline, dead radio). No tester (D9), no fix round.
MERGED e237271, 688 unit + 2 smoke.
Checklist: STATUS unchanged (no behaviour STATUS describes); issues unchanged; PLAYTEST touched (P-CFG-41); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.

### vote-hud
The voice-menu element shows a VOTE or READY poll panel while the menu is closed; the V menu gains Y/N (vote) and R (ready) when available, sent as poll actions. Reviewer and critic: mergeable as is; open-cell contrast, unstaged states and the unbound-key hint filed (issue 26-11-11-03). No fix round. This ends the HUD series.
MERGED d7fb580, 689 unit + 2 smoke.
Checklist: STATUS touched (vote bullet; toolchain bullet trimmed for the cap); issues touched (26-11-11-03 with link); PLAYTEST touched (P-HUD-41); KEYS touched (voice menu row: V Y, V N, V R); MAP touched (ui: poll_panel, voice_menu availability); plan deleted; worktree and branch removed; journals none.

### roof-walk
`pinchDepth` no longer pinches a body standing on the upper half of a closing slab, so the suits walk over the tutorial tunnel's hill instead of stopping on open ground; kernel hashes unchanged. No fix round; one test comment corrected and one link-only allowlist line before merge.
MERGED ba128c3, 690 unit + 2 smoke.
Checklist: STATUS touched (world volume bullet); issues unchanged; PLAYTEST touched (P-MOV-27); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.

### config-bool-fields
`upnp`, `friendly_fire`, `record_replays`, `tutorial_completed`, `body_motion`, `death_debris` are BoolFields written `true`/`false` (checkboxes in both editors); any other value keeps the default with one warning. Personal config files need a one-time conversion (O1). No fix round.
MERGED 830f0e3, 690 unit + 2 smoke.
Checklist: STATUS unchanged (no sentence spelled the old values); issues unchanged; PLAYTEST touched (P-CFG-39; 14 old spellings in other steps rewritten); KEYS touched (tutorial heading); MAP unchanged; plan deleted; worktree and branch removed; journals none.

### tutorial-belt
The tutorial's belt keeps its height up to the SW building's north wall (no ditch to fall into); the tunnel mouth is unchanged. Critic judged two batches (8 shots): mergeable; the darker strip at the wall's foot was added to issue 26-11-10-19. No fix round.
MERGED b1dce68, 690 unit + 2 smoke.
Checklist: STATUS unchanged (map geometry detail); issues touched (26-11-10-19 gains the outside case); PLAYTEST touched (P-MAP-52); KEYS unchanged; MAP unchanged; plan deleted; worktree and branch removed; journals none.

### configure-page
The browser panel's host tab lists twelve visible rows in a fixed order (eleven more keys advanced), every host row has a one-line tooltip, rows that do not apply to the selected mode hide at once, bools are checkboxes, and each config bar saves (the global Save is gone). Unphotographed (browser panel): P-CFG-40. No fix round; follow-ups filed (issue 26-11-11-04).
MERGED 994285a, 690 unit + 2 smoke.
Checklist: STATUS touched (browser panel bullet; trimmed for the cap); issues touched (26-11-11-04 with link); PLAYTEST touched (P-CFG-40, P-CFG-37 wording); KEYS unchanged; MAP touched (config: fieldAppliesToMode reads game/round_roster); plan deleted; worktree and branch removed; journals none.

## Points of attention

- Plans written against an older main drift in line numbers fast when several land in a day (main.cpp, hud.cpp, config_page.html, match.cpp); every brief needed a drift addendum. Plans that cite symbols rather than line numbers would survive this.
- Plans contradict themselves between acceptance criteria and test contract more than once (roof-walk's tutorial coordinates, eventlog-lines' "no `the `" vs the "the world" tag, vote-hud's staged scene numbers); the planner checklist could cross-check the two lists.
- Two plans asked for an API the code could not honour as written (event-distances' defaulted `operator==` over `Vec3Point`, eventlog-lines' opaque `drawOverviewFlagSymbol` vs "the line's alpha"); both cost a round.
- The tutorial premise in hud-layout (a 2:5 map) was wrong; a one-line probe of map dimensions would have caught it.
- The scene viewer cannot stage several states plans ask to judge (faded event-log lines, own ballot, Unready, chat hint); an aging/staging flag per HUD feature would let the critic close them.
- STATUS sits at its 45 KB cap; every plan forced trimming of unrelated detail. It needs a deliberate pruning pass or a higher cap.
- Agents hit the `.git/config` lock warning on every branch deletion (a read-only `config.lock` from session start); branches still delete, but `git config` writes fail all session.
- A coder's commit (poll-session ae6718a) went in without the attribution trailer after a hook failure; the coder contract could say to retry the same message rather than drop the trailer.
