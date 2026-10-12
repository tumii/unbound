- overall, there are 3 colors in the palette:
  1) team color (currently, red/blue)
  2) player color
  3) effect color
- everything has a default color (weapons, projectiles etc.) but there shall also be the option to override them locally via config.
- color options shall be
  * default (every color as set/default)
  * canonical (team and effect color set to canonical colors fore DEEP/CORE; player color mixed into canonical color)
  * override: fine-grained settings to overrule colors (mixin with percent)
    - separate for own team/enemy team:
      - can override team/player/effect colors
      - can override all projectile colors
- with this plan, also adapt the default colors and names for teams/flags etc.
  - CORE: (former team 1)
    * team color:  Dark Slate Blue: #303E55
    * canonical effect color: Glacial Teal: #35B6A4
    * canonical player color: Ice Cyan: #55CDEB
  - DEEP: (former team 2)
    * team color:  Dark Gunmetal: #383B40
    * canonical effect color: Molten Gold: #F2C14E
    * canonical player color: Forge Orange: #F0783C
- team color is new, it shall be applied as follows:
  - armor base color
  - deployables base color
  - mixed 50% into color of buildings belonging to a team
    -> this is a feature for a plan after this one landed: mark buildings that clearly belong to a team as belonging to it in the map format; the grid lines shall mix the team's effect color into in; the outlines of team-buildings shall use the teams effect color in full brightness
  - hud: transparent backgrounds of the elements
- effect color is used for
  - thrusters (and their idle glow)
  - shields 
  - the flag cloth
  - hud: outlines in "team color"
  - spawn zones coloring in overview map
- player color:
  - targeting laser (of player and their deployable marker)
  - armor: all glowing/permissive elements apart from the thrusters
  - hud: name in event stream (bordered in team color)
