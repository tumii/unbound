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

}  // namespace unbound::app
