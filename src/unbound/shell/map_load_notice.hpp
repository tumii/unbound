/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// The "loading <map> (<mode>)" box the client shows around its blocking session-map load
// (app/shell_panels.hpp's drawMapLoadBox): its text and the state machine that defers the load by
// one presented frame and keeps the box up for a hold afterwards. Pure leaf: no SDL, no ImGui.
namespace unbound::shell {

/// \brief Wall time the box stays up after the load, ns (engineering: long enough to read two
///   words after a load that takes one frame).
inline constexpr std::int64_t k_map_load_box_hold_ns = 1'000'000'000;

/// \brief The map's short name from a session map name: the text after the last '/', without a
///   trailing ".ubdmap". "maps/ubd_drop.ubdmap" gives "ubd_drop"; "ubd_drop" gives "ubd_drop"; ""
///   gives "";
///   ".ubdmap" gives "".
[[nodiscard]] inline std::string mapStemOf(std::string_view map_name) {
    constexpr std::string_view k_extension = ".ubdmap";
    std::size_t const slash = map_name.rfind('/');
    std::string_view stem = slash == std::string_view::npos ? map_name : map_name.substr(slash + 1);
    if (stem.size() >= k_extension.size() &&
        stem.substr(stem.size() - k_extension.size()) == k_extension) {
        stem.remove_suffix(k_extension.size());
    }
    return std::string(stem);
}

/// \brief The box's line: "loading <stem>" followed by " (<mode>)", stem = mapStemOf(map_name);
///   with an empty `mode_name` exactly "loading <stem>".
[[nodiscard]] inline std::string mapLoadText(std::string_view map_name,
                                             std::string_view mode_name) {
    std::string text = "loading " + mapStemOf(map_name);
    if (!mode_name.empty()) {
        text += " (";
        text += mode_name;
        text += ")";
    }
    return text;
}

/// \brief The box's state between frames. Default: nothing pending, nothing shown.
struct MapLoadState {
    std::string pending;                       ///< the announced name a load is owed for, or empty
    bool box_presented = false;                ///< the box was submitted in an earlier frame
    std::optional<std::int64_t> loaded_at_ns;  ///< when the last load finished
    std::string shown;                         ///< the map name the box names
};

/// \brief What one frame does.
struct MapLoadFrame {
    bool load_now = false;  ///< run the blocking load of `announced` in this frame
    bool draw_box = false;  ///< submit the box this frame, naming MapLoadState::shown
};

/// \brief One frame's decision, called once per frame before the load.
/// \detail `announced` is the session's map name, `current` the loaded one.
///   - `announced` empty or equal to `current`: pending and box_presented clear; nothing is
///     loaded; the box is drawn exactly while loaded_at_ns is set and now_ns - *loaded_at_ns <
///     k_map_load_box_hold_ns (at the hold it is gone and loaded_at_ns clears).
///   - `announced` differs from `current` and from `pending` (a new announcement, also one
///     replacing an earlier pending name): pending = shown = announced, box_presented = false,
///     loaded_at_ns clears; the box is drawn, nothing is loaded this frame.
///   - `announced` differs from `current` and equals `pending`: with box_presented false the
///     box is drawn and nothing is loaded; with box_presented true both load_now and draw_box
///     are set.
///   stepMapLoad never sets box_presented: the caller does, through markMapLoadBoxPresented, in
///   every frame that really submitted the box. So a load always follows at least one frame
///   that showed the box.
[[nodiscard]] inline MapLoadFrame stepMapLoad(MapLoadState& state, std::string_view announced,
                                              std::string_view current, std::int64_t now_ns) {
    MapLoadFrame frame;
    if (announced.empty() || announced == current) {
        state.pending.clear();
        state.box_presented = false;
        if (state.loaded_at_ns.has_value()) {
            if (now_ns - *state.loaded_at_ns < k_map_load_box_hold_ns) {
                frame.draw_box = true;
            } else {
                state.loaded_at_ns.reset();
            }
        }
        return frame;
    }
    if (announced != state.pending) {
        state.pending = std::string(announced);
        state.shown = state.pending;
        state.box_presented = false;
        state.loaded_at_ns.reset();
    }
    frame.draw_box = true;
    frame.load_now = state.box_presented;
    return frame;
}

/// \brief A map the session thread is loading right now, as its thread publishes it.
struct SessionMapLoad {
    std::string map_name;   ///< the session map name being loaded ("maps/<stem>.ubdmap")
    std::string mode_name;  ///< the mode the new map runs, modeName of its ModeKind
};

/// \brief One frame's decision when the session thread may itself be loading `loading`; called
///   once per frame before the load, in place of stepMapLoad.
/// \detail - `loading` non-empty and different from `current`: the box names `loading` and
///     nothing loads: when `loading` differs from `state.pending`, pending = shown = loading,
///     box_presented = false and loaded_at_ns clears; then draw_box = true, load_now = false
///     (whatever `announced` says).
///   - otherwise exactly `stepMapLoad(state, announced, current, now_ns)`.
///   So when the session finishes and announces the same name with `loading` empty, a box that
///   was presented loads in that very frame (pending == announced, box_presented true). A
///   failed session load (loading clears, `announced` stays `current`) drops pending, and the
///   box disappears without a hold. `loading == current` is treated as no load.
[[nodiscard]] inline MapLoadFrame stepSessionMapLoad(MapLoadState& state, std::string_view loading,
                                                     std::string_view announced,
                                                     std::string_view current,
                                                     std::int64_t now_ns) {
    if (loading.empty() || loading == current)
        return stepMapLoad(state, announced, current, now_ns);
    if (loading != state.pending) {
        state.pending = std::string(loading);
        state.shown = state.pending;
        state.box_presented = false;
        state.loaded_at_ns.reset();
    }
    MapLoadFrame frame;
    frame.draw_box = true;
    return frame;
}

/// \brief The box was submitted this frame: box_presented becomes true when a load is pending.
inline void markMapLoadBoxPresented(MapLoadState& state) {
    if (!state.pending.empty()) state.box_presented = true;
}

/// \brief The load of state.pending finished at `now_ns`: pending and box_presented clear,
///   loaded_at_ns = now_ns; `shown` stays, so the box keeps naming the map during the hold.
inline void noteMapLoaded(MapLoadState& state, std::int64_t now_ns) {
    state.pending.clear();
    state.box_presented = false;
    state.loaded_at_ns = now_ns;
}

}  // namespace unbound::shell
