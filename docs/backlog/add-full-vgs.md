the vgs-menu shall be extended as follows:

differently to the classic version, our version will be "grid-based", where the default grid keys are Q-T (top row), A-G (middle row) and Z-B (bottom row).
These keys shall be rebindable (voice_top_1-5, voice_mid_1-5, voice_bot_1-5)

top level:
V: vicinity
G: global
B: basics
F: flag
R: role
C: compliment
T: taunt

role is role-based mode only (currently only ctf) and needs to know the player's chosen role.

* vicinity (no global chat, just voice in vicinity):
  VVQ: Quiet
  VVW: Wait
  VVE: Move
  VVR: Oops
  VVT: Thanks
  
  VVA: Anytime
  VVS: Shazbot
  VVF: Wohoo
  VVD: I don't know
  VVG: Hi
  
  VVZ: Yes
  VVX: No
  VVC: Sorry
  VVV: Help
  VVB: Bye

* global (global chat, global voice):
  same as vicinity, but with a G as second

* basics (team chat, team voice):
  same as global or vicinity, but B as second

* flag (team chat, team voice):
  VFD: Defend our flag!
  VFF: I have the flag!
  VFG: Give me the flag!
  VFR: Retrieve our flag!
  VFS: Our flag is secure!
  VFT: Take the flag from me!

* taunt (global chat, global voice):
  VTA: Awww, that's too bad!
  VTB: Is that the best you can do?
  VTG: I am the greatest!
  VTT: THAT was graceful!
  VTW: When will you learn?

* compliment (global chat, global voice):
  VCA: Awesome
  VCG: Good game
  VCC: Nice move
  VCS: Great shot
  VCR: You rock!


* role (team chat, team voice):
  * capper:
    VR<key><key><num>, where
      keys:
        W: front
        S: back
        A: left
        D: right
        Q: west
        E: east
      num: 
        1:  5 seconds
        2: 10 seconds
        ...
        9: 45 seconds
      results, e.g., in: Grabbing, back to front, in 20s
    VR<key><num>, where
      keys:
        W: front
        S: back
        A: left
        D: right
        Q: west
        E: east
      num: 
        1:  5 seconds
        2: 10 seconds
        ...
        9: 45 seconds
      results, e.g., in:" Grabbing, exit west, in 10s"
    VRR: I will capture the enemy flag!
    VRF: Clear the enemy flag stand!
    VRC: Cover me!
      
  * offense:
    VR<key>, where
      keys:
        W: front
        S: back
        A: left
        D: right
        Q: west
        E: east
      results, e.g., in: "Attacking via east"
    VRR: I will attack!
    VRF: What is the flag-grab time?
    VRC: Enemy stand is clear.

  * defense:
    VR<key>, where
      keys:
        W: front
        S: back
        A: left
        D: right
        Q: west
        E: east
      results, e.g., in: "Roaming east"
    VR<num>, where
      num:
        1: 5 seconds
        ...
      results in: "Enemy capper incoming in num seconds!"
    VRR: I will defend!
    VRF: Spot the enemy flag capper!
    VRC: Our stand is clear.

  * on flag:
    VR<key>, where
      keys:
        W: front
        S: back
        A: left
        D: right
        Q: west
        E: east
      results, e.g., in: "Incoming from east"
    VR<num>, where
      num:
        1: 5 seconds
        ...
      results in: "Enemy capper incoming in num seconds!"
    VRR: I will stay on flag!
    VRF: Spot the enemy flag capper!
    VRC: Our stand is clear.

follow ups: 
- investigate sources for the voice lines (should be available from t1/t2/ta, except some of the new role-dependent ones)
- add on-screen timer: for offense or defense: own or spotted times, max two timers at the same time, time from same peson overwrites that ones timer.


