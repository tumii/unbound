#pragma once

#include <string>
#include <vector>

namespace fpsz {

// User configuration, read at launch. This module is deliberately SDL-free
// and sim-free: key bindings are stored as SDL scancode NAMES (strings like
// "A", "Left Ctrl") and resolved to real scancodes at the app edge (main.cpp),
// so the config core stays testable headlessly and the same data can later
// round-trip through the browser config UI unchanged.
//
// player_name / player_color / effect_color are join-time METADATA (never
// 100 Hz sim state): announced at join and broadcast via the host's roster,
// so every screen shows the same names/colors. Custom loadouts will join
// this struct the same way.
struct GameConfig {
    // -- Video --
    int window_width = 1280;
    int window_height = 720;
    double max_render_fps = 240.0;
    // Render backend: "2d" (the SDL_Renderer slice view) or "3d" (the SDL_GPU
    // path). Default "2d" pending an explicit switch-over (see ISSUES.md).
    // Any other value warns and keeps the default.
    std::string render_mode = "2d";
    // View mode at launch: "side" (the classic slice chase view), "third"
    // (third-person mouselook, free heading) or "first" (first-person eye view,
    // free heading). Any other value warns and keeps the default. CLIENT
    // presentation, toggled live via bind_toggle_view / bind_toggle_slice_view
    // below. "third"/"first" additionally require render_mode = 3d AND local
    // (non-networked) play -- otherwise the app ignores it with a printed
    // reason.
    std::string view_mode = "side";

    // -- Player identity --
    std::string player_name = "player";
    // 0-255 each ("player_color = #RRGGBB" in the file). Defaults to the
    // prototype's ego green.
    int player_color_r = 76;
    int player_color_g = 204;
    int player_color_b = 127;
    // Join metadata like player_color ("effect_color = #RRGGBB"), propagated
    // through the roster: the color of the skiing capsule-bottom glow and the
    // jet trail. Defaults to a readable cyan.
    int effect_color_r = 51;
    int effect_color_g = 204;
    int effect_color_b = 255;

    // -- World / net --
    std::string map_path = "maps/rolling_hills_1600x1600.fpsmap";
    int net_port = 7777;

    // -- Serving (listen-server AND the dedicated `--serve` runnable) --
    // Shown in the server browser / Play tab via the k_server_info query.
    std::string server_name = "fpsz server";
    // Enforced once multi-joiner lands (the host serves ONE joiner today);
    // carried in server info from day one so browsers can display it.
    int max_players = 8;
    // Whether a served session clamps every client to a shared plane. "none"
    // (default) = unclamped: each client's view decides its heading (third/
    // first get free mouselook heading). "y0" = clamped to the fixed y=0
    // slice, reproducing the old shared-slice networked play. The listen-host
    // and the dedicated --serve both honor this and announce it to joiners.
    std::string server_clamp = "none";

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
    Binding bind_move_left{"Left", "A"};
    Binding bind_move_right{"Right", "D"};
    // Free-heading second movement axis (unclamped sim mode; ignored by the 2D
    // slice sim). Defaults W/S.
    Binding bind_move_forward{"W", ""};
    Binding bind_move_back{"S", ""};
    Binding bind_jump{"Up", "Left Ctrl"};
    Binding bind_ski{"Down", "Space"};
    // Mouse Right only: W belongs to bind_move_forward (a W default here would
    // make holding forward also flip the jet modifier in free-heading mode).
    Binding bind_jet{"Mouse Right", ""};
    // Toggles first <-> third live, mid-life (no respawn); from side it enters
    // the last-used of the two (default third). 3D + local play only.
    Binding bind_toggle_view{"Z", ""};
    // Toggles side <-> the last-used mouselook view (third/first) live.
    // (Pressing it again is also meant to flip the side view between the 2D
    // and 3D render backends -- blocked on the runtime backend swap, see
    // ISSUES.md "Runtime 2d <-> 3d backend switching".)
    Binding bind_toggle_slice_view{"X", ""};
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
