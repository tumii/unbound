* loadout manager:
  * add description for explosive types
  * taken slots can read, e.g., 2/1 small; visualization could be improved:
    ```
    sa o
    s  o o
    m  o o o
    l  o o o o
    ```
    and then x out the blibs, e.g., with 2 m weapons, the first three signs in the last 2 rows
    (may use utf8 signs rather than "o" and "x", or whatever nice rendering the gui framework gives us for this)
    could also draw the slot number before the category, so the user directly sees which row they affected

* stats menu: reconnecting player is still grayed out

* for magazine-based weapons: disrupt off-hand reload when switching from off-hand to in-hand if (and only if) the magazine was not completely empty (i.e., if there are 10 of 12 bullets in the magazine, right now I switch to another weapon, passive reload start, I switch back, and cannot fire due to reload in process => this is unexpected. simply cancel the reload while swapping the weapon, if the magazine is not empty; if it is empty, keep reloading (with in-hand speed))

* make sure the overcharged effect damage ring is active for the whole duration at good brightness (I had the feeling it was too easy to overlook)

* dash balance:
  * currently too strong (esp. for light), needs to go back to "as much impulse as X energy would have brought" (light could dash 3 times, medium 2 times, heavy 1 time)
  * the overcharge must stop the regeneration for minimum the time the regen would have taken to recharge as much energy as it took to dash
  * target is that dashing is never more energy efficient than pure jetting, but gives the advantage of a short burst of speed (for course correction, dodging) at the cost of overall slightly less overall effect (not dramatically less)

* minimap:
  * ego view direction shall not be drawn as a line, but rather two lines (starting at the outer ring, outwards) that show the actual fov