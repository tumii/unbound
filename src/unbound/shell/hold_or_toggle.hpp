/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

namespace unbound::app {

/// \brief A shell key that is either held or toggled: `active` is what the frame uses.
struct HoldOrToggle {
    bool active = false;
    bool previous_level = false;
};

/// \brief Advances `key` by one frame with the key's current `level`.
/// \pre `key` is non-null.
/// \detail Hold mode (`toggle == false`): active = level. Toggle mode: active flips on a rising
///   edge (level true, previous_level false) and is otherwise kept. previous_level = level
///   afterwards in both modes. Switching modes keeps the stored `active` until the next update,
///   whose mode rule then applies. Returns the new `active`.
inline bool updateHoldOrToggle(HoldOrToggle* key, bool level, bool toggle) {
    if (!toggle) {
        key->active = level;
    } else if (level && !key->previous_level) {
        key->active = !key->active;
    }
    key->previous_level = level;
    return key->active;
}

/// \brief Advances the laser key `key` by one frame and returns the `laser_held` the controls
///   carry.
/// \pre `key` is non-null.
/// \detail With `guided_current` false (the current slot is not a guided carrier,
///   `guidedCarrierCurrent`) this is `updateHoldOrToggle(key, level, toggle)`, the hand-weapon
///   hold or toggle laser. With `guided_current` true the raw `level` is returned and only
///   `key->previous_level = level` is stored (`active` is kept for when a hand weapon is current
///   again): there the sim toggles the guided latch on every press (`nextGuided`), so the key
///   must reach it as pressed and released whatever `toggle` says. The hand-weapon laser the
///   shell previews is `!guided_current && result`.
inline bool updateLaserKey(HoldOrToggle* key, bool level, bool toggle, bool guided_current) {
    if (!guided_current) return updateHoldOrToggle(key, level, toggle);
    key->previous_level = level;
    return level;
}

}  // namespace unbound::app
