# Go through the open decisions

Developer request from the bookkeeping audit (docs/reports/2026-10-31-debt-critic.md). One session with the planner, point by point: each one is either closed (a verdict recorded, the issue deleted or rewritten, a `guidance/deviation-*.md` or `guidance/under-playtest-*.md` if the game keeps differing from a CSV row) or turned into a plan that fixes it.

## Open decisions

- [26-07-09-01](../issues/nit-26-07-09-01-bots-on-scoreboard.md): Decide: bots appear on the scoreboard
- [26-07-19-06](../issues/low-26-07-19-06-weapon-csv-tuning-pass.md): Weapon numbers vs CSV: tuning, turn rate (only part (c), protector turn rate 720 or 180 deg/s; the rest is in `weapon-balance-pass.md`)
- [26-09-06-02](../issues/low-26-09-06-02-classic-map-orientation-check.md): Decide and verify classic map terrain orientation (classic map orientation, may be 90 degrees off)
- [26-09-07-18](../issues/low-26-09-07-18-weapon-rule-decisions.md): Developer decisions: grenade refill, own mines, committed throw (parts (b), (d); part (c) is a developer TODO without a plan, and P-WPN-02 still says "fails today")
- [26-09-19-04](../issues/low-26-09-19-04-decide-rail-idle-tip-above-capsule.md): Decide: idle railgun tip sits above the capsule top; texts say it should not
- [26-09-19-10](../issues/low-26-09-19-10-decide-loadout-hint-placement.md): Decide: loadout hint sits in the loadouts settings section, seventh of nine
- [26-09-20-21](../issues/low-26-09-20-21-flag-interaction-decisions.md): Flag interaction decisions (carrier hit lines, protectors, unearth) (flag decisions)
- [26-09-28-21](../issues/low-26-09-28-21-decide-mode-changes-wire.md): Decide: MatchStateData::mode_changes wire field beyond plan budget
- [26-10-01-02](../issues/low-26-10-01-02-suit-look-taste-decisions.md): Decide suit look taste (helmet, plates, trim colour)
- [26-10-01-07](../issues/low-26-10-01-07-ski-lock-behaviour.md): Ski lock behaviour: heading slide, jump-off, edge cases (part (a), ski lock heading slide; take it with `ASAP-ski-lock-steering.md`)
- [26-10-01-09](../issues/low-26-10-01-09-impact-armor-cost-decisions.md): Decide: surface impact and dash armor cost
- [26-10-06-01](../issues/low-26-10-06-01-anatomy-proportion-decisions.md): Decide and fix anatomy proportions and readability (anatomy taste)
- [26-10-07-00](../issues/low-26-10-07-00-decide-damage-gate-owner-team.md): Decide: direct-hit damage gate vs midair owner_team can disagree
- [26-10-11-12](../issues/low-26-10-11-12-bend-faceting.md): Decide: corners and bowls look faceted at the 15° step
- [26-10-21-14](../issues/low-26-10-21-14-helmet-optics-read-as-a-smile.md): Decide: helmet optics read as a smile; heavy corner optics nearly touch
- [26-10-24-06](../issues/low-26-10-24-06-decide-marker-beam-start-without-wrist.md): Decide: marker beam starts in mid-air at self_view none and low
- [26-10-25-11](../issues/low-26-10-25-11-decide-grapple-arc-visibility.md): Decide: should the grapple hook's ballistic arc be visible?
- [26-10-30-04](../issues/low-26-10-30-04-no-dot-at-laser-end.md): Decide: a visible dot at the wrist laser's end?
- [26-10-31-00](../issues/low-26-10-31-00-pistol-shotgun-same-graph-line.md): Decide: pistol and shotgun draw the same graph line

## Guidance that lags a decision already taken

- `guidance/deviation-boom-blaster-push-only.md` still says no damage by default, a `shockwave_damage_percent` rule and geometry to 25 m; the game has a fixed 10 % share and 35 m. `playtest-findings-10-28.md` backs the game, so the deviation needs rewriting. `configs/tester.server.cfg` and `configs/tester2.server.cfg` still set the removed key.
- `guidance/unbound - numbers - weapons.csv` has no wrist crossbow row; it is the developer's to add.
- `guidance/deviation-dash-energy.md` and `guidance/deviation-mortar-fuse.md` are confirmed but "still under tuning": candidates for `guidance/under-playtest-*.md`.

## Parked work without a home

- The server-address plan was removed "until the next playtest" (3f2fe9c); only a bullet in `playtest-findings-10-28.md` remains and nothing will catch it coming back.

Not here: direct-hit damage (`weapon-balance-pass.md`), ski lock height (`ASAP-ski-lock-steering.md`), grapple shot count (`guidance/under-playtest-grapple-shot-count.md`).
