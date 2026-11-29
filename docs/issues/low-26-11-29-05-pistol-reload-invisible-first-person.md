# Pistol reload does not show in first person at level aim

Area: animation
Where: `src/unbound/animation/reload_hand.hpp` (`detail::pistolMagazineCenter`, `pistolMagazineTravel`), `src/unbound/animation/reload_pose.hpp` (side-arm reload hold); `generated/sv/sidearm-reloads/<suit>/pistol/first/160..600.png`

- [ ] (a) At level aim the magazine and the left palm stay below the bottom edge of the first-person view throughout the reload on every suit; the frames match the finished one, so the player sees no sign of a reload. Correct: at least the magazine's bottom and the palm enter the lower edge of the view.
Done when the first-person view shows the magazine or the palm during the pistol reload at level aim.
