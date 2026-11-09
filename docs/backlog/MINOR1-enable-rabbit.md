  add a server config settings:
  - flag kill modifier
  - flag hold score
  
  applies for ffa/tdm.
  
  kill modifier is a two-tuple: multiplier for the player that holds the flag and all that do not for any kill (for instance, with 1:0, only the person holding the flag can score, with 2:1, the holder's kill count double)

  hold score is points per second held.

  add server configs that is shipped by default:
  - rabbit 
    map: rabbit_hole
    mode: ffa
    flag kill modifier: 10:0
    flag hold modifier: 1
    score limit: 300
  - ftdm
    map: rabbit_hole (for now)
    mode: tdm
    flag kill modifier: 2:1
    flag hold modifier: 0 (default)
    score limit: 50
