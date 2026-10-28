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
  - Most efficient: damage done / kill
  - Hardest to take down: damage taken / death
  Stats are shown at the end of a round.

  At the end of the map, Winner stats are shown and accuracy/longest/most/hardest is globally evaluated and distributed

For TDM:
  


  

