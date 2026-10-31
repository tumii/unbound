# Fix match rules and lives

Draft from the bookkeeping audit (docs/reports/2026-10-31-debt-critic.md); the developer takes it over and plans it with the planner.

## Absorbs

- [26-10-28-12](../issues/high-26-10-28-12-ffa-score-limit-sums-kills.md): A teamless match's score limit counts every player's kills together
- [26-10-29-00](../issues/high-26-10-29-00-local-respawn-restarts-match.md): A local-play respawn restarts the match
- [26-10-29-01](../issues/low-26-10-29-01-lives-without-teams.md): Team lives without numbered teams end the match at once
- [26-10-29-02](../issues/low-26-10-29-02-lives-rejoin-loophole.md): A player out of team lives gets a body by rejoining or switching team
- [26-10-29-03](../issues/low-26-10-29-03-initial-bodies-skip-suit-caps.md): Initial and team-0 bodies skip the suit caps
- [26-10-28-13](../issues/low-26-10-28-13-warmup-carried-flag-no-carrier-credit.md): A flag grabbed in warmup and carried into live earns no carrier credit
- [26-10-28-14](../issues/nit-26-10-28-14-match-stats-doc-and-name.md): Match stats: ground-mine wording and the memory-clear name
- [26-10-29-08](../issues/nit-26-10-29-08-reset-agent-life-for-stats.md): GameServer::resetAgent: no promise whether an in-place reset keeps the life for match stats

Also: PLAYTEST P-MOD-29, -31, -33, -34, -35. Related: [26-08-04-12](../issues/low-26-08-04-12-local-play-respawn-rebuild.md): Local-play respawn path: spawn rules, bot pouches, rebuild timing

## Goal

A match ends when the mode says so, and lives and suit caps hold for everyone, in local play too.

## Decide first

Is team-lives and suit-cap state tied to the player's identity, so a rejoin, a team switch and the host's own first body cannot escape it, or are those loopholes accepted?
