General configure page layout:
* lose the SAVE on the bottom -> the save as should just save as the current if no name is put into the field.

* play tab
  * host:
    - add tool tips for each option, e.g., these are not clear (which modes are they used in etc./... during planning, maybe we can get better variable names in the first place)
      - score_limit
      - match_limit
      - map_time_limit_s
      - time_limit_s
    - order:
      - server name
      - map
      - mode
      - number of players
      - score/time limits (see above)
      - friendly fire
      - warmup+intermission
      - record_replays
    - rest move to advanced:
      - team count (should be team count override, since modes usually say how many teams there are (1 for ffa, 2 for everything else atm.))
      - server clamp to the very bottom
* configure tab
  * all true/false flags shall get a checkbox rather than a string
  * crosshair tab : zoom dropdown shall be closer to "zoom:" and further away from resolved via.

