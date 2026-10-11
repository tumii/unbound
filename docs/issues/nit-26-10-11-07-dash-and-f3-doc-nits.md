# Dash and F3 comment nits

Area: docs-in-code
Where: src/unbound/app/main.cpp (F3 handler comment), src/unbound/physics/physics_world_test.cc (`expectDashFromRestMatchesTheSuit`), unbound/common/suit/suits.hpp (`k_suits` Doxygen)

Reviewer nits. Done when each is fixed.
- [ ] (a) The comment above the F3 handler names only the force widget and ground normal; F3 also gates the Player Debug window, and its "now" is history wording.
- [ ] (b) `expectDashFromRestMatchesTheSuit` carries an inline `//` comment on the loosened bound (GUIDELINES: no inline comments).
- [ ] (c) The `k_suits` Doxygen states exact whole-dash counts ("(two)", "(one strong one)"), which invites a test to pin tuning; the relation "light affords more dashes per full pool than heavy" is enforced only by `suits_test`, not by a `static_assert`.
