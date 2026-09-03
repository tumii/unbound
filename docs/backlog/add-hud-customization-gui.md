- hud elements shall be configurable
- elements can be enabled/disabled and configured
- we start with placing/enabling
  - the ego state (health etc) -> these are three bars that are placed and the box around it separately
  - weapon box -> same here, weapons list, and box configurable
  - speed bar (note that user _could_ place an element multiple times, e.g., a speed bar on the left and the right)
  - chat box
  - framecounter
  - pingcounter
  - debug vector box.
  - crosshair (user shall be able to define any number of lines as their crosshair (with start and end point, thickness and color and opacity; also allow circle primitives with border and fill color -> all colors shall have transparency layer))
- define a fitting vocabulary to define these, e.g., in yaml form.
- the target ist that the hud-customization-gui also has a preview of how it looks, optimally, one should even be able to drag and drop elements (updating the numbers). a color picker shall be used, too, but the user can always manually put in the color codes/opacity, aswell as the coordinates.
- speaking about coordinates: user shall be able reference left/right/top/bottom/center/all corners of the screen and define the the anchor of the elements (north, west, northwest, etc.) and define distances to them (making configs resolution agnostic)
- font size and at some point font type shall also be configurable, but size suffices for this first version.
- free text fields are a base element, too.
- keymap (e.g., overlay of movement buttons pressed) is available, weapons may have their keys rendered next to them.
- bars can be vertical or horizontal, text optional configurable

=> the gui will get a DSL that is converted to imgui code. Derive the vocabulary from what I wrote and determine if something is missing, or something is too hard to achieve in a simple way and shall be postponed.