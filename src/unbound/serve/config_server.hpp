/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/platform/socket_types.hpp"
#include "src/unbound/serve/map_editor_api.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "src/unbound/world/map_catalog.hpp"

namespace unbound {

/// \brief A start action chosen in the panel -- the game's front door: play locally, host a
///   listen-server, connect to an address, run the dedicated server, play the tutorial, or watch
///   a recorded replay.
struct StartAction {
    enum class Mode { k_local, k_host, k_connect, k_serve, k_tutorial, k_replay };
    Mode mode = Mode::k_local;
    std::string address;      ///< k_connect only: "ip" or "ip:port".
    std::string replay_file;  ///< k_replay only: a file name inside the replays directory that
                              ///< passed isReplayFileName and exists there (no directory part).
};

/// \brief The outcome of one model render: the PNG written, or why not.
struct ModelRenderResult {
    bool ok = false;
    std::string png_path;  ///< ok only: the PNG the render wrote
    std::string message;   ///< !ok only: shown in the page's status line
};

/// \brief The body GET /maps answers: `{"maps":[...]}`, the stems of `catalog.listed` in its
///   order (ascending, as `makeMapCatalog` sorts them), each a JSON string with `"` and `\`
///   escaped. Internal maps (`catalog.all` minus `listed`) never appear. An empty `listed` gives
///   `{"maps":[]}`. Pure.
[[nodiscard]] std::string mapListJson(MapCatalog const& catalog);

/// \brief Whether `name` may be served as a replay file name: at least one character followed by
///   k_replay_file_suffix (".replay.ubd"), and no '/', '\\' or ".." anywhere in it. A name ending
///   in any other suffix (".ubreplay", ".replay", ".ubd") is refused. Pure; says nothing about
///   whether the file exists.
[[nodiscard]] bool isReplayFileName(std::string_view name);

/// \brief The connect page's answer to a server query: four lines, each ending in '\n':
///   1. "other version: <server_name>" when info.version != k_game_version (nullopt included),
///      else "full: <server_name>" when serverFull(info), else "online: <server_name>";
///   2. "version: <V>" when info.version == k_game_version; "version: <V> (yours <C>)" for
///      another version; "version: unknown (yours <C>)" when info.version is nullopt;
///      V = formatGameVersion(*info.version), C = formatGameVersion(k_game_version);
///   3. "map: <map_name>";
///   4. "players: <player_count>/<max_players>" (decimal), followed by
///      ", spectators: <spectator_count>/<max_spectators>" when either of these two is above 0.
/// \detail The page disables Connect while the last answer starts with "other version:" or
///   "full:". Pure.
/// \pre `!info.version || isValidGameVersion(*info.version)` (decodeServerInfo guarantees it).
[[nodiscard]] std::string serverInfoText(ServerInfoData const& info);

// The browser-served config UI: the binary embeds this tiny HTTP server, the
// browser edits per-domain config text (configs/<name>.<domain>.cfg) against
// a config DIRECTORY, and a start action hands control back to the native
// binary. The page has six sections, each with its pages: play (connect / tutorial / gist /
// host), record (replays / recording / routes), settings (game / graphics / sound / hud / input),
// loadouts (loadouts / model), info and editor (the map editor), plus a home page; input bindings
// capture real key/mouse presses in the browser and store SDL scancode names; the connect page can
// query a running server's name/map/player-count (the out-of-band k_server_info protocol).
//
// Endpoints:
//   GET  /                       the config UI page (config_page/config_page.html, embedded at
//                                 build time). The top bar's first element after the
//                                 `nav-home` link is
//                                 `<span id="game-version" title="game version">V</span>` with
//                                 V = formatGameVersion(k_game_version); the page holds no
//                                 `__GAME_VERSION__` marker text. The connect page holds
//                                 `<p class="dim" id="play-version-note" style="display:none">`.
//                                 The page carries the
//                                 watch view's projectile colour table as the literal text
//                                 "const overviewProjectileRgb = [" followed by one "[r, g, b]"
//                                 row per weapon::ProjectileType byte from 0 to k_count - 1 in
//                                 ascending order, rows joined by ", ", each channel a decimal
//                                 0-255 equal to that kind's projectileColor(kind) byte
//                                 (unbound/common/weapon/projectile_palette.hpp), then "];".
//                                 The hud page has three kind buttons with ids
//                                 `hud-kind-player`, `hud-kind-spectator` and
//                                 `hud-kind-crosshair`; the crosshair editor is the element
//                                 with id `crosshair-panel`. The crosshair kind shows only that
//                                 panel; each HUD kind shows the HUD file bar (`cfg-hud`), its
//                                 help text, preview, undo button and rows, and hides the panel.
//                                 An `advanced options` checkbox with id `advanced-toggle`
//                                 ends the sub-tab row; rows of fields whose schema entry has
//                                 "advanced":true carry the class `advanced` and show only while
//                                 it is ticked (they stay in the DOM either way: the page's CSS
//                                 rule `.row.advanced { display:none; }` hides them and
//                                 `body.show-advanced .row.advanced` shows them, the tick
//                                 toggling the class `show-advanced` on `body`); the tick
//                                 persists in the browser's localStorage key `unbound.advanced`
//                                 ('1' on, '0' off, absent = off) and is never a config value.
//                                 Navigation: a top bar `topbar` holds, in this order, the
//                                 wordmark link `nav-home` (aria-label "unbound, home"; its
//                                 only content is one inline <svg> with aria-hidden="true"
//                                 drawing the word "Unbound" in the logo's glyphs, no text),
//                                 the section buttons `nav-play`, `nav-record`, `nav-settings`,
//                                 `nav-loadouts`, `nav-info`, `nav-editor` (each with a
//                                 `data-section` of play / record / settings / loadouts / info /
//                                 editor, a non-empty `title` and `aria-label`, "map editor" on
//                                 `nav-editor`, and as its only content one inline
//                                 <svg> with aria-hidden="true" in the logo's glyph style: no
//                                 text, no character reference), then `player-plate`, then
//                                 the button `panel-quit` (title and aria-label "quit panel";
//                                 its only content is one inline <svg> with aria-hidden="true",
//                                 no text). `panel-quit` occurs once, inside `topbar`; the
//                                 `actions` element holds no quit control. Clicking it asks
//                                 confirm() with the text "Quit the panel? This also closes
//                                 every game and server started from it." and only on OK posts
//                                 "quit" to /start, then replaces the page body with "Panel
//                                 closed." and "You can close this tab.". While the loaded
//                                 editor has unsaved edits the confirm() text goes on with
//                                 " The map editor has unsaved changes; they will be lost.".
//                                 Refresh: on a `visibilitychange` to visible and on window
//                                 `focus` (not while the setup wizard is open, never two at once)
//                                 the page re-reads its state from disk: with no unsaved domain
//                                 edits, the config, active selection, cfg bars, loadouts tab, Play
//                                 lock and nameplate (the crosshair editor is not reloaded);
//                                 with unsaved edits only the active player set's
//                                 tutorial_completed, taken when it reads true and never lowering
//                                 a true, plus the nameplate. No `id`
//                                 value occurs twice in the served page, the inline SVGs' ids
//                                 included. Pages are elements
//                                 `page-<name>` for home, connect, tutorial, gist, host,
//                                 replays, recording, routes, game, graphics, sound, hud,
//                                 input, loadouts, model, info, editor, each carrying class
//                                 `page`; sub-tab
//                                 buttons carry `data-page="<name>"` for every page but home, info
//                                 and editor, which also hide the `subnav` and `actions` rows. The
//                                 page opens on connect, or on editor when its address ends in
//                                 `#editor`; the first-start wizard opens over either. Each
//                                 wizard step, when shown, gives its first input, select or
//                                 button the keyboard focus; closing the wizard on the editor
//                                 page gives it back to `editor-frame`, unless the choice that
//                                 closed it opens another page.
//                                 `page-home` holds the logo's animated shield
//                                 mark (an <svg> with aria-label="unbound", `data-duration-s` and
//                                 SMIL <animate> elements, frozen on the settled mark at its end),
//                                 the page's only <svg> with that label; the full logo (shield and
//                                 word) is not on the page. The page's script plays the animation
//                                 from its start whenever home is shown, pauses it on every other
//                                 page, jumps to its end on a click on it, and shows the end at
//                                 once under `prefers-reduced-motion: reduce`.
//                                 `page-info` holds the iframe `info-frame`, whose src becomes
//                                 "/info?embedded#blog" when the info page is first opened; the
//                                 page carries that literal text. `page-editor` holds the iframe
//                                 `editor-frame` (title "map editor"), whose src becomes
//                                 "/editor/" when the editor page is first opened and is never set
//                                 again or cleared, so the map being edited survives a switch to
//                                 another section; showing the page gives the iframe the keyboard
//                                 focus. Both iframes are as tall as the window less `topbar` and
//                                 `status`, also after either of the two changes its size;
//                                 `page-editor` is as wide as the window, not as the panel's text
//                                 column. The page adds no key of its own for the editor. Choosing
//                                 another player in `player-menu` while the loaded editor has
//                                 unsaved edits (Editor.app.hasUnsavedEdits()) first asks
//                                 confirm() with the text "The map editor has unsaved changes.
//                                 Choose another player and lose them?"; on no, nothing is posted
//                                 and the menu stays open. On yes, once /players/select has
//                                 answered 200, the page reloads and nothing further is asked,
//                                 although the editor itself asks (`beforeunload`) before any other
//                                 unload of the page with unsaved edits.
//                                 Player and effect colours have no
//                                 row outside `player-menu` and `setup-wizard`; both label them
//                                 "player color" and "effect color", and the page contains no "suit
//                                 colour". The tutorial_completed row renders in `form-tutorial` as
//                                 a checkbox; `btn-play-local`, `btn-play-host` and
//                                 `btn-play-connect` are disabled until it is ticked. Field rows: a
//                                 field of kind bool renders as <input type="checkbox"
//                                 id="k_<key>">, ticked for true, and writes true or false; no
//                                 other kind renders as a checkbox (an enum is a <select>). A row
//                                 whose schema entry has "help" carries that text as its `title`
//                                 and the class `has-help`. A row whose schema entry has "modes"
//                                 carries the class `off-mode` and is not shown while the selected
//                                 game_mode is not in that list, with or without the advanced tick;
//                                 its value stays and is saved unchanged. The page's CSS has a
//                                 `.off-mode` class selector. Saving: the page has no global save
//                                 control (it contains no `onclick="save()"`). Each config bar
//                                 (`cfg-<domain>`, `cfg-crosshair`) holds a name field and one
//                                 button labelled "save": with a name it saves the shown values
//                                 under that name and selects it; with an empty name it saves over
//                                 the selected config; when that name is `default` it asks for a
//                                 new name first and saves nothing on cancel. Every launch (Play
//                                 local, Play host, dedicated server, Connect, Start tutorial)
//                                 first writes all domains. The `actions` element holds only
//                                 `setup-resume`. Crosshair kind: the zoom select `crosshair-zoom`
//                                 follows its label `crosshair-zoom-label`. Model tab:
//                                 `model-mesh-armor` is an <input type="checkbox">, ticked by
//                                 default; ticked sends mesh_armor true, unticked false.
//   GET  /favicon.ico            204 with an empty body (the page sets no icon)
//   GET  /info                   (any query string ignored) the info page (embedded HTML,
//                                 served as text/html;
//                                 charset=utf-8): pages `page-<name>` for home (the logo's
//                                 shield mark only), gameplay, equipment (suits and weapons),
//                                 stats (suit table, damage-over-time viewer and weapon table
//                                 from the game's tables), engine, visuals, story, design
//                                 (labelled "a 2013 original": the original design sheets with
//                                 their accepted deviations marked), about, blog. Static: the
//                                 same bytes as
//                                 the build's standalone info.html. The served page reads its
//                                 own location: when the query string has a parameter named
//                                 `embedded` (any position, any or no value), its script adds
//                                 class `embedded` to the `html` element, and the CSS rule
//                                 `html.embedded .wordmark` hides the wordmark; the bytes
//                                 served are the same with or without the query.
//                                 The wordmark (class `wordmark`) holds one inline <svg> with
//                                 aria-hidden="true" drawing the word in the logo's glyphs and
//                                 no text. No `id` value occurs twice in the page.
//   GET  /config                 merged current-selection text (convenience:
//                                 the nine active domain files as one blob;
//                                 writes nothing (readGameConfigFromDomains).
//                                 `player_uid` is empty when the selected
//                                 player file is missing or stores none)
//   GET  /schema                 field key/section/kind/constraints/default
//                                 as JSON, so the page renders itself
//   GET  /configs                JSON {domain: [discovered names...]}
//   GET  /configs/<domain>/<name>   that saved config's raw text; 404 if the
//                                 name/domain is invalid or the file is absent
//   GET  /configs/active          JSON {domain: active name} with all nine
//                                 keys, from readActiveSelection (a missing
//                                 entry reads "default")
//   POST /configs/<domain>/<name>   for a read-only file (isReadOnlyConfigFile:
//                                 any domain of "default", loadouts/tutorial)
//                                 403, body "<name> is read-only; save under
//                                 another name\n"; nothing written
//   POST /configs/<domain>/<name>   validate name/domain/body, write the
//                                 file; 400 on a cross-domain key, else 200
//                                 "saved <path>" plus one line per parse
//                                 warning (a game save also warns when the FOV
//                                 trio is out of order, fovOrderWarning, checked
//                                 on the posted file parsed over the defaults: a
//                                 FOV key missing from the file counts as its
//                                 default, so a file holding only
//                                 fov_min_deg = 100 warns with (100, 90, 110); a
//                                 server save also warns when the places do not
//                                 fit, connectionLimitWarning, checked on the
//                                 posted file parsed over the defaults; a hud
//                                 save also lists both layouts' grammar errors;
//                                 the file is saved regardless). The body is
//                                 written as sent, with one exception: a player
//                                 body whose `player_uid` is missing or empty
//                                 does not blank one the file already stores.
//                                 Of several `player_uid` lines the last one
//                                 counts, so a body whose last one is empty is
//                                 such a body; a value of whitespace only, '\r'
//                                 included, is empty. Then all its `player_uid`
//                                 lines are dropped and the stored one is written
//                                 as the last line, "player_uid = <uid>" and a
//                                 newline. A line is a `player_uid` line whatever
//                                 whitespace, '\r' included, surrounds the key.
//                                 No other endpoint blanks a stored uid:
//                                 /setup/finish rewrites the player file from its
//                                 own values, /setup/player and /players/select
//                                 write player files only where there was none
//   POST /configs/active          body is active.cfg text (domain = name per
//                                 line); writes the active-selection file
//   GET  /maps                   JSON {"maps":[stem...]}: mapListJson of
//                                discoverMapCatalog(maps_dir, or the runtime maps dir when
//                                maps_dir is empty): every *.map.ubd stem not named in
//                                internal_maps.txt, ascending. The host tab's map_path
//                                dropdown offers each stem as the value; a stored
//                                "maps/<stem>.map.ubd" selects that stem's entry.
//   GET  /crosshairs               JSON array of discovered crosshair names (default first)
//   GET  /crosshairs/<name>        that crosshair file's raw text; 404 on an invalid name or
//                                 an absent file, except an absent "default", which answers
//                                 defaultCrosshairFileText() (the text ensureConfigDir seeds)
//   POST /crosshairs/<name>        write the body verbatim as configs/<name>.crosshair.cfg;
//                                 404 on an invalid name; 403 for "default" (read-only, nothing
//                                 written); else "saved <path>" plus one
//                                 "line N: <message>" per parseCrosshairFile error (the file
//                                 is saved regardless, like an invalid hud_element line)
//   GET  /crosshair_selectors      JSON {"weapons":[{"token","family","kind"|null,"name",
//                                 "melee"},…]} for every weapon::WeaponType but none, in enum
//                                 order -- the browser's copy of the crosshair cascade
//                                 (unbound/common/weapon/weapon_table.hpp); "token" is
//                                 weapon::name(type), "family" weapon::describe(type).family,
//                                 "kind" weapon::name(weapon::projectile(type)) for a pellet
//                                 weapon (null otherwise), "name" its display name; "melee" is
//                                 true exactly for weapon::isMeleeWeapon(type), and a melee row's
//                                 cascade has no `default`
//   GET  /loadout_tables           JSON {"suits":[{"token","name","hitpoints","shield","energy",
//                                 "regen","mass_kg","thrusters","grenades","slots",
//                                 "radius_mm" (the suit's capsule radius),
//                                 "capacity":{"sidearm","small","medium","large"},
//                                 "default_loadout":{"melee","weapon_1".."weapon_4","arm_item",
//                                 "grenade_chassis","grenade_payload","arm_weapon"} (the
//                                 suit default's loadout tokens, loadoutTokens)}…],
//                                 "categories":[{"token","rank","pips"}…] (the capacity
//                                 classes sidearm, small, medium, large in that order: "token"
//                                 as in "capacity" and a weapon's "category", "rank" 0..3 the
//                                 class order capacityHolds ranks by, "pips"
//                                 `capacityPipCount`),
//                                 "weapons":[{"token","name","category","profile","dps",
//                                 "splash_dps","hits_to_kill","refill_s","shot_damage",
//                                 "knockback_ns","rate","cooldown_s","speed_kph","splash_m",
//                                 "magazine","reload_s","arm_only"}…],
//                                 "melee_weapons":[{"token","name","shock","energy_cost",
//                                 "shock_damage_percent","overcharge_s","armor_damage",
//                                 "knockback_ns"}…],
//                                 "arm_items":[{"token","name","flag_capable",
//                                 "capacity":{"light","medium","heavy"}}…] ("capacity" is
//                                 `armCapacity` of that suit and item),
//                                 "chassis":[{"token","description"}…],
//                                 "payloads":[{"token","description"}…],
//                                 "grenade_blasts":[{"chassis","payload","name","line"}…],
//                                 "default_deployable":"…", "warning":"…"} --
//                                 the loadouts tab's own copy of the suit/weapon/melee/arm-item/
//                                 grenade tables, built from unbound/game/loadout_stats.hpp.
//                                 "chassis"/"payloads" are in enum
//                                 order; each "description" is `grenadeChassisDescription` /
//                                 `grenadePayloadDescription` verbatim. "grenade_blasts" lists
//                                 every `armThrowBehaviors()` x `armThrowPayloads()` pair in enum
//                                 order (chassis outer), tokens as in "chassis"/"payloads", with
//                                 "name" = the display name of `weapon::armThrowWeapon(chassis,
//                                 payload)` and "line" = `grenadeBlastLine(chassis, payload)`
//                                 verbatim. A
//                                 "weapons" entry's "knockback_ns" is `WeaponStats::knockback_ns`,
//                                 its "dps" and "splash_dps" are `shownDps` of
//                                 `WeaponStats::dps` and `splash_dps`, whole numbers the page
//                                 prints without rounding, its "hits_to_kill" is
//                                 `WeaponStats::hits_to_kill` as an array in `k_suits` order and
//                                 its "refill_s" is `WeaponStats::pouch_refill_s`; a
//                                 "melee_weapons" entry's "armor_damage" is `meleeHitArmorDamage`
//                                 and its "knockback_ns" is `meleeOf(t).hit_impulse` in N·s. The
//                                 embedded page prints the same lines as
//                                 app/loadout_panel_model.hpp, except that it keeps "magazine <n>,
//                                 reload <s> s" on one line: "dps <n>" only when "dps" is above 0,
//                                 "splash dps <n>" only when "splash_dps" is above 0, "hits
//                                 <l>/<m>/<h>" and "refill <r> s" only when "refill_s" is above 0,
//                                 every arm weapon's lines in the arm block under the arm line,
//                                 "knockback <n> N·s" after "per hit", the melee "per hit
//                                 <armor_damage> (armor)" and knockback lines for every melee
//                                 entry, and the matching "grenade_blasts" line under the grenade
//                                 descriptions. The page rounds "refill_s", "shot_damage",
//                                 "knockback_ns" and "speed_kph" with `Math.round` (half up), which
//                                 for these non-negative values equals the native panel's `llround`
//                                 on the refill, per-hit and knockback lines. Strings carry UTF-8
//                                 raw (the "·" in "N·s" is not
//                                 \u-escaped). "weapons" never lists a melee-category token
//                                 (`weaponStats`'s own \pre requires `pellets > 0`, which no
//                                 melee-category row has) -- the melee slot's own choices (today
//                                 "sword"/"shock_baton"/"speed_lance"/"buckler") live in
//                                 "melee_weapons"
//                                 instead. Each "melee_weapons" entry's "shock" is whether that
//                                 row's `weapon::Melee::shock` is set (the shock baton, not the
//                                 default blade); "energy_cost" is that row's own
//                                 `weapon::Melee::energy_cost` (0 for the blade);
//                                 "shock_damage_percent" and "overcharge_s" are
//                                 `unbound/game/shock.hpp`'s
//                                 `k_shock_damage_percent_of_energy`/`k_overcharge_ns` (in seconds)
//                                 when "shock" is true, 0 otherwise -- a hit's actual armor damage
//                                 is computed at hit time from the TARGET's own current energy
//                                 (`shockHitpoints`), so it is not a number this table can carry.
//                                 Every "arm_items" entry also carries "deployable" (bool,
//                                 `isDeployableArmItem`) and, only when true,
//                                 "deployable_label":{"light","medium","heavy"}, each value a
//                                 string
//                                 (`deployableLabel` per suit, unbound/game/deployable_choice.hpp);
//                                 "default_deployable" is `armItemToken(defaultDeployable())`.
//   POST /query                  body "ip[:port]" -> ask that server who it
//                                 is (k_server_info); two round trips: the
//                                 token challenge, then the answer
//   POST /overview                body "ip[:port]" -> that server's overview (k_overview)
//                                 as JSON {"ok":true,...} or {"ok":false,"error":"..."};
//                                 it is as old as the server answers it
//                                 (session/overview_log.hpp). ~400 ms budget (two round
//                                 trips: the token challenge, then the answer).
//                                 The ok answer is one OverviewFrame (overview/overview.hpp):
//                                 {"ok":true,"tick_ns","map_w_mm","map_d_mm","agents":[...],
//                                 "shots":[...],"blasts":[...],"flags":[...]}, all numbers
//                                 integers, positions in world mm. An agent is {"id" (agent_id),
//                                 "x","y" (x_mm, y_mm),"hx","hy" (heading_milli_x/y),"team"
//                                 (team_id),"suit" (SuitType as int),"color" (the team's
//                                 effect colour, world/team_palette.hpp, "#rrggbb")}; a shot
//                                 {"x","y","kind" (ProjectileType as int)}; a blast {"x","y","r"
//                                 (radius_mm), "age_ns","kind" (ProjectileType as int)}; a flag
//                                 {"x","y", "sx","sy" (stand_x_mm, stand_y_mm),"team","home" (1
//                                 when at_home, else 0),"color"}. OverviewAgent's is_viewer and
//                                 sparse and the frame's beams are not sent.
//   POST /overview_terrain        body "ip[:port]" -> its once-per-map shading
//                                 (k_overview_terrain) as JSON; ~400 ms budget (two
//                                 round trips: the token challenge, then the answer)
//   GET  /replays                the replays directory's listing, JSON
//                                 {"ok":true,"dir":"<replays dir>","replays":[...]}, one object
//                                 per regular file whose name passes isReplayFileName:
//                                 {"file","ok":true,"map","role":"server"|"client",
//                                 "fidelity":"low"|"high","started_unix_s","duration_s","bytes",
//                                 "truncated"} from replay::scanReplay ("duration_s" is
//                                 world_end - world_start in seconds, the span /replay_overview's
//                                 "duration_ms" covers; "bytes" the file size), or
//                                 {"file","ok":false,"error":"<reason>"} for a file that cannot
//                                 be read or that scanReplay rejects. Good entries come first,
//                                 by descending started_unix_s then ascending file name; bad
//                                 ones follow by ascending file name. A missing directory gives
//                                 an empty list. Scans are cached per (file name, size,
//                                 modification time): an unchanged file is never re-read.
//   POST /replay_terrain         body "<file>" -> the shading of the file's map as the same
//                                 JSON /overview_terrain answers, built with
//                                 buildOverviewTerrain(map, k_overview_terrain_cells,
//                                 k_overview_terrain_cells). {"ok":false,"error":"map '<stem>'
//                                 not found"} when the header's map file does not exist (a stem
//                                 that is empty or holds '/', '\\' or ".." counts as not
//                                 found); {"ok":false,"error":"<reason>"} when the file or the
//                                 map fails to load.
//   POST /replay_overview        body "<file> <ms>" -> the same JSON (same field names) /overview
//                                 answers for
//                                 buildOverviewFrame(reader.worldAt(reader.start() + ms), map,
//                                 reader.viewerAt(that time)), plus "position_ms" (the clamped
//                                 ms) and "duration_ms" (reader.end() - reader.start(), in
//                                 whole ms, rounded down). `ms` is a decimal integer, clamped
//                                 to [0, duration_ms]; a missing or non-numeric ms gives
//                                 {"ok":false,"error":"bad position"}. The last file previewed
//                                 stays open (its reader and map) and is reopened when its size
//                                 or modification time changes. {"ok":false,"error":"<reason>"}
//                                 when the file does not decode or holds no world, and
//                                 "map '<stem>' not found" as above.
//                                 On all three replay routes a file name that fails
//                                 isReplayFileName or names no regular file in the replays
//                                 directory answers {"ok":false,"error":"bad replay name"}.
//   GET  /routes                 routeListingJson(routes dir) (route_view.hpp). The routes dir
//                                is servePanel's routes_dir, or resolveRuntimePath("routes")
//                                when that is empty.
//   POST /route_map              body "<stem>" -> the /replay_terrain JSON of map <stem> with two
//                                more keys: "stands":routeStandsJson(map) and
//                                "team_colors":["#rrggbb" of team 1, of team 2] (the watch
//                                view's canonical team colours). <stem> trimmed; a stem
//                                that replayMapPath rejects or that names no file gives
//                                {"ok":false,"error":"map '<stem>' not found"}; a map that fails
//                                to load gives {"ok":false,"error":"<reason>"}.
//   POST /route_rollout          body "<file>" (trimmed) -> routeRolloutJson(file,
//                                runRouteForView(map, route)) for the route file <file> in the
//                                routes dir and the map of its "map" key (loaded, region index
//                                built). Errors as {"ok":false,"error":...}, checked in this
//                                order: "bad route name" (name fails isRouteFileName or names no
//                                regular file), the parseRouteJson error, "map '<stem>' not
//                                found", "<load reason>", "route spawn is not a legal spawn
//                                point" (spawnPickAllowed with no owners, reservations or
//                                separation), "map has no two stands for team <t>".
//   GET  /setup                  JSON {"needed":true|false} = firstStartNeeded(config_dir)
//   GET  /players                JSON {"active":"<slug>"|null,"players":[{"config","name",
//                                 "color":"#RRGGBB","effect":"#RRGGBB"}...]} from listPlayers
//                                 in its order (hex upper-case); "active" is the player domain's
//                                 readActiveSelection name, null when it is protected
//   POST /setup/player           body lines "name=<text>", "suit=#RRGGBB", "effect=#RRGGBB"
//                                 and optionally "gender=male|female" (any order; name, suit
//                                 and effect required; hex digits of either case; a
//                                 trailing '\r' per line and empty lines are ignored; a line
//                                 without '=' or with another key is malformed; the gender
//                                 value must equal genderName of a Gender exactly, no
//                                 trimming or case folding; a repeated key keeps its last
//                                 value) -> createPlayerSet with genderFromName(value), or
//                                 k_male without a gender line; 200 body "<slug>\n"; 400
//                                 "bad setup\n" on a missing/malformed line, a gender value
//                                 genderFromName rejects, or a nullopt result (which
//                                 includes a set that cannot be written and every candidate
//                                 slug taken); nothing is written on a 400
//   POST /setup/display          body lines "width=<int>", "height=<int>",
//                                 "window_mode=windowed|borderless|fullscreen",
//                                 "detail=low|medium|high", "ui_scale_percent=<int>" and
//                                 optionally "vsync=true|false" and "max_render_fps=<int>" (same
//                                 line rules; the first five required) -> applyDisplaySetup on
//                                 the active set (the player domain's active name), then vsync
//                                 and max_render_fps set from their lines when present (a field
//                                 without its line keeps the set's value), graphics and hud
//                                 domains saved to it; 200 "saved\n"; 400 "bad setup\n" on a
//                                 malformed body, which includes a vsync value other than
//                                 exactly "true" or "false", a max_render_fps that is not an
//                                 integer in [k_min_render_fps, k_max_render_fps], and a
//                                 ui_scale_percent that is not
//                                 an integer in [k_min_ui_scale_percent,
//                                 k_max_ui_scale_percent] (the percent is checked first, so
//                                 its error answers "bad setup\n" even when the size is also
//                                 out of range); 400
//                                 first_start.hpp's k_setup_display_range_text for a size
//                                 outside its k_setup_* bounds; 409 "no player
//                                 selected\n" when the active player name is protected (a body
//                                 is checked first, so a malformed body is 400 either way);
//                                 nothing written on any non-200
//   POST /setup/keys             body lines "jet_up=yes|no", "jet_jump=yes|no",
//                                 "down_jet=yes|no", "ski_down=yes|no" (the line rules of
//                                 /setup/player; all four required; values exactly "yes" or
//                                 "no", no trimming or case folding) -> applyKeyWizard(active
//                                 set, loadGameConfigNamedSet(config_dir, "default"), answers),
//                                 input domain saved; 200 "saved\n"; 400 "bad setup\n" on a
//                                 missing, unknown or malformed line or another value; 409 / 500
//                                 as /setup/display; nothing written on any non-200
//   POST /setup/finish           body "tutorial" -> the k_tutorial start action (like /start
//                                 tutorial), 200 with the launcher's status line; body "skip"
//                                 -> applyVeteranSetup(active set, the "tutorial" set,
//                                 the "default" set), player and loadouts domains saved,
//                                 200 "saved\n"; 400 / 409 as /setup/display (both
//                                 bodies answer 409 while the active player name is protected)
//   POST /players/select         body "<slug>" (trimmed) -> 404 "unknown player\n" when
//                                 !isKnownPlayer, writing nothing; else selectPlayer: 200
//                                 "selected <slug>\n", or 500 "could not write config\n" when it
//                                 returns false
//                                 On /setup/display, /setup/keys and /setup/finish skip, a domain
//                                 file that cannot be written answers 500 "could not write
//                                 config\n".
//   GET  /                       (in addition to the above) carries elements with
//                                 ids setup-wizard, setup-step-player, setup-step-display,
//                                 setup-step-keys, setup-step-tutorial, setup-key-jet-up,
//                                 setup-key-jet-jump, setup-key-down-jet, setup-key-ski-down
//                                 (checkboxes in setup-step-keys; setup-key-down-jet carries
//                                 `checked`, the other three do not), setup-keys-done,
//                                 setup-keys-customize, setup-tutorial-start,
//                                 setup-tutorial-skip, player-plate, player-menu, setup-ui-scale
//                                 (a <select> in setup-step-display), setup-gender (a <select>
//                                 in setup-step-player with options male and female, male
//                                 selected). On load it
//                                 asks GET /setup and opens the wizard overlay on step
//                                 setup-step-player when "needed" is true.
//   POST /start                  body "local" | "host" | "connect <addr>" | "serve" |
//                                 "tutorial" | "replay <file>" -> hand the action to the
//                                 launcher; the panel KEEPS serving, so one browser
//                                 window can start a dedicated server and
//                                 then join it any number of times. "replay <file>" hands a
//                                 k_replay action with replay_file = <file> (surrounding spaces
//                                 trimmed) when <file> passes isReplayFileName and names a
//                                 regular file in the replays directory, else answers 400
//                                 "bad replay name". body "quit" answers "panel closed\n"
//                                 and servePanel returns (main.cpp then stops every child the
//                                 panel launched, app::PanelChildren::stopAll).
//   POST /model_view             body = a model shot in parseModelShotText's text form ->
//                                 400 text/plain with the parser's message (and a trailing
//                                 '\n') when it does not parse, the callback not called;
//                                 503 application/json {"error":"model viewer unavailable"}
//                                 when servePanel got no render_model callback; else the
//                                 callback renders it (blocking): on ok 200 application/json
//                                 {"image":"/model_view.png?v=<n>"}, n counting this
//                                 servePanel call's successful renders from 1, and the PNG path
//                                 is remembered; on failure 500 application/json
//                                 {"error":"<message>"} (JSON-escaped) and the remembered PNG
//                                 stays the previous one.
//   GET  /model_view.png         (any query string ignored) the remembered PNG's bytes as
//                                 image/png, read from disk on every request; 404 text/plain
//                                 "no model view\n" before the first successful render or
//                                 when the file cannot be read.
//   any  /editor/...             the browser map editor: its page and scripts, the map sources
//                                 (list, open, save) and the bake; the contract is
//                                 MapEditorApi's (map_editor_api.hpp).
//   GET  /                       (in addition) a "model" page after "loadouts" that builds the
//                                 spec text from its fields and posts it to /model_view: the
//                                 suit, the loadout card's own rows and option filters for that
//                                 suit (reset to the suit's default_loadout on a suit change),
//                                 an "in hand" radio per weapon row, team and flag
//                                 (none / CORE / DEEP).
//
// Deliberately simple: binds the LOOPBACK interface only (a local control
// panel, unlike the game transports), one blocking connection at a time,
// Connection: close. Every answer, errors included, carries Cache-Control:
// no-store, so a browser never shows a page or script of an earlier build,
// X-Frame-Options: SAMEORIGIN, so a page of another origin cannot frame the
// panel, and X-Content-Type-Options: nosniff. A request above 128 KiB, headers
// included, is closed without an answer; a map save (mapEditorBodyCap) may have
// a body of up to k_max_map_save_bytes beside headers of up to 128 KiB.
// Answers only its own pages and local clients that are no browser page: every
// request, whatever its method and target, must have exactly one `Host` header
// naming 127.0.0.1 or localhost (any port) and either no `Origin` header or
// exactly one equal to "http://" + that Host value, and no header line that
// starts with a space or tab (isOwnPanelRequest, request_guard.hpp). Any other
// request is answered 403 text/plain "request from another page refused\n"
// once it has been read whole, and no endpoint above sees it, `quit` and
// /editor/ included; only servePanel's `on_request` has run for it, as for
// every accepted connection. No answer carries an Access-Control-* header. A
// cross-origin GET may come without an `Origin` and is then answered, so no
// GET may write a file or start a program.
/// \todo ISSUE 26-08-04-06 Server status tab in --configure (stop single children, restart)
/// \todo ISSUE 26-09-30-40 Replay browser listing, inconsistencies and the unmarked viewer
class ConfigServer {
   public:
    /// \brief Binds 127.0.0.1:`port` (0 = OS-assigned; see `port()`).
    /// \detail The listening socket and every accepted connection are never inherited by child
    ///   processes (platform::openTcpSocketNoInherit, platform::acceptNoInherit), so a child the
    ///   launcher starts holds neither and a request answers as soon as the panel closes it.
    /// \throws std::runtime_error on socket failure.
    explicit ConfigServer(std::uint16_t port = 0);
    ~ConfigServer();

    ConfigServer(ConfigServer const&) = delete;
    ConfigServer& operator=(ConfigServer const&) = delete;

    /// \brief The bound loopback port -- the OS-assigned one if the constructor was given 0.
    std::uint16_t port() const;

    /// \brief Serves the panel against `config_dir` (the nine-domain config directory, e.g.
    ///   "configs").
    /// \detail Every start action is handed to `launch` (which spawns a game/server instance and
    ///   returns a one-line status shown in the browser); serving continues until the page's quit
    ///   action (or a broken socket). The replay routes list and open files in `replays_dir` and
    ///   load a replay's map from `maps_dir` + "/" + stem + ".map.ubd". An empty `replays_dir`
    ///   means platform::resolveRuntimePath("replays"), the directory recordings are written to;
    ///   an empty `maps_dir` means platform::resolveRuntimePath("maps/" + stem + ".map.ubd").
    ///   `render_model` serves POST /model_view: it renders the parsed spec and returns the PNG
    ///   path or an error message; it is called on the serving thread and blocks it. When empty,
    ///   POST /model_view answers 503. `routes_dir` is the directory GET /routes lists and POST
    ///   /route_rollout reads, or platform::resolveRuntimePath("routes") when empty; the routes
    ///   tab loads maps the same way the replay routes do. `on_request`, when set, is called on
    ///   the serving thread once per accepted connection, before its request is read; the panel
    ///   uses it to reap launched children that have exited. `map_editor` says where /editor/ finds
    ///   the map sources and how it bakes them. When its maps_dir is empty, the whole setup is
    ///   defaultMapEditorSetup(".", platform::resolveRuntimePath("maps"),
    ///   platform::executableDir(), <system temp dir>/unbound-map-bake-<port()>.log); `maps_dir`
    ///   does not enter it. A map bake still running when the panel quits finishes on its own.
    /// \pre As MapEditorApi's constructor.
    void servePanel(std::string const& config_dir,
                    std::function<std::string(StartAction const&)> launch,
                    std::string const& replays_dir = {}, std::string const& maps_dir = {},
                    std::function<ModelRenderResult(ModelShotSpec const&)> render_model = {},
                    std::string const& routes_dir = {}, std::function<void()> on_request = {},
                    MapEditorSetup const& map_editor = {});

   private:
    platform::SocketHandle m_listen_fd = platform::k_invalid_socket;
};

}  // namespace unbound
