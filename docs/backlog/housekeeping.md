more human-recorded issues than a plan base, but maybe we can cluster from here:

feature:
* grappling hook physics
  * tether goes right through objects
    -> shall instead correctly wrap around corners (max two, break at third point)
    -> i.e., in a case where there are three pillars, if you grapple the middle and pass them on the right side, you would be redirected by the right one (turns you in a circle around), but once the one on the left touches the rope, it is lost.
  * if no target was hit (hit ground or open space), this should be visibly clear
    * open space => grapple flies of, i.e., player end is cut and the whole role leaves your view (flies away)
    * ground => grapple has nothing to grap, is retraced, i.e., grapple's front end comes back to player.
* scoreboard:
  * add SCORE column to the right, dependent what comes here by game mode (tdm etc: -> kills, ctf: captures), there will be a more complicated function to calculate score later (E.g., factoring in damage done, high-speed grabs and returns ,...), but for now in tdm: 100 pts per Kill, 1 pt per 100 dmg, ctf: 1000 pts per capture, 100 per retrieve, 10 per Kill
  * non-ctf modes shall not have flag-related columns

* movement predictor
  * drawer that shows a players trajectory if they do not change their key pressed.
  * used for debugging, special mode "if player presses this button at that time" for scene viewer such that physics code can be evaluated (e.g., ego trajectory from different angles trying to stick to a wall)

* feature: grappling hook: model physically correctly like a rubber band that can stretch to a maximum length and excerts a force to the suit attached (assume structures have infinite weight and are not moveable by it; other objects (suits, the flag) have correct Kino dynamic behavior, factoring in the weights and speeds of the involved objects and the acceleration towards each other as well as the hard constraints of the maximum length. I.e., attaching to a fix point while moving past it will lead to a circular turn with radius = max length, two moving bodies will circle each other etc. Hooks is assumed to excert it's force to the center of the player capsule (approximated center of mass) - the attachment point at the end of the arm (top right shoulder slot) is purely visual.


* increase self-testing capabilities
  * target: issues that are now only testable/verifyable by a human and should be testable by an agent
  * idea: enable scene-viewer to capture dynamic scenes with any initial state and an input trajectory (commands over time) to enact any dynamic behavior (including multi-agent behavior, i.e., commands from multiple "connected" agents that also start at given initial states)
  * logical pre-requisite (deterministic recomputablity) should be given, if not, this identifies issues in the architecture that need to be tackled anyhow!

weapon pass
* loadout screen improvements
  * web-version shall be refined to resemble in-game loadout screen more.
  * esc-menu version (raw cfg viewer/editor) shall hint at loadout screen (N by default)
  * in-game loadout screen shall get a visual overhaul
    - two column layout, choose things left, see stats right
    - if you select the armor, you see the hitpoints, energy, mass, available weapon capacity... on the right
    - then you have the number of slots -> remember the slots are not bound to the weapon size
    - the counter on the right shows, e.g., 0/1 heavy weapons (for a heavy that did not select a heavy weapon in any slot)
    - the stats of the last selected weapon is shown below the armor stats on the right
    - arm defaults to "utility" and then has the grenade submenus, if it is de-selected there is a warning on the right that says: you cannot carry/return the flag without utility arm    

* add shock payload to grenade, check if forced flag drop mechanic is implemented for kinetic, make sure shock and kinetic drop the flag on enemies, both differently, as described in the csv.
* fix the standing mine findings:
  - no friend or foe detection
  - arm after 3s (blink red once, beep once)
  - after being armed: once somebody comes into capture radius: blink red repeteadly, double beep once
  - the hover variant shall really hover in mid air. => throw as usual but grenade has no gravity affecting it (like disc) and slows down rapidly (huge air drag); stays mid air in its position (may have bounced of a surface/wall) and activates as described for "normal" mine
  - mine color is dark brown
  
findings:

* return trajectory of throwing arm (after the throw) looks implausible, make sure it is a valid animation. if possible, allow transitioning directly into the next throwing position (setting the target position and letting the algorithm get you the correct transition from any starting position?)

* flagstands are not accessible on all maps, make a pass over all maps and add accessible flagstands

* rail magazine still orange (not bright green)
* rail trail sometimes not spawning from ego/firing position but some meters ahead
* spawn zones not drawn anymore on spawn-picker view
* reload for magazine based weapons shall get animated like charging the arm -> overlay bar and then all blibs are full (except: keep shotgun as is (where 2 parallel blibs reload), it is only a "visually" magazine-based weapon and the current style reflects that perfectly)
* major issue: any shot projectile behaves unexpected for the user.
  * we have the realistic fireing starting position (at the weapon) and perfect final position (crosshair hits targets exactly in infinite distance) BUT
  * a user expects to hit in the close vicinity if the crosshair is on target.
  * 

• tutorial: major rework (once again):
  • map shall model all zones (and their respective spawn zones) directly, tutor only uses these zones
  • target zones are also visible in 2d
  • use a pop-up dialog to set name rather than chat (user where overwhelmed by too much happening and missed the chat)
  • once the name is set (and colors, plus maybe some more in initial settings) write down the names configs (all copies from default) and set it s the active set
  • split first left, then right as tasks (with visible target zones), then jump (as is), ski (as is), jet (as is), then jump over valley (as is, geometry might change and zone, but if it is editable from the map editor, the tutor shall not require any change)
  • ego shall get the pistol as first weapon, first entrance shall be blocked by 3 boxes w/o shield, then a hall; second entrance is blocked by a shielded box, after first damage: popup with explanation regarding shield regeneration -> player gets disc launcher; through the cleared next entrance, next empty hall, next entry is blocked with multiple non-shielded and shielded boxes, after first damage to those: popup with grenade arm explanation (hold to charge, release to throw, n carried), player gets their grenades; boss is then in next room (fix shotgun not firing bug that persists still)

• Windows pipeline:
  • we fixed some bazel issues (see commit), make sure to don't run into similar trouble next time! 
  • default path to C is bad, assumed multiple times: rewrite to detect or query the repo path.
  • add shortcut to the configure launcher which the user could place on their desktop (can we determine the desktop location from the script and ask the user if he wants one and then add it (or not))
• two-machine test over the Internet did NOT work. Windows machine could connect to self host via dedicated serve and connect to localhost, but neither Windows could find the Linux server, nor the other way around (tested with IPv4 on default port)
  • I then tested connecting to my own Internet ipv4 -> fails
  • I then tested connecting to my own intranet ipv4 -> works (still shows the 10ms fake delay?)
