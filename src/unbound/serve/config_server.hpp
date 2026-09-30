#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "src/unbound/platform/socket_types.hpp"

namespace unbound {

/// \brief A start action chosen in the panel -- the game's front door: play locally, host a
///   listen-server, connect to an address, or run the dedicated server.
struct StartAction {
    enum class Mode { k_local, k_host, k_connect, k_serve, k_tutorial };
    Mode mode = Mode::k_local;
    std::string address;  ///< k_connect only: "ip" or "ip:port".
};

// The browser-served config UI: the binary embeds this tiny HTTP server, the
// browser edits per-domain config text (configs/<name>.<domain>.cfg) against
// a config DIRECTORY, and a start action hands control back to the native
// binary. The page is tabbed (player / settings / hud / bindings / loadouts /
// play / serve); bindings capture real key/mouse presses in the browser and
// store SDL scancode names; the Play tab can query a running server's
// name/map/player-count (the out-of-band k_server_info protocol).
//
// Endpoints:
//   GET  /                       the config UI page (embedded HTML/JS)
//   GET  /config                 merged current-selection text (convenience:
//                                 the six active domain files as one blob)
//   POST /config                 replace all six active domain files from one
//                                 blob; responds with parse warnings, then one
//                                 "<key>: <message>" line per HUD grammar error
//                                 of the player layout (hud_element_N) and the
//                                 spectator layout (spectator_element_N)
//   GET  /schema                 field key/section/kind/constraints/default
//                                 as JSON, so the page renders itself
//   GET  /configs                JSON {domain: [discovered names...]}
//   GET  /configs/<domain>/<name>   that saved config's raw text; 404 if the
//                                 name/domain is invalid or the file is absent
//   POST /configs/<domain>/<name>   validate name/domain/body, write the
//                                 file; 400 on a cross-domain key, else parse
//                                 warnings (same response shape as /config; a
//                                 hud save also lists both layouts' grammar
//                                 errors, the file is saved regardless)
//   POST /configs/active          body is active.cfg text (domain = name per
//                                 line); writes the active-selection file
//   GET  /crosshairs               JSON array of discovered crosshair names (default first)
//   GET  /crosshairs/<name>        that crosshair file's raw text; 404 on an invalid name or
//                                 an absent file
//   POST /crosshairs/<name>        write the body verbatim as configs/<name>.crosshair.cfg;
//                                 404 on an invalid name; else "saved <path>" plus one
//                                 "line N: <message>" per parseCrosshairFile error (the file
//                                 is saved regardless, like an invalid hud_element line)
//   GET  /crosshair_selectors      JSON {"weapons":[{"token","family","kind"|null,"name"},…]}
//                                 for every weapon::WeaponType but none, in enum order -- the
//                                 browser's copy of the crosshair cascade
//                                 (physics/weapon_table.hpp)
//   GET  /loadout_tables           JSON {"suits":[{"token","name","hitpoints","shield","energy",
//                                 "regen","mass_kg","thrusters","grenades","slots",
//                                 "capacity":{"sidearm","small","medium","large"}}…],
//                                 "weapons":[{"token","name","category","profile","dps",
//                                 "shot_damage","rate","speed_kph","splash_m","magazine",
//                                 "reload_s","arm_only"}…],
//                                 "melee_weapons":[{"token","name","shock","energy_cost",
//                                 "shock_damage_percent","overcharge_s"}…],
//                                 "arm_items":[{"token","name","flag_capable",
//                                 "capacity":{"light","medium","heavy"}}…] ("capacity" is
//                                 `armCapacity` of that suit and item),
//                                 "chassis":[{"token","description"}…],
//                                 "payloads":[{"token","description"}…], "warning":"…"} --
//                                 the loadouts tab's own copy of the suit/weapon/melee/arm-item/
//                                 grenade tables, built from physics/loadout_stats.hpp
//                                 (PLAN-loadout-screen-v2). "chassis"/"payloads" are in enum
//                                 order; each "description" is `grenadeChassisDescription` /
//                                 `grenadePayloadDescription` verbatim. "weapons" never lists a
//                                 melee-category token (`weaponStats`'s own \pre requires `pellets
//                                 > 0`, which no melee-category row has) -- the melee slot's own
//                                 choices (today "melee"/"shock_lance") live in "melee_weapons"
//                                 instead (PLAN-night8-shock-lance). Each "melee_weapons" entry's
//                                 "shock" is whether that row's `weapon::Melee::shock` is set (the
//                                 shock lance, not the default blade); "energy_cost" is that row's
//                                 own `weapon::Melee::energy_cost` (0 for the blade);
//                                 "shock_damage_percent" and "overcharge_s" are
//                                 `physics/shock.hpp`'s
//                                 `k_shock_damage_percent_of_energy`/`k_overcharge_ns` (in seconds)
//                                 when "shock" is true, 0 otherwise -- a hit's actual armor damage
//                                 is computed at hit time from the TARGET's own current energy
//                                 (`shockHitpoints`), so it is not a number this table can carry.
//   POST /query                  body "ip[:port]" -> ask that server who it
//                                 is (k_server_info)
//   POST /overview                body "ip[:port]" -> that server's live overview
//                                 (k_overview) as JSON {"ok":true,...} or
//                                 {"ok":false,"error":"..."}; ~200 ms budget
//   POST /overview_terrain        body "ip[:port]" -> its once-per-map shading
//                                 (k_overview_terrain) as JSON; ~400 ms budget
//   POST /start                  body "local" | "host" | "connect <addr>" |
//                                 "serve" -> hand the action to the launcher;
//                                 the panel KEEPS serving, so one browser
//                                 window can start a dedicated server and
//                                 then join it any number of times. body
//                                 "quit" closes the panel.
//
// Deliberately simple: binds the LOOPBACK interface only (a local control
// panel, unlike the game transports), one blocking connection at a time,
// Connection: close.
class ConfigServer {
   public:
    /// \brief Binds 127.0.0.1:`port` (0 = OS-assigned; see `port()`).
    /// \throws std::runtime_error on socket failure.
    explicit ConfigServer(std::uint16_t port = 0);
    ~ConfigServer();

    ConfigServer(ConfigServer const&) = delete;
    ConfigServer& operator=(ConfigServer const&) = delete;

    /// \brief The bound loopback port -- the OS-assigned one if the constructor was given 0.
    std::uint16_t port() const;

    /// \brief Serves the panel against `config_dir` (the six-domain config directory, e.g.
    ///   "configs").
    /// \detail Every start action is handed to `launch` (which spawns a game/server instance and
    ///   returns a one-line status shown in the browser); serving continues until the page's quit
    ///   action (or a broken socket).
    void servePanel(std::string const& config_dir,
                    std::function<std::string(StartAction const&)> launch);

   private:
    platform::SocketHandle m_listen_fd = platform::k_invalid_socket;
};

}  // namespace unbound
