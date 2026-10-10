# Carrier position + attach_offset not range-checked

Area: netcode
Where: carrier position + attach_offset (wire-supplied)

The carrier's own `position` is wire-supplied and not range-checked before `position + attach_offset`; the same holds for every position add. A hostile or corrupt value can overflow the integer add. Range-check wire positions at decode and make position adds saturating or checked.
