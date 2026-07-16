#pragma once

#include <string>
#include <vector>

namespace fpsz {

// User configuration, read at launch ("config as data", plan item 13). This
// module is deliberately SDL-free and sim-free: key bindings are stored as
// SDL scancode NAMES (strings like "A", "Left Ctrl") and resolved to real
// scancodes at the app edge (main.cpp), so the config core stays testable
// headlessly and the same data can later round-trip through the browser
// config UI (plan item 14) unchanged.
//
// player_name / player_color are join-time METADATA (never 100 Hz sim
// state): today the color tints the local ego and the name is carried but
// unused; when the join handshake learns to transmit them (roadmap item 16
// direction), the wire work is additive -- nothing here changes. Custom
// loadouts will join this struct the same way.
struct GameConfig {
    // -- Video --
    int window_width = 1280;
    int window_height = 720;
    double max_render_fps = 240.0;
    // Render backend: "2d" (the SDL_Renderer slice view) or "3d" (the SDL_GPU
    // path). Default "2d" until the 3D renderer reaches parity
    // (docs/PLAN-3d-render.md). Any other value warns and keeps the default.
    std::string render_mode = "2d";
    // View mode at launch (docs/PLAN-first-person.md, Phase 2): "side" (the
    // classic slice chase view) or "third" (third-person mouselook, free
    // heading); "first" arrives in Phase 3. Any other value warns and keeps
    // the default. CLIENT presentation, toggled live via bind_toggle_view
    // below. "third" additionally requires render_mode = 3d AND local
    // (non-networked) play -- otherwise the app ignores it with a printed
    // reason (Phase 4 lifts the networked restriction).
    std::string view_mode = "side";

    // -- Player identity --
    std::string player_name = "player";
    // 0-255 each ("player_color = #RRGGBB" in the file). Defaults to the
    // prototype's ego green.
    int player_color_r = 76;
    int player_color_g = 204;
    int player_color_b = 127;

    // -- World / net --
    std::string map_path = "maps/rolling_hills_800x800.fpsmap";
    int net_port = 7777;

    // -- Serving (listen-server AND the dedicated `--serve` runnable) --
    // Shown in the server browser / Play tab via the k_server_info query.
    std::string server_name = "fpsz server";
    // Enforced once multi-joiner lands (the host serves ONE joiner today);
    // carried in server info from day one so browsers can display it.
    int max_players = 8;

    // -- Key bindings --
    // Up to two names per action ("bind_x = Name, Name" in the file; names may
    // contain spaces, hence the comma separator). A name is either an SDL
    // scancode name or one of the mouse buttons "Mouse Left" / "Mouse Middle" /
    // "Mouse Right" / "Mouse X1" / "Mouse X2" (movement actions only -- weapon
    // slots are keyboard-only). An empty name = unbound slot. Fire (left
    // mouse) and aim stay hardwired to the mouse for now.
    struct Binding {
        std::string primary;
        std::string secondary;
    };
    Binding bind_move_left{"A", "Left"};
    Binding bind_move_right{"D", "Right"};
    // Free-heading second movement axis (unclamped sim mode; ignored by the 2D
    // slice sim). Defaults W/S; W deliberately overlaps bind_jet -- harmless
    // while the sim ignores forward/back in clamped mode.
    Binding bind_move_forward{"W", ""};
    Binding bind_move_back{"S", ""};
    Binding bind_jump{"Left Ctrl", "Up"};
    Binding bind_ski{"Space", "Down"};
    Binding bind_jet{"W", "Mouse Right"};
    // Toggles the view mode live, mid-life (no respawn). NOTE: per
    // docs/PLAN-first-person.md, Z's FINAL semantics are `first <-> third`
    // (Phase 3); this interim Phase 2 use -- `side <-> third` -- gets
    // re-scoped then, and the user decides the final side-switch bind.
    Binding bind_toggle_view{"Z", ""};
    Binding bind_weapon_1{"1", "Delete"};
    Binding bind_weapon_2{"2", "End"};
    Binding bind_weapon_3{"3", "PageDown"};
    Binding bind_weapon_4{"4", "Insert"};
    Binding bind_weapon_5{"5", "Home"};
};

// Parses `key = value` lines ('#' comments, blank lines ignored). Unknown
// keys and malformed values leave the default in place and append a
// human-readable note to `warnings` (if given) -- a config typo must never
// take the game down.
GameConfig parseGameConfig(std::string const& text, std::vector<std::string>* warnings = nullptr);

// The canonical text form of a config (comments included) -- what a fresh
// config file is seeded with, and what the browser UI will eventually POST
// back.
std::string serializeGameConfig(GameConfig const& config);

// Loads `path`; a missing/unreadable file yields defaults and a note in
// `warnings`. (Writing the seed file on first run is the app's decision, not
// this module's.)
GameConfig loadGameConfig(std::string const& path, std::vector<std::string>* warnings = nullptr);

}  // namespace fpsz
