* default hud update:
    * overall: tighten layout:
        - distance to screen border: 8px
        - distance between fields: 16px
    * health and weapons fields shall have same width
    * weapons: light has an extra row on top that should be trimmed (one slot to many)
    * fit minimap to map size, a shorter size shall not lead to unused space within the border -> border should be shrunk on the smaller side
    * fps+ping on the top, right of the minimap (between minimap and score) horizontal neighbors
    * event log can now span up to the right corner (with the common margins) and reaches down only to the upper end of the right speed bar
* event log messages shorter/smaller
    - (midair over n m) who --WEAPON-> whom (skull)
    - who cratered (skull)
    - who k'ed out (skull)
    - (with n kph/over n m) who grabbed/caught/returned [FLAG] (flagsymbol?)
    - what did I miss?
    - skull symbol/flag symbol should be added, I guess.
    - text in parenthesis is "if applies"
    - who is a player name, aswell as whom
    - WEAPON is the colored weapon tag, FLAG is the colored FLAG tag (CORE/DEEP FLAG)
    - since the text is right-aligned, the symbols should line up, the optional/bonus text is in front so if it is clipped (due to lengthy names, upscaled UI, only bonus stuff is lost)
* voting: add hud path -> in vgs menu
    - pop it open for an active question/vote
    - add stats (2 for, 2 against, 5 not voted -> as single bar (left green, right red, central gray, comparted with vertical lines per player (or as separate small bars each, like the grenade blibs)))
    - key-combos vy/vn vote yes/no;
    - also add vr for readying up/unreadying
    (those 2 additional V-menu options are only available during vote/warmup)