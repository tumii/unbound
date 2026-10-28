Generate a series of plans that addresses game modes and the scoring system/screen.

Goal: at the end of this series, there will be an extended scoreboard screen, showing some details and highlights of the game.

For this, we might have to improve what is recorded (as stats) by the server and also add the screen, which will differ (potentially drastically) per mode.

Our test modes will be:
* ctf
* duel
* tdm

For CTF:
* Accumulated Stats are:
  - Kills
  - Assists (damaged an enemy that was killed by someone else)
  - (Flag) Captures (bringing enemy flag to own at stand)
  - (Flag) Capture Assists (carried the enemy flag for a time before capture)
  - (Flag) Grabs (take enemy flag from its stand)
  - (Flag) Carrier Kills (kill an enemy that carried the flag (also counts if the enemy passed it of within this live))
  - (Flag) Carrier Assists (damage an enemy carrier that someone else killed)
  - (Flag) Retrievals (be the one to retrieve an own flag)
  - Spotted carriers: marked enemies that later grabed the own flag (once roles are there, this always counts for enemy Capper)
* Max Stats are:
  - Fastest (Flag) Grab (speed at grab)
  - Slowest (Flag) Grab (speed at grab)
  - Quickest Conversion (time from grab from enemy stand to capture)
  - Longest Conversion (time from grab to capture)
  - Longest Range Midair Hit (if further than:)
  - Longest Range Midair Kill
  - Most Midairs
  - DP3S (max damage done within 3 second)
* Role-wise stats (prepare, we do not have role-selection yet in the join funnel)
  - Offense:
    - Damage on Defense Players
    - Kills close to enemy Flag (also when held by own player)
    - Kills within 5s of own-team Grab from enemy stand
    - Grab within given time (as soon as vgs-timer is implemented)
  - Defense:
    - Damage on Offense Players
    - Kills close to own Flag (also when held by enemy player)
    - Kills within 5s of enemy-team Grab from own stand
  -> for now, trag these for every player and assign the players a role based on their score in each category

Note: I think we can leave the Flag word out, since it is everywhere and clutters the view.

For Duel:
  Simply per Player:
  - Kills
  - Death
  - Damage Done
  - Damage Taken
  - Accuracy per Weapon (list top 3, flop 3)
  - Longest Range Midair Hit (if further than:)
  - Longest Range Midair Kill
  - Most Midairs
  - Most efficient: damage done / kill
  - Hardest to take down: damage taken / death
  Stats are shown at the end of a round.

  At the end of the map, Winner stats are shown and accuracy/longest/most/hardest is globally evaluated and awarded

For TDM:
  same stats as for Duel, but added Assists

Scoring for the modes:
  - CTF has capture limit (default 5), first team to reach it wins;
    if there is a draw, there is the overtime mechanism (should already be in place)
  - duel has a score limit for a round (default to 6 (aka best of 10)), winner is who hits it first, and by default winner stays, next in queue gets in for the next round, looser becomes last in queue; winner may forfeit without penalty at any time during warmup of next round (simply join queue again, then the next in queue gets in etc.); round limit is 5 by default, if timelimit is hit, the player with the most round wins wins, if there is a tie, the one that is further up in queue (e.g., playing); if both are playing, the round is played out so that there is a winner
  - TDM has a live per team limit (default 50). Every spawn takes one live of the team count (score decreases in panel). Game is won if one team has noone alive and noone able to respawn anymore.

Add limitations on suit classes.
By default, duelists can only spawn in medium.
By default, in TDM, not more than one third of the players may be heavy, not more than two thirds medium. This limit is round up, so in a theoretic 1v1 TDM, heavy is selectable, in a 4v4, it would be two, etc.

Additionally:
* evaluate if we can have a picture-in-picture replay player here so the scenes can be seen -> this would imply we recall "the best" events and mark them also in the replay/timeline, clicking on a stat would jump the player to the kill-cam, or a grab cam (that shows the setup of the route in faster time and the grab again in slowmo etc.)
  

