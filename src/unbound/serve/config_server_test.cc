/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/config_server.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/config/connection_limit.hpp"
#include "src/unbound/config/fov_order.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/config/player_set.hpp"
#include "src/unbound/config/window_mode.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "src/unbound/serve/first_start.hpp"
#include "src/unbound/serve/http_test_client.hpp"
#include "src/unbound/serve/map_editor_api.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "src/unbound/serve/route_view.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_categories.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/deployable_choice.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/game/player_limit.hpp"
#include "unbound/game/weapon_ttk.hpp"
#include "unbound/state/world.hpp"

// The browser config panel, driven by a raw HTTP client: GET the config text,
// POST an edit (typos reported, file written), POST /start ends serving --
// the exact flow the embedded page's JS performs.
namespace unbound {
namespace {

// The loadouts domain's suit/weapon-slot EnumFields start with EMPTY choices (config stays free
// of a `physics` dependency -- see game_config_fields.hpp's setEnumFieldChoices, filled for real
// by config/loadout_config.hpp's installLoadoutChoices at startup).
// A global constructor installs a minimal set -- covering exactly GameConfig's own loadout
// defaults -- once, before any TEST body runs, the same fixture shape config_server_test's
// sibling game_config_test.cc uses.
void installStubLoadoutChoices() {
    std::vector<std::string_view> const suit_choices = {"light", "medium", "heavy"};
    std::vector<std::string_view> const weapon_choices = {
        "none", "pistol", "shotgun", "chaingun_s", "disc_launcher_s", "disc_launcher_m", "mortar"};
    std::vector<std::string_view> const melee_choices = {"sword", "shock_baton", "speed_lance",
                                                         "buckler"};
    for (int i = 1; i <= 9; ++i) {
        std::string const n = std::to_string(i);
        setEnumFieldChoices("loadout_" + n + "_suit", suit_choices);
        setEnumFieldChoices("loadout_" + n + "_melee", melee_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_1", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_2", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_3", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_weapon_4", weapon_choices);
        setEnumFieldChoices("loadout_" + n + "_arm_weapon", weapon_choices);
    }
}

bool const k_g_loadout_test_choices_installed = [] {
    installStubLoadoutChoices();
    return true;
}();

// The game's real loadout choices for one test's scope (the shipped tutorial loadouts name
// weapons the stub lacks); the stub is back afterwards.
struct RealLoadoutChoices {
    RealLoadoutChoices() { installLoadoutChoices(); }
    ~RealLoadoutChoices() { installStubLoadoutChoices(); }
    RealLoadoutChoices(RealLoadoutChoices const&) = delete;
    RealLoadoutChoices& operator=(RealLoadoutChoices const&) = delete;
};

std::string tempConfigDir(char const* name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    std::string const dir = std::string(tmp != nullptr ? tmp : "/tmp") + "/" + name;
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    return dir;
}

// True when the response's status line ("HTTP/1.x <code> ...") carries `code`; the body is not
// searched, since it may echo paths that contain any digit run.
bool hasStatus(std::string const& response, std::string const& code) {
    std::string const line = response.substr(0, response.find("\r\n"));
    return line.starts_with("HTTP/") && line.find(" " + code + " ") != std::string::npos;
}

TEST(ConfigServerTest, ServesThePageAndStartsLikeTheBrowserFlow) {
    std::string const config_dir = tempConfigDir("config_server_test_dir");

    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    // Launcher records every start action instead of playing; the panel keeps
    // serving until it's quit.
    std::vector<StartAction> launched;
    std::thread serve_thread([&] {
        server->servePanel(config_dir, [&](StartAction const& action) {
            launched.push_back(action);
            return "launched (test)";
        });
    });

    // The page itself, with its tabs.
    auto const page = httpRequest(port, "GET", "/");
    ASSERT_TRUE(page.has_value());
    EXPECT_NE(page->find("200 OK"), std::string::npos);
    for (char const* tab : {"player", "settings", "hud", "input", "loadouts", "play", "serve"}) {
        EXPECT_NE(page->find(tab), std::string::npos) << "missing tab: " << tab;
    }

    // No file yet: GET /config serves the serialized defaults.
    auto const defaults = httpRequest(port, "GET", "/config");
    ASSERT_TRUE(defaults.has_value());
    EXPECT_NE(defaults->find("player_name = player"), std::string::npos);

    // GET /schema: the same descriptor table the UI renders itself from --
    // one field per key, typed, with its constraints and default.
    auto const schema = httpRequest(port, "GET", "/schema");
    ASSERT_TRUE(schema.has_value());
    EXPECT_NE(schema->find("200 OK"), std::string::npos);
    EXPECT_NE(schema->find("application/json"), std::string::npos);
    EXPECT_NE(schema->find(R"("key":"window_width")"), std::string::npos);
    EXPECT_NE(schema->find(R"("kind":"int")"), std::string::npos);
    EXPECT_NE(schema->find(R"("min":320,"max":16384,"default":1280)"), std::string::npos);
    EXPECT_NE(schema->find(R"("key":"player_color","section":"player","kind":"color")"),
              std::string::npos);
    EXPECT_NE(schema->find(R"("default":"#4CCC7F")"), std::string::npos);
    EXPECT_NE(schema->find(R"("key":"render_mode")"), std::string::npos);
    EXPECT_NE(schema->find(R"("kind":"enum")"), std::string::npos);
    EXPECT_NE(schema->find(R"("choices":["2d","3d"])"), std::string::npos);
    EXPECT_NE(schema->find(R"("key":"bind_jump","section":"input","kind":"keybind")"),
              std::string::npos);
    // The input domain carries non-key settings too, min/max included so the
    // browser renders them as bounded number inputs.
    EXPECT_NE(schema->find(R"("key":"mouse_dpi","section":"input","kind":"int",)"
                           R"("min":100,"max":32000,"default":800)"),
              std::string::npos);
    EXPECT_NE(schema->find(R"("key":"mouse_cm_per_360","section":"input","kind":"double",)"
                           R"("min":1,"max":200,"default":30)"),
              std::string::npos);
    EXPECT_NE(schema->find(R"("default":"E, Mouse X2")"), std::string::npos);

    // Unknown endpoint is a 404, not a crash; a garbage start action is a 400
    // that keeps the panel serving.
    auto const missing = httpRequest(port, "GET", "/nope");
    ASSERT_TRUE(missing.has_value());
    EXPECT_TRUE(hasStatus(*missing, "404")) << *missing;
    auto const bad_start = httpRequest(port, "POST", "/start", "fly me to the moon");
    ASSERT_TRUE(bad_start.has_value());
    EXPECT_TRUE(hasStatus(*bad_start, "400")) << *bad_start;

    // The Play tab's server query against a dead port comes back "offline"
    // (nobody answers the k_server_info_request), not an error or a hang.
    auto const query = httpRequest(port, "POST", "/query", "127.0.0.1:9");
    ASSERT_TRUE(query.has_value());
    EXPECT_NE(query->find("offline"), std::string::npos);

    // A start action launches a child but the panel KEEPS serving -- so we can
    // fire several from one session (dedicated server, then join it twice).
    auto const serve = httpRequest(port, "POST", "/start", "serve");
    ASSERT_TRUE(serve.has_value());
    EXPECT_NE(serve->find("launched (test)"), std::string::npos);
    (void)httpRequest(port, "POST", "/start", "connect 10.1.2.3:7878");
    (void)httpRequest(port, "POST", "/start", "connect 10.1.2.3:7878");

    // Quitting ends the serve loop.
    auto const quit = httpRequest(port, "POST", "/start", "quit");
    ASSERT_TRUE(quit.has_value());
    EXPECT_NE(quit->find("panel closed"), std::string::npos);
    serve_thread.join();

    ASSERT_EQ(launched.size(), 3u);
    EXPECT_EQ(launched[0].mode, StartAction::Mode::k_serve);
    EXPECT_EQ(launched[1].mode, StartAction::Mode::k_connect);
    EXPECT_EQ(launched[1].address, "10.1.2.3:7878");
    EXPECT_EQ(launched[2].mode, StartAction::Mode::k_connect);
}

// The Play tab's "Start tutorial" button posts body "tutorial", which
// parseStartAction (config_server.cpp, file-local) must map to StartAction::Mode::k_tutorial --
// exercised here through the public POST /start endpoint, the only way to observe it.
TEST(ConfigServerTest, StartTutorialMapsToTutorialMode) {
    std::string const config_dir = tempConfigDir("config_server_test_tutorial_start");
    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    std::vector<StartAction> launched;
    std::thread serve_thread([&] {
        server->servePanel(config_dir, [&](StartAction const& action) {
            launched.push_back(action);
            return "launched (test)";
        });
    });

    auto const started = httpRequest(port, "POST", "/start", "tutorial");
    ASSERT_TRUE(started.has_value());
    EXPECT_NE(started->find("launched (test)"), std::string::npos);

    auto const quit = httpRequest(port, "POST", "/start", "quit");
    ASSERT_TRUE(quit.has_value());
    serve_thread.join();

    ASSERT_EQ(launched.size(), 1u);
    EXPECT_EQ(launched[0].mode, StartAction::Mode::k_tutorial);
}

// servePanel's on_request runs once per accepted connection, before the request is handled: two
// GETs and the quit request make three calls, the third already made when the quit answers.
TEST(ConfigServerTest, OnRequestRunsOncePerServedRequest) {
    std::string const config_dir = tempConfigDir("config_server_test_on_request");
    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    std::atomic<int> calls{0};
    std::thread serve_thread([&] {
        server->servePanel(
            config_dir, [](StartAction const&) { return "launched (test)"; }, {}, {}, {}, {},
            [&calls] { ++calls; });
    });
    ASSERT_TRUE(httpRequest(port, "GET", "/schema").has_value());
    ASSERT_TRUE(httpRequest(port, "GET", "/config").has_value());
    EXPECT_EQ(calls.load(), 2);
    auto const quit = httpRequest(port, "POST", "/start", "quit");
    ASSERT_TRUE(quit.has_value());
    serve_thread.join();
    EXPECT_EQ(calls.load(), 3);
}

// Runs `body` against a freshly bound panel over `config_dir`, then quits it
// -- the shared setup for the per-domain endpoint tests below, which don't
// need the full browser-flow test's server/query/start choreography.
void withPanel(std::string const& config_dir, std::function<void(std::uint16_t port)> const& body) {
    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    std::thread serve_thread([&] {
        server->servePanel(config_dir, [](StartAction const&) { return "launched (test)"; });
    });
    body(port);
    auto const quit = httpRequest(port, "POST", "/start", "quit");
    ASSERT_TRUE(quit.has_value());
    serve_thread.join();
}

// POST /crosshairs/default is refused with 403 and leaves the shipped crosshair file as it was
// (config_server.hpp's route table); a non-protected name still saves.
TEST(ConfigServerTest, CrosshairPostRefusesTheProtectedDefaultName) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_default");
    std::filesystem::create_directories(config_dir);
    std::string const default_path = config_dir + "/" + crosshairFileName("default");
    std::string const sentinel = "# shipped crosshair\n";
    std::ofstream(default_path) << sentinel;

    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body = "type=line group=default anchor=center offset=0,0\n";
        auto const refused = httpRequest(port, "POST", "/crosshairs/default", body);
        ASSERT_TRUE(refused.has_value());
        EXPECT_TRUE(hasStatus(*refused, "403")) << *refused;

        auto const allowed = httpRequest(port, "POST", "/crosshairs/mine", body);
        ASSERT_TRUE(allowed.has_value());
        EXPECT_NE(allowed->find("saved"), std::string::npos) << *allowed;
    });

    std::ifstream in(default_path);
    std::ostringstream text;
    text << in.rdbuf();
    EXPECT_EQ(text.str(), sentinel);
}

// GET / carries the watch view's projectile colour table built from projectileColor, one row per
// ProjectileType in ascending order (config_server.hpp's GET / doc).
TEST(ConfigServerTest, PageCarriesTheProjectileColourTableFromThePalette) {
    std::string expected = "const overviewProjectileRgb = [";
    for (std::uint8_t kind = 0; kind < toUnderlying(weapon::ProjectileType::k_count); ++kind) {
        Color const c = projectileColor(static_cast<weapon::ProjectileType>(kind));
        if (kind != 0) expected += ", ";
        expected += "[" + std::to_string(c.r) + ", " + std::to_string(c.g) + ", " +
                    std::to_string(c.b) + "]";
    }
    expected += "];";

    std::string const config_dir = tempConfigDir("config_server_test_projectile_rgb");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find(expected), std::string::npos) << "expected: " << expected;
    });
}

// GET / carries the advanced options tick, the row class it reveals and its localStorage key
// (config_server.hpp's GET / doc).
TEST(ConfigServerTest, PageCarriesTheAdvancedOptionsTick) {
    std::string const config_dir = tempConfigDir("config_server_test_advanced_toggle");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find("advanced-toggle"), std::string::npos);
        EXPECT_NE(page->find("unbound.advanced"), std::string::npos);
        EXPECT_NE(page->find(".row.advanced { display:none; }"), std::string::npos)
            << "the CSS rule that hides advanced rows";
        EXPECT_NE(page->find("body.show-advanced .row.advanced"), std::string::npos)
            << "the CSS selector that shows them while ticked";
        EXPECT_NE(page->find("show-advanced"), std::string::npos);
    });
}

// GET / shows this build's version in the top bar, right after the home link and before the
// sections, and carries the connect page's version note (config_server.hpp's GET / doc).
TEST(ConfigServerTest, PageShowsTheGameVersionInTheTopBar) {
    std::string const config_dir = tempConfigDir("config_server_test_game_version");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::string const span = "<span id=\"game-version\" title=\"game version\">" +
                                 formatGameVersion(k_game_version) + "</span>";
        std::size_t const at = page->find(span);
        ASSERT_NE(at, std::string::npos) << "expected: " << span;
        std::size_t const home = page->find("id=\"nav-home\"");
        std::size_t const sections = page->find("id=\"sections\"");
        ASSERT_NE(home, std::string::npos);
        ASSERT_NE(sections, std::string::npos);
        EXPECT_LT(home, at);
        EXPECT_LT(at, sections);
        EXPECT_NE(page->find("id=\"play-version-note\""), std::string::npos);
        EXPECT_EQ(page->find("__GAME_VERSION__"), std::string::npos);
    });
}

// The body of a raw HTTP response, after the blank line that ends the headers.
std::string responseBody(std::string const& response) {
    std::size_t const end = response.find("\r\n\r\n");
    return end == std::string::npos ? std::string{} : response.substr(end + 4);
}

// POST /query against a UDP server answering k_server_info_request with `info`, the responder
// shape a dedicated server installs; the response body, or nullopt when loopback UDP is
// unavailable.
std::optional<std::string> queryAnswer(ServerInfoData const& info, char const* dir_name) {
    std::optional<UdpChannel> udp;
    try {
        udp.emplace(0);
    } catch (std::exception const&) {
        return std::nullopt;
    }
    udp->setQueryResponder(static_cast<std::uint8_t>(MessageType::k_server_info_request),
                           [info] { return encodeServerInfo(info); });
    std::atomic<bool> stop{false};
    std::thread pump([&] {
        while (!stop.load()) {
            (void)udp->receive();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    std::optional<std::string> body;
    withPanel(tempConfigDir(dir_name), [&](std::uint16_t port) {
        auto const response =
            httpRequest(port, "POST", "/query", "127.0.0.1:" + std::to_string(udp->localPort()));
        if (response) body = responseBody(*response);
    });
    stop = true;
    pump.join();
    return body;
}

// Smoke: the connect page's query of a server of this build's version reads "online: " with the
// plain version line (serverInfoText through POST /query).
TEST(ConfigServerTest, QueryOfASameVersionServerAnswersOnlineWithItsVersion) {
    auto const body = queryAnswer(ServerInfoData{}, "config_server_test_query_same");
    if (!body) GTEST_SKIP() << "no loopback UDP here";
    EXPECT_TRUE(body->starts_with("online: ")) << *body;
    std::size_t const first = body->find('\n');
    ASSERT_NE(first, std::string::npos) << *body;
    std::size_t const second = body->find('\n', first + 1);
    ASSERT_NE(second, std::string::npos) << *body;
    EXPECT_EQ(body->substr(first + 1, second - first - 1),
              "version: " + formatGameVersion(k_game_version));
}

// Smoke: a server of another version reads "other version: " through POST /query.
TEST(ConfigServerTest, QueryOfAnotherVersionServerAnswersOtherVersion) {
    ServerInfoData info;
    info.version = k_game_versions.end()[-2].version;
    auto const body = queryAnswer(info, "config_server_test_query_other");
    if (!body) GTEST_SKIP() << "no loopback UDP here";
    EXPECT_TRUE(body->starts_with("other version: ")) << *body;
}

// GET / embeds the info page in the iframe `info-frame` with src "/info?embedded", and
// GET /info answers a query string with the same bytes (config_server.hpp's GET / and GET /info
// docs).
TEST(ConfigServerTest, PageEmbedsTheInfoPageInAFrame) {
    std::string const config_dir = tempConfigDir("config_server_test_info_frame");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find("id=\"info-frame\""), std::string::npos);
        EXPECT_NE(page->find("/info?embedded#blog"), std::string::npos)
            << "the info frame opens the page on its blog";
        auto const plain = httpRequest(port, "GET", "/info");
        auto const embedded = httpRequest(port, "GET", "/info?embedded");
        ASSERT_TRUE(plain.has_value());
        ASSERT_TRUE(embedded.has_value());
        EXPECT_EQ(*plain, *embedded);
        auto const other = httpRequest(port, "GET", "/info?x=1");
        ASSERT_TRUE(other.has_value());
        EXPECT_EQ(*plain, *other) << "GET /info ignores any query string";
    });
}

// The embedded info page hides its wordmark under an `embedded` class set from the query
// (config_server.hpp's GET /info doc; the selector is the plan's test contract).
TEST(ConfigServerTest, InfoPageHidesItsWordmarkWhenEmbedded) {
    std::string const config_dir = tempConfigDir("config_server_test_info_embedded");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/info");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find("html.embedded .wordmark"), std::string::npos);
        // The script reads the query and adds class `embedded` to the html element.
        EXPECT_NE(page->find("location.search"), std::string::npos);
        bool const quoted_name = page->find("'embedded'") != std::string::npos ||
                                 page->find("\"embedded\"") != std::string::npos;
        EXPECT_TRUE(quoted_name) << "the script names the `embedded` parameter";
        EXPECT_NE(page->find("documentElement"), std::string::npos)
            << "the script adds the class to the html element";
    });
}

namespace {
// The whole start tag around position `pos` of `page`.
std::string tagAround(std::string const& page, std::size_t pos) {
    std::size_t const open = page.rfind('<', pos);
    std::size_t const close = page.find('>', pos);
    if (open == std::string::npos || close == std::string::npos) return {};
    return page.substr(open, close - open + 1);
}
}  // namespace

// The top bar holds the wordmark, the six section buttons and the player plate in order
// (config_server.hpp's GET / navigation doc).
TEST(ConfigServerTest, PageTopBarHoldsTheSectionButtonsInOrder) {
    std::string const config_dir = tempConfigDir("config_server_test_nav_order");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::size_t const topbar = page->find("id=\"topbar\"");
        ASSERT_NE(topbar, std::string::npos);
        std::size_t last = topbar;
        for (char const* id : {"nav-home", "nav-play", "nav-record", "nav-settings", "nav-loadouts",
                               "nav-info", "nav-editor", "player-plate"}) {
            std::size_t const pos = page->find(std::string("id=\"") + id + "\"");
            ASSERT_NE(pos, std::string::npos) << id;
            EXPECT_GT(pos, last) << id << " out of order";
            last = pos;
        }
        EXPECT_NE(tagAround(*page, page->find("id=\"nav-home\"")).find("<a"), std::string::npos)
            << "nav-home is a link";
    });
}

// Each section button names its section in `data-section` and has a non-empty title.
TEST(ConfigServerTest, PageSectionButtonsCarryTheirSectionAndATitle) {
    std::string const config_dir = tempConfigDir("config_server_test_nav_sections");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        for (char const* section : {"play", "record", "settings", "loadouts", "info", "editor"}) {
            std::size_t const pos = page->find(std::string("id=\"nav-") + section + "\"");
            ASSERT_NE(pos, std::string::npos) << section;
            std::string const tag = tagAround(*page, pos);
            EXPECT_NE(tag.find(std::string("data-section=\"") + section + "\""), std::string::npos)
                << tag;
            std::size_t const title = tag.find("title=\"");
            ASSERT_NE(title, std::string::npos) << tag;
            EXPECT_NE(tag[title + 7], '"') << "empty title: " << tag;
        }
    });
}

TEST(ConfigServerTest, PageMapEditorButtonIsLabelledMapEditor) {
    std::string const config_dir = tempConfigDir("config_server_test_nav_editor_label");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::string const tag = tagAround(*page, page->find("id=\"nav-editor\""));
        EXPECT_NE(tag.find(" title=\"map editor\""), std::string::npos) << tag;
        EXPECT_NE(tag.find(" aria-label=\"map editor\""), std::string::npos) << tag;
    });
}

// `page-editor` holds the iframe `editor-frame`, which the page points at "/editor/".
TEST(ConfigServerTest, PageEmbedsTheMapEditorInAFrame) {
    std::string const config_dir = tempConfigDir("config_server_test_editor_frame");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::size_t const editor = page->find("id=\"page-editor\"");
        ASSERT_NE(editor, std::string::npos);
        std::size_t const frame = page->find("id=\"editor-frame\"");
        ASSERT_NE(frame, std::string::npos);
        EXPECT_GT(frame, editor);
        EXPECT_LT(frame, page->find("</div>", editor)) << "the frame sits inside page-editor";
        std::string const tag = tagAround(*page, frame);
        EXPECT_TRUE(tag.starts_with("<iframe")) << tag;
        EXPECT_NE(tag.find(" title=\"map editor\""), std::string::npos) << tag;
        bool const quoted_src = page->find("'/editor/'") != std::string::npos ||
                                page->find("\"/editor/\"") != std::string::npos;
        EXPECT_TRUE(quoted_src) << "the page names the frame's address";
    });
}

// Every page exists; every page but home, info and editor has a sub-tab button.
TEST(ConfigServerTest, PageHasEveryPageAndSubTabsForAllButHomeInfoAndEditor) {
    std::string const config_dir = tempConfigDir("config_server_test_pages");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        for (char const* name :
             {"connect", "tutorial", "gist", "host", "replays", "recording", "routes", "game",
              "graphics", "sound", "hud", "input", "loadouts", "model"}) {
            EXPECT_NE(page->find(std::string("id=\"page-") + name + "\""), std::string::npos)
                << name;
            EXPECT_NE(page->find(std::string("data-page=\"") + name + "\""), std::string::npos)
                << name;
        }
        for (char const* name :
             {"home", "connect", "tutorial", "gist", "host", "replays", "recording", "routes",
              "game", "graphics", "sound", "hud", "input", "loadouts", "model", "info", "editor"}) {
            std::string const tag =
                tagAround(*page, page->find(std::string("id=\"page-") + name + "\""));
            std::size_t const cls = tag.find("class=\"");
            ASSERT_NE(cls, std::string::npos) << tag;
            std::string const classes = tag.substr(cls + 7, tag.find('"', cls + 7) - cls - 7);
            EXPECT_NE((" " + classes + " ").find(" page "), std::string::npos) << tag;
        }
        for (char const* name : {"home", "info", "editor"}) {
            EXPECT_NE(page->find(std::string("id=\"page-") + name + "\""), std::string::npos)
                << name;
            EXPECT_EQ(page->find(std::string("data-page=\"") + name + "\""), std::string::npos)
                << name << " has no sub-tab";
        }
    });
}

// The home page holds the page's only <svg> labelled "unbound" (the shield mark).
TEST(ConfigServerTest, PageHasExactlyOneLogoMarkInsideTheHomePage) {
    std::string const config_dir = tempConfigDir("config_server_test_logo_mark");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        int count = 0;
        std::size_t logo = std::string::npos;
        for (std::size_t pos = page->find("<svg"); pos != std::string::npos;
             pos = page->find("<svg", pos + 1)) {
            std::size_t const close = page->find('>', pos);
            if (page->substr(pos, close - pos).find("aria-label=\"unbound\"") !=
                std::string::npos) {
                ++count;
                logo = pos;
            }
        }
        EXPECT_EQ(count, 1);
        std::size_t const home = page->find("id=\"page-home\"");
        ASSERT_NE(home, std::string::npos);
        ASSERT_NE(logo, std::string::npos);
        EXPECT_GT(logo, home);
        std::size_t const next_page = page->find("class=\"page", home + 1);
        EXPECT_LT(logo, next_page) << "the mark sits inside page-home";
    });
}

// The home page's mark is the animated one: data-duration-s on its root and SMIL <animate>
// elements inside it; no build-time placeholder is left in the page.
TEST(ConfigServerTest, HomeLogoMarkIsTheAnimatedSvg) {
    std::string const config_dir = tempConfigDir("config_server_test_logo_anim");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_EQ(page->find("<!--__LOGO_MARK_SVG__-->"), std::string::npos);
        EXPECT_EQ(page->find("<!--__LOGO_ANIM_SVG__-->"), std::string::npos);
        std::size_t const home = page->find("id=\"page-home\"");
        ASSERT_NE(home, std::string::npos);
        std::size_t const next_page = page->find("class=\"page", home + 1);
        std::size_t const label = page->find("aria-label=\"unbound\"", home);
        ASSERT_NE(label, std::string::npos);
        ASSERT_LT(label, next_page);
        std::size_t const open = page->rfind("<svg", label);
        ASSERT_NE(open, std::string::npos);
        std::size_t const open_end = page->find('>', open);
        EXPECT_NE(page->substr(open, open_end - open).find("data-duration-s="), std::string::npos);
        std::size_t const close = page->find("</svg>", open_end);
        ASSERT_NE(close, std::string::npos);
        EXPECT_NE(page->substr(open_end, close - open_end).find("<animate"), std::string::npos);
    });
}

namespace {
// Checks that `content` holds exactly one inline <svg ...>...</svg> with aria-hidden="true"
// and no aria-label="unbound", and nothing else but whitespace, no character reference.
void expectOnlyOneHiddenSvg(std::string const& content, std::string const& what) {
    std::size_t const first = content.find("<svg");
    ASSERT_NE(first, std::string::npos) << what;
    EXPECT_EQ(content.find("<svg", first + 1), std::string::npos) << what << ": one <svg>";
    std::string const tag = content.substr(first, content.find('>', first) - first + 1);
    EXPECT_NE(tag.find("aria-hidden=\"true\""), std::string::npos) << what << ": " << tag;
    EXPECT_EQ(tag.find("aria-label=\"unbound\""), std::string::npos) << what << ": " << tag;
    std::size_t const end = content.find("</svg>", first);
    ASSERT_NE(end, std::string::npos) << what;
    std::string const rest = content.substr(0, first) + content.substr(end + 6);
    for (char const c : rest) {
        EXPECT_TRUE(std::isspace(static_cast<unsigned char>(c)))
            << what << ": text '" << rest << "'";
        if (!std::isspace(static_cast<unsigned char>(c))) break;
    }
    EXPECT_EQ(content.find("&#"), std::string::npos) << what << ": character reference";
}

// The content of the element whose start tag holds `marker`, up to the first `close`.
std::string contentAfter(std::string const& page, std::string const& marker,
                         std::string const& close) {
    std::size_t const pos = page.find(marker);
    if (pos == std::string::npos) return {};
    std::size_t const open_end = page.find('>', pos);
    std::size_t const end = page.find(close, open_end);
    if (open_end == std::string::npos || end == std::string::npos) return {};
    return page.substr(open_end + 1, end - open_end - 1);
}

// Every id="..." value in `page` that occurs more than once.
std::vector<std::string> duplicateIds(std::string const& page) {
    std::set<std::string> seen;
    std::vector<std::string> dups;
    std::string const key = " id=\"";
    for (std::size_t pos = page.find(key); pos != std::string::npos;
         pos = page.find(key, pos + 1)) {
        std::size_t const start = pos + key.size();
        std::string const id = page.substr(start, page.find('"', start) - start);
        if (!seen.insert(id).second) dups.push_back(id);
    }
    return dups;
}
}  // namespace

// The wordmark link and each section button hold one hidden inline SVG and nothing else
// (config_server.hpp's GET / navigation doc).
TEST(ConfigServerTest, PageNavItemsHoldOnlyOneHiddenSvg) {
    std::string const config_dir = tempConfigDir("config_server_test_nav_svgs");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::string const home = contentAfter(*page, "id=\"nav-home\"", "</a>");
        expectOnlyOneHiddenSvg(home, "nav-home");
        for (char const* section : {"play", "record", "settings", "loadouts", "info", "editor"}) {
            std::string const button =
                contentAfter(*page, std::string("id=\"nav-") + section + "\"", "</button>");
            expectOnlyOneHiddenSvg(button, std::string("nav-") + section);
        }
    });
}

// No id value occurs twice in the panel page.
TEST(ConfigServerTest, PageIdsAreUnique) {
    std::string const config_dir = tempConfigDir("config_server_test_page_ids");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_TRUE(duplicateIds(*page).empty()) << ::testing::PrintToString(duplicateIds(*page));
    });
}

// The quit control sits once in the top bar, after the player plate; the actions row holds none.
TEST(ConfigServerTest, PageQuitButtonSitsOnceInTheTopBarAfterThePlayerPlate) {
    std::string const config_dir = tempConfigDir("config_server_test_panel_quit");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::string const quit_id = "id=\"panel-quit\"";
        std::size_t const quit = page->find(quit_id);
        ASSERT_NE(quit, std::string::npos);
        EXPECT_EQ(page->find(quit_id, quit + 1), std::string::npos) << "panel-quit occurs twice";
        std::size_t const plate = page->find("id=\"player-plate\"");
        ASSERT_NE(plate, std::string::npos);
        EXPECT_GT(quit, plate);
        std::size_t const header_end = page->find("</header>");
        ASSERT_NE(header_end, std::string::npos);
        EXPECT_LT(quit, header_end);
        std::string const tag = tagAround(*page, quit);
        EXPECT_NE(tag.find("aria-label=\"quit panel\""), std::string::npos) << tag;
        EXPECT_NE(tag.find("title=\"quit panel\""), std::string::npos) << tag;
    });
}

TEST(ConfigServerTest, PageActionsRowHoldsNoQuitControl) {
    std::string const config_dir = tempConfigDir("config_server_test_actions_no_quit");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::size_t const actions = page->find("id=\"actions\"");
        ASSERT_NE(actions, std::string::npos);
        std::size_t const open = page->rfind('<', actions);
        std::size_t const name_end = page->find_first_of(" >", open);
        std::string const tag_name = page->substr(open + 1, name_end - open - 1);
        std::size_t const close = page->find("</" + tag_name + ">", actions);
        ASSERT_NE(close, std::string::npos);
        std::string const body = page->substr(actions, close - actions);
        EXPECT_EQ(body.find("quitPanel("), std::string::npos) << body;
    });
}

TEST(ConfigServerTest, PageCarriesTheQuitConfirmAndTheClosedText) {
    std::string const config_dir = tempConfigDir("config_server_test_quit_texts");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find("Quit the panel? This also closes every game and server started from "
                             "it."),
                  std::string::npos);
        EXPECT_NE(page->find(" The map editor has unsaved changes; they will be lost."),
                  std::string::npos)
            << "what the question adds while the editor has unsaved edits";
        EXPECT_NE(page->find("You can close this tab."), std::string::npos);
    });
}

// The map editor's served script carries the questions asked before unsaved edits are lost.
TEST(ConfigServerTest, EditorScriptCarriesTheQuestionsBeforeUnsavedEditsAreLost) {
    std::string const config_dir = tempConfigDir("config_server_test_editor_questions");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const script = httpRequest(port, "GET", "/editor/editor.js");
        ASSERT_TRUE(script.has_value());
        ASSERT_TRUE(hasStatus(*script, "200")) << script->substr(0, script->find("\r\n"));
        for (char const* question :
             {"The map has unsaved changes. Open another map and lose them?",
              "The map has unsaved changes. Start a new map and lose them?"}) {
            EXPECT_NE(script->find(question), std::string::npos) << question;
        }
    });
}

TEST(ConfigServerTest, PageRefreshesOnVisibilityChange) {
    std::string const config_dir = tempConfigDir("config_server_test_visibility");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find("visibilitychange"), std::string::npos);
        bool const single_quoted = page->find("addEventListener('focus'") != std::string::npos;
        bool const double_quoted = page->find("addEventListener(\"focus\"") != std::string::npos;
        EXPECT_TRUE(single_quoted || double_quoted) << "a window focus listener";
    });
}

// The info page's wordmark holds one hidden inline SVG and no text; its ids are unique
// (config_server.hpp's GET /info doc).
TEST(ConfigServerTest, InfoPageWordmarkIsOneHiddenSvgAndIdsAreUnique) {
    std::string const config_dir = tempConfigDir("config_server_test_info_wordmark");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/info");
        ASSERT_TRUE(page.has_value());
        // The element carrying class `wordmark` (not the CSS selector).
        std::size_t pos = page->find("class=\"wordmark");
        ASSERT_NE(pos, std::string::npos);
        std::string const tag = tagAround(*page, pos);
        std::string const name = tag.substr(1, tag.find_first_of(" >") - 1);
        std::string const content =
            contentAfter(page->substr(pos), "class=\"wordmark", "</" + name + ">");
        expectOnlyOneHiddenSvg(content, "wordmark");
        EXPECT_TRUE(duplicateIds(*page).empty()) << ::testing::PrintToString(duplicateIds(*page));
    });
}

// Player and effect colours are labelled "player color" / "effect color"; no "suit colour".
TEST(ConfigServerTest, PageLabelsColoursAsPlayerAndEffectColor) {
    std::string const config_dir = tempConfigDir("config_server_test_color_wording");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find("player color"), std::string::npos);
        EXPECT_NE(page->find("effect color"), std::string::npos);
        EXPECT_EQ(page->find("suit colour"), std::string::npos);
    });
}

// GET /info serves the embedded info page with its eight sections (config_server.hpp's
// GET /info doc).
TEST(ConfigServerTest, GetInfoServesTheInfoPage) {
    std::string const config_dir = tempConfigDir("config_server_test_info_page");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/info");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find("text/html; charset=utf-8"), std::string::npos);
        for (char const* section :
             {"page-home", "page-gameplay", "page-equipment", "page-stats", "page-engine",
              "page-visuals", "page-story", "page-design", "page-about", "page-blog"}) {
            EXPECT_NE(page->find(section), std::string::npos) << section;
        }
        for (char const* part : {"id=\"weapon-graph-data\"", "class=\"graph-matrix\"",
                                 "class=\"stats compact weapon-table\""}) {
            EXPECT_NE(page->find(part), std::string::npos) << part;
        }
    });
}

std::size_t countOf(std::string_view text, std::string_view part) {
    std::size_t count = 0;
    for (std::size_t at = text.find(part); at != std::string_view::npos;
         at = text.find(part, at + part.size())) {
        ++count;
    }
    return count;
}

// Smoke: the panel's info frame opens the built info page on its blog. GET /info?embedded
// serves exactly the bytes of the generated info.html (config_server.hpp: one embedded page,
// the query string ignored), and that page carries the nine tabs, the stats tab's weapon table
// and the three concept pictures of make_info_page.py's "Page shape".
TEST(ConfigServerTest, InfoFrameServesTheBuiltPageOnItsBlog) {
    std::ifstream file("src/unbound/serve/info.html", std::ios::binary);
    ASSERT_TRUE(file.is_open()) << "info.html is a data file of this test";
    std::string const built{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::string const config_dir = tempConfigDir("config_server_test_info_smoke");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const panel = httpRequest(port, "GET", "/");
        ASSERT_TRUE(panel.has_value());
        EXPECT_NE(panel->find("/info?embedded#blog"), std::string::npos);
        auto const response = httpRequest(port, "GET", "/info?embedded");
        ASSERT_TRUE(response.has_value());
        std::size_t const head_end = response->find("\r\n\r\n");
        ASSERT_NE(head_end, std::string::npos);
        std::string_view const body = std::string_view(*response).substr(head_end + 4);
        EXPECT_TRUE(body == built) << "served " << body.size() << " bytes, built " << built.size();

        std::size_t const nav = body.find("<nav class=\"tabs\"");
        ASSERT_NE(nav, std::string_view::npos);
        std::string_view const tabs = body.substr(nav, body.find("</nav>", nav) - nav);
        EXPECT_EQ(countOf(tabs, "data-page=\""), 9U);

        std::size_t const stats = body.find("id=\"page-stats\"");
        ASSERT_NE(stats, std::string_view::npos);
        std::size_t const next = body.find("class=\"page\"", stats);
        std::string_view const stats_page = body.substr(stats, next - stats);
        EXPECT_NE(stats_page.find("weapon-table"), std::string_view::npos);
        EXPECT_NE(stats_page.find("<table"), std::string_view::npos);

        EXPECT_EQ(countOf(body, "<figure class=\"concept\""), 3U);
        EXPECT_EQ(countOf(body, "src=\"data:image/webp;base64,"), 3U);
    });
}

TEST(ConfigServerTest, GetConfigsListsDiscoveredNamesPerDomain) {
    std::string const config_dir = tempConfigDir("config_server_test_configs_list");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const listing = httpRequest(port, "GET", "/configs");
        ASSERT_TRUE(listing.has_value());
        EXPECT_NE(listing->find("200 OK"), std::string::npos);
        EXPECT_NE(listing->find("application/json"), std::string::npos);
        // Every domain is present with at least "default", even before
        // anything has been saved -- discoverConfigNames always includes it.
        for (char const* domain : {"graphics", "input", "player", "server", "hud", "loadouts"}) {
            EXPECT_NE(listing->find(std::string("\"") + domain + "\":["), std::string::npos)
                << "missing domain: " << domain;
        }
        EXPECT_NE(listing->find("\"default\""), std::string::npos);
    });
}

TEST(ConfigServerTest, NamedDomainConfigRoundTripsSaveAndRead) {
    std::string const config_dir = tempConfigDir("config_server_test_named_roundtrip");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body = "bind_jump = F1, \nbind_ski = F2, \n";
        auto const saved = httpRequest(port, "POST", "/configs/input/myname", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos);
        EXPECT_NE(saved->find("saved"), std::string::npos);

        // The name now shows up in the domain's discovery list.
        auto const listing = httpRequest(port, "GET", "/configs");
        ASSERT_TRUE(listing.has_value());
        EXPECT_NE(listing->find("\"myname\""), std::string::npos);

        // GET reads back the exact text just written.
        auto const read_back = httpRequest(port, "GET", "/configs/input/myname");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find("200 OK"), std::string::npos);
        EXPECT_NE(read_back->find("bind_jump = F1"), std::string::npos);

        // Selecting it as active and loading the merged view carries the value.
        auto const active = httpRequest(port, "POST", "/configs/active", "input = myname\n");
        ASSERT_TRUE(active.has_value());
        EXPECT_NE(active->find("200 OK"), std::string::npos);
        GameConfig const merged = loadGameConfigFromDomains(config_dir);
        EXPECT_EQ(merged.bind_jump.primary, "F1");

        // A name that fails the grammar, or an unknown domain, or a name
        // that was never saved, all 404 rather than crash.
        auto const bad_name = httpRequest(port, "GET", "/configs/input/Bad_Name!");
        ASSERT_TRUE(bad_name.has_value());
        EXPECT_NE(bad_name->find("404"), std::string::npos);
        auto const bad_domain = httpRequest(port, "GET", "/configs/nonsense/myname");
        ASSERT_TRUE(bad_domain.has_value());
        EXPECT_NE(bad_domain->find("404"), std::string::npos);
        auto const never_saved = httpRequest(port, "GET", "/configs/input/neverexisted");
        ASSERT_TRUE(never_saved.has_value());
        EXPECT_NE(never_saved->find("404"), std::string::npos);
    });
}

TEST(ConfigServerTest, PostNamedDomainConfigRejectsCrossDomainKeyWith400) {
    std::string const config_dir = tempConfigDir("config_server_test_cross_domain");
    withPanel(config_dir, [&](std::uint16_t port) {
        // window_width belongs to "graphics", not "input" -- a hard error.
        auto const rejected =
            httpRequest(port, "POST", "/configs/input/myname", "window_width = 999\n");
        ASSERT_TRUE(rejected.has_value());
        EXPECT_NE(rejected->find("400"), std::string::npos);
        EXPECT_NE(rejected->find("window_width"), std::string::npos);

        // Rejected: nothing was written.
        auto const read_back = httpRequest(port, "GET", "/configs/input/myname");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find("404"), std::string::npos);
    });
}

// The loadouts domain's schema rows are ordinary enum fields, same shape as render_mode's -- the
// browser form has nothing bespoke to render them.
TEST(ConfigServerTest, SchemaListsLoadoutFieldsWithTheirInstalledChoices) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_schema");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const schema = httpRequest(port, "GET", "/schema");
        ASSERT_TRUE(schema.has_value());
        EXPECT_NE(schema->find(R"("key":"loadout_3_suit","section":"loadouts","kind":"enum")"),
                  std::string::npos);
        EXPECT_NE(schema->find(R"("choices":["light","medium","heavy"])"), std::string::npos);
        EXPECT_NE(schema->find(R"("key":"loadout_3_weapon_4","section":"loadouts","kind":"enum")"),
                  std::string::npos);
        EXPECT_NE(schema->find(R"("key":"loadout_3_name","section":"loadouts","kind":"string")"),
                  std::string::npos);
    });
}

// The named-domain save/read/select path (already proven generically for "input" above) carries
// real weapon-table config tokens for "loadouts" -- what the in-game screen's own Save writes and
// what the browser panel round-trips through the same schema form.
TEST(ConfigServerTest, LoadoutsDomainNamedConfigRoundTripsRealWeaponTokens) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_roundtrip");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body =
            "loadout_4_name = Lobber\n"
            "loadout_4_suit = heavy\n"
            "loadout_4_weapon_1 = shotgun\n"
            "loadout_4_weapon_3 = disc_launcher_m\n"
            "loadout_4_weapon_4 = mortar\n";
        auto const saved = httpRequest(port, "POST", "/configs/loadouts/myset", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos);
        EXPECT_NE(saved->find("saved"), std::string::npos);

        auto const active = httpRequest(port, "POST", "/configs/active", "loadouts = myset\n");
        ASSERT_TRUE(active.has_value());
        EXPECT_NE(active->find("200 OK"), std::string::npos);

        GameConfig const merged = loadGameConfigFromDomains(config_dir);
        EXPECT_EQ(merged.loadout_4_name, "Lobber");
        EXPECT_EQ(merged.loadout_4_suit, "heavy");
        EXPECT_EQ(merged.loadout_4_weapon_1, "shotgun");
        EXPECT_EQ(merged.loadout_4_weapon_3, "disc_launcher_m");
        EXPECT_EQ(merged.loadout_4_weapon_4, "mortar");
    });
}

// An unrecognized weapon token is a soft warning, not a rejection -- config_server.hpp's own
// contract ("plus one line per parse warning") applies to the loadouts domain
// exactly like every other one: the file is still written.
TEST(ConfigServerTest, LoadoutsDomainPostWarnsOnUnknownWeaponTokenButStillSaves) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_bad_token");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const saved = httpRequest(port, "POST", "/configs/loadouts/myset2",
                                       "loadout_2_weapon_2 = frobnicator\n");
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos);
        EXPECT_NE(saved->find("saved"), std::string::npos);
        EXPECT_NE(saved->find("loadout_2_weapon_2"),
                  std::string::npos);  // the warning names the key

        auto const read_back = httpRequest(port, "GET", "/configs/loadouts/myset2");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find("200 OK"), std::string::npos);  // written despite the warning
    });
}

// Same cross-domain hard-error rule as PostNamedDomainConfigRejectsCrossDomainKeyWith400 above,
// exercised for "loadouts" specifically.
TEST(ConfigServerTest, LoadoutsDomainPostRejectsCrossDomainKeyWith400) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_cross_domain");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const rejected =
            httpRequest(port, "POST", "/configs/loadouts/myset3", "window_width = 999\n");
        ASSERT_TRUE(rejected.has_value());
        EXPECT_NE(rejected->find("400"), std::string::npos);
        EXPECT_NE(rejected->find("window_width"), std::string::npos);

        auto const read_back = httpRequest(port, "GET", "/configs/loadouts/myset3");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find("404"), std::string::npos);  // nothing written
    });
}

// -- HUD domain --------------------------------------

// The hud domain's 64 rows are plain (unconstrained) string fields, same shape as loadout_N_name's
// -- the browser form's HUD tab has nothing bespoke to render them either.
TEST(ConfigServerTest, SchemaListsHudElementFieldsAsStringFields) {
    std::string const config_dir = tempConfigDir("config_server_test_hud_schema");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const schema = httpRequest(port, "GET", "/schema");
        ASSERT_TRUE(schema.has_value());
        EXPECT_NE(schema->find(R"("key":"hud_element_1","section":"hud","kind":"string")"),
                  std::string::npos);
        EXPECT_NE(schema->find(R"("key":"hud_element_64","section":"hud","kind":"string")"),
                  std::string::npos);
        // The seeded default for line 1 is served as the schema's own default text, same as any
        // other string field (the shipped line carries no character JSON escapes).
        EXPECT_NE(schema->find(R"("default":")" + GameConfig{}.hud_element_1 + "\""),
                  std::string::npos);
    });
}

// The named-domain save/read/select path (already proven generically for "input"/"loadouts" above)
// carries a real HUD element line -- what the in-game HUD tab's own Save writes and what the
// browser panel's rows round-trip through the same schema form.
TEST(ConfigServerTest, HudDomainNamedConfigRoundTripsAnElementLine) {
    std::string const config_dir = tempConfigDir("config_server_test_hud_roundtrip");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body = "hud_element_4 = type=fps anchor=top-left offset=8,28\n";
        auto const saved = httpRequest(port, "POST", "/configs/hud/myhud", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos);
        EXPECT_NE(saved->find("saved"), std::string::npos);

        auto const active = httpRequest(port, "POST", "/configs/active", "hud = myhud\n");
        ASSERT_TRUE(active.has_value());
        EXPECT_NE(active->find("200 OK"), std::string::npos);

        GameConfig const merged = loadGameConfigFromDomains(config_dir);
        EXPECT_EQ(merged.hud_element_4, "type=fps anchor=top-left offset=8,28");
        // The other 63 lines fall back to their seeded defaults, untouched by this one-line edit.
        GameConfig const defaults;
        EXPECT_EQ(merged.hud_element_1, defaults.hud_element_1);
    });
}

// A hud save lists both layouts' grammar errors, one "<key>: <message>" line each, and saves the
// file regardless.
TEST(ConfigServerTest, HudSaveReportsGrammarErrorsOfBothLayoutsAndSavesTheFile) {
    std::string const config_dir = tempConfigDir("config_server_test_hud_both_reports");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body =
            "hud_element_4 = type=no_such_type anchor=top-left\n"
            "spectator_element_2 = type=no_such_type anchor=top-left\n";
        auto const saved = httpRequest(port, "POST", "/configs/hud/brokenhud", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos);
        EXPECT_NE(saved->find("saved"), std::string::npos);
        EXPECT_NE(saved->find("\nhud_element_4: "), std::string::npos) << *saved;
        EXPECT_NE(saved->find("\nspectator_element_2: "), std::string::npos) << *saved;

        auto const read_back = httpRequest(port, "GET", "/configs/hud/brokenhud");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find("200 OK"), std::string::npos);
        EXPECT_NE(read_back->find("spectator_element_2 = type=no_such_type"), std::string::npos);
    });
}

// The preview's undo-drag button and the click-to-select state variable, the same
// page-string pins the tabs get in ServesThePageAndStartsLikeTheBrowserFlow above -- the JS
// behaviour itself (drag/undo/selection sync) is playtest-only (no JS harness in this repo).
TEST(ConfigServerTest, PageCarriesTheHudUndoButtonAndTheSelectionState) {
    std::string const config_dir = tempConfigDir("config_server_test_hud_undo_selection");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find(R"(id="hud-undo")"), std::string::npos);
        EXPECT_NE(page->find("hudSelectedKey"), std::string::npos);
    });
}

// Same cross-domain hard-error rule as PostNamedDomainConfigRejectsCrossDomainKeyWith400 above,
// exercised for "hud" specifically.
TEST(ConfigServerTest, HudDomainPostRejectsCrossDomainKeyWith400) {
    std::string const config_dir = tempConfigDir("config_server_test_hud_cross_domain");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const rejected =
            httpRequest(port, "POST", "/configs/hud/myhud2", "window_width = 999\n");
        ASSERT_TRUE(rejected.has_value());
        EXPECT_NE(rejected->find("400"), std::string::npos);
        EXPECT_NE(rejected->find("window_width"), std::string::npos);

        auto const read_back = httpRequest(port, "GET", "/configs/hud/myhud2");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find("404"), std::string::npos);  // nothing written
    });
}

// -- Play tab watch view --------------------------------------

// Against a dead port (nobody answers the out-of-band overview query), config_server.hpp's own
// endpoint comment promises JSON {"ok":false,"error":"..."}, the same "offline" failure text the
// sibling /query endpoint gives -- within its own budget, not a hang.
TEST(ConfigServerTest, OverviewAgainstAnUnreachableAddressComesBackOfflineAsJson) {
    std::string const config_dir = tempConfigDir("config_server_test_overview_offline");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const overview = httpRequest(port, "POST", "/overview", "127.0.0.1:9");
        ASSERT_TRUE(overview.has_value());
        EXPECT_NE(overview->find("200 OK"), std::string::npos);
        EXPECT_NE(overview->find("application/json"), std::string::npos);
        EXPECT_NE(overview->find(R"({"ok":false,"error":")"), std::string::npos) << *overview;
        EXPECT_NE(overview->find("offline"), std::string::npos) << *overview;
    });
}

// Same failure shape as /overview above, for the terrain-shading query.
TEST(ConfigServerTest, OverviewTerrainAgainstAnUnreachableAddressComesBackOfflineAsJson) {
    std::string const config_dir = tempConfigDir("config_server_test_overview_terrain_offline");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const overview_terrain = httpRequest(port, "POST", "/overview_terrain", "127.0.0.1:9");
        ASSERT_TRUE(overview_terrain.has_value());
        EXPECT_NE(overview_terrain->find("200 OK"), std::string::npos);
        EXPECT_NE(overview_terrain->find("application/json"), std::string::npos);
        EXPECT_NE(overview_terrain->find(R"({"ok":false,"error":")"), std::string::npos)
            << *overview_terrain;
        EXPECT_NE(overview_terrain->find("offline"), std::string::npos) << *overview_terrain;
    });
}

// The Play tab's watch checkbox and canvas are part of the page markup unconditionally (the JS
// polling/draw behaviour itself is playtest-only -- no JS harness in this repo).
TEST(ConfigServerTest, PageCarriesTheWatchCheckboxAndCanvas) {
    std::string const config_dir = tempConfigDir("config_server_test_watch_markup");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_NE(page->find(R"(id="play-watch")"), std::string::npos);
        EXPECT_NE(page->find(R"(id="play-map")"), std::string::npos);
    });
}

// -- Crosshair files -----------------------------------------

TEST(ConfigServerTest, GetCrosshairsListsDefaultThenDiscoversSavedNames) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshairs_list");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const fresh = httpRequest(port, "GET", "/crosshairs");
        ASSERT_TRUE(fresh.has_value());
        EXPECT_NE(fresh->find("200 OK"), std::string::npos);
        EXPECT_NE(fresh->find("\"default\""), std::string::npos) << *fresh;

        auto const saved = httpRequest(port, "POST", "/crosshairs/mine", "# mine\n");
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos);

        auto const listing = httpRequest(port, "GET", "/crosshairs");
        ASSERT_TRUE(listing.has_value());
        EXPECT_NE(listing->find("\"mine\""), std::string::npos) << *listing;
    });
}

TEST(ConfigServerTest, PostCrosshairSavesTheBodyVerbatimAndGetReadsItBackIdentically) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_roundtrip");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body = std::string(defaultCrosshairFileText());
        auto const saved = httpRequest(port, "POST", "/crosshairs/mine", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos);
        // Zero parseCrosshairFile errors: the response body is exactly "saved <path>\n".
        EXPECT_NE(saved->find("\r\n\r\nsaved "), std::string::npos) << *saved;
        EXPECT_TRUE(saved->ends_with("mine.crosshair.cfg\n")) << *saved;

        auto const read_back = httpRequest(port, "GET", "/crosshairs/mine");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find("200 OK"), std::string::npos);
        EXPECT_NE(read_back->find(body), std::string::npos) << *read_back;
    });
}

TEST(ConfigServerTest, PostCrosshairWithABadLineStillSavesAndReportsTheParseError) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_bad_line");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body = "type=panel anchor=center offset=0,0 group=default size=1,1\n";
        auto const saved = httpRequest(port, "POST", "/crosshairs/mine", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos);
        EXPECT_NE(saved->find("line 1: crosshair lines must be type line, circle or text"),
                  std::string::npos)
            << *saved;

        // Errors don't block the save -- the file is still written verbatim.
        auto const read_back = httpRequest(port, "GET", "/crosshairs/mine");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find(body), std::string::npos) << *read_back;
    });
}

TEST(ConfigServerTest, PostCrosshairWithAnInvalidNameIs404) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_bad_name");
    withPanel(config_dir, [&](std::uint16_t port) {
        // A literal space in the HTTP target breaks the request line itself (see
        // NamedDomainConfigRoundTripsSaveAndRead's own "Bad_Name!" above) -- "!" is not part of
        // isValidConfigName's grammar and stays a single well-formed path segment.
        auto const rejected = httpRequest(port, "POST", "/crosshairs/Bad_Name!", "# x\n");
        ASSERT_TRUE(rejected.has_value());
        EXPECT_NE(rejected->find("404"), std::string::npos);
    });
}

TEST(ConfigServerTest, GetCrosshairWithATraversalNameIs404) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_traversal");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const rejected = httpRequest(port, "GET", "/crosshairs/../x");
        ASSERT_TRUE(rejected.has_value());
        EXPECT_NE(rejected->find("404"), std::string::npos);
    });
}

// An absent default crosshair file reads as the text ensureConfigDir seeds it with.
TEST(ConfigServerTest, GetAnAbsentDefaultCrosshairServesTheSeedText) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_default_absent");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::filesystem::remove(config_dir + "/" + crosshairFileName("default"));
        auto const response = httpRequest(port, "GET", "/crosshairs/default");
        ASSERT_TRUE(response.has_value());
        EXPECT_TRUE(hasStatus(*response, "200")) << *response;
        std::size_t const body = response->find("\r\n\r\n");
        ASSERT_NE(body, std::string::npos);
        EXPECT_EQ(response->substr(body + 4), std::string(defaultCrosshairFileText()));
    });
}

// GET /favicon.ico answers 204 with no body.
TEST(ConfigServerTest, FaviconIsNoContent) {
    std::string const config_dir = tempConfigDir("config_server_test_favicon");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/favicon.ico");
        ASSERT_TRUE(response.has_value());
        EXPECT_TRUE(hasStatus(*response, "204")) << *response;
        std::size_t const body = response->find("\r\n\r\n");
        ASSERT_NE(body, std::string::npos);
        EXPECT_EQ(response->substr(body + 4), "");
    });
}

TEST(ConfigServerTest, GetAnAbsentCrosshairIs404NamingNotFound) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_absent");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const missing = httpRequest(port, "GET", "/crosshairs/absent");
        ASSERT_TRUE(missing.has_value());
        EXPECT_TRUE(hasStatus(*missing, "404")) << *missing;
        EXPECT_NE(missing->find("not found"), std::string::npos) << *missing;
    });
}

TEST(ConfigServerTest, GetCrosshairSelectorsListsPerWeaponTokensAndOmitsNone) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_selectors");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const selectors = httpRequest(port, "GET", "/crosshair_selectors");
        ASSERT_TRUE(selectors.has_value());
        EXPECT_NE(selectors->find("200 OK"), std::string::npos);
        EXPECT_NE(selectors->find("application/json"), std::string::npos);
        EXPECT_NE(
            selectors->find(R"("token":"disc_launcher_s","family":"disc_launcher","kind":"disc")"),
            std::string::npos)
            << *selectors;
        EXPECT_NE(selectors->find(R"("token":"sword","family":"sword","kind":null)"),
                  std::string::npos)
            << *selectors;
        EXPECT_EQ(selectors->find(R"("token":"none")"), std::string::npos) << *selectors;
    });
}

TEST(ConfigServerTest, PageCarriesTheCrosshairPanelMarkers) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_page_markers");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        for (char const* marker :
             {R"(id="crosshair-preview")", R"(id="crosshair-weapon")", R"(id="crosshair-zoom")",
              R"(id="cfg-crosshair")", R"(id="form-crosshair")", "crosshair_selectors"}) {
            EXPECT_NE(page->find(marker), std::string::npos) << "missing marker: " << marker;
        }
    });
}

// The page's Doxygen: the three HUD kind buttons and the crosshair
// editor's own panel id.
TEST(ConfigServerTest, PageCarriesTheHudKindButtonsAndTheCrosshairPanel) {
    std::string const config_dir = tempConfigDir("config_server_test_hud_kind_ids");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        for (char const* marker : {R"(id="hud-kind-player")", R"(id="hud-kind-spectator")",
                                   R"(id="hud-kind-crosshair")", R"(id="crosshair-panel")"}) {
            EXPECT_NE(page->find(marker), std::string::npos) << "missing marker: " << marker;
        }
    });
}

// -- /crosshair_selectors ---------------------------------------------

// The route doc: one row per weapon::WeaponType but none, each carrying "melee", true exactly for
// weapon::isMeleeWeapon(type).
TEST(ConfigServerTest, CrosshairSelectorsMarksMeleeOnEveryRowExactlyForMeleeWeapons) {
    std::string const config_dir = tempConfigDir("config_server_test_crosshair_selectors_melee");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/crosshair_selectors");
        ASSERT_TRUE(response.has_value());
        EXPECT_NE(response->find("200 OK"), std::string::npos);
        std::string body = response->substr(response->find("\r\n\r\n") + 4);
        std::erase_if(body, [](char c) { return std::isspace(static_cast<unsigned char>(c)); });

        std::map<std::string, bool> melee_by_token;
        std::size_t rows = 0;
        for (std::size_t open = body.find('{', 1); open != std::string::npos;
             open = body.find('{', open + 1)) {
            std::size_t const close = body.find('}', open);
            ASSERT_NE(close, std::string::npos);
            std::string const row = body.substr(open, close - open);
            std::size_t const tok = row.find("\"token\":\"");
            if (tok == std::string::npos) continue;
            ++rows;
            std::size_t const start = tok + 9;
            std::string const token = row.substr(start, row.find('"', start) - start);
            bool const is_true = row.find("\"melee\":true") != std::string::npos;
            bool const is_false = row.find("\"melee\":false") != std::string::npos;
            EXPECT_TRUE(is_true != is_false) << "row without a boolean melee: " << row;
            melee_by_token[token] = is_true;
        }
        EXPECT_EQ(rows, static_cast<std::size_t>(weapon::WeaponType::k_count) - 1);
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (w == weapon::WeaponType::k_none) continue;
            auto const it = melee_by_token.find(std::string(weapon::name(w)));
            ASSERT_NE(it, melee_by_token.end()) << "missing row: " << weapon::name(w);
            EXPECT_EQ(it->second, weapon::isMeleeWeapon(w)) << weapon::name(w);
        }
    });
}

// -- /loadout_tables --------------------------------------------------

// The endpoint's own comment: every real weapon's config token except arm_throw/none (a melee-
// category token -- "sword", "shock_baton", "speed_lance", "buckler" -- lives in its own
// "melee_weapons" list instead), the three suits, the four loadout-eligible arm items (flag is
// never a valid loadout choice), and every grenade chassis/payload token -- all as plain substring
// checks.
TEST(ConfigServerTest, LoadoutTablesListsEveryWeaponSuitArmItemAndGrenadeToken) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_tokens");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        EXPECT_NE(response->find("200 OK"), std::string::npos);
        EXPECT_NE(response->find("application/json"), std::string::npos);
        EXPECT_NE(response->find("\"warning\""), std::string::npos) << *response;

        for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
            weapon::WeaponType const w = static_cast<weapon::WeaponType>(i);
            if (weapon::isArmItemWeapon(w) || w == weapon::WeaponType::k_none) continue;
            std::string const token = "\"" + std::string(weapon::name(w)) + "\"";
            EXPECT_NE(response->find(token), std::string::npos)
                << "missing weapon token: " << token;
        }
        EXPECT_EQ(response->find("\"arm_throw\""), std::string::npos) << *response;

        for (char const* suit_token : {"light", "medium", "heavy"}) {
            EXPECT_NE(response->find(std::string("\"") + suit_token + "\""), std::string::npos)
                << "missing suit token: " << suit_token;
        }

        for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_protector_turret,
                                   ArmItem::k_weapon, ArmItem::k_grapple}) {
            std::string const token = "\"" + std::string(armItemToken(item)) + "\"";
            EXPECT_NE(response->find(token), std::string::npos)
                << "missing arm item token: " << token;
        }
        // A loadout may never request the flag (validateLoadout rejects it): it must not be
        // listed as a choosable arm item.
        EXPECT_EQ(response->find("\"flag\""), std::string::npos) << *response;

        for (weapon::ImpactBehavior const behavior : armThrowBehaviors()) {
            std::string const token = "\"" + std::string(weapon::name(behavior)) + "\"";
            EXPECT_NE(response->find(token), std::string::npos)
                << "missing chassis token: " << token;
        }
        for (std::size_t i = 0; i < armThrowPayloads().size(); ++i) {
            std::string const token =
                "\"" + std::string(weapon::name(armThrowPayloads()[i])) + "\"";
            EXPECT_NE(response->find(token), std::string::npos)
                << "missing payload token: " << token;
        }
    });
}

// unbound/game/loadout_stats.hpp's weaponStats has its own \pre:
// "weapon::describe(t).firing.pellets >
// 0". Neither k_sword nor k_shock_baton satisfies that (unbound/common/weapon/weapon_table.hpp's
// own \detail:
// pellets == 0 for both), so neither token's own WeaponStats-shaped object can legitimately sit
// inside this endpoint's "weapons" array (config_server.hpp's own doc: that array holds exactly the
// WeaponStats field set) -- even though the broader substring check above finds both tokens
// SOMEWHERE in the response (their own melee entry; config_server.hpp's
// own Doxygen for this endpoint does not yet name that entry, so its own shape is not pinned here).
TEST(ConfigServerTest, LoadoutTablesWeaponsArraySpecificallyExcludesTheMeleeCategoryTokens) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_weapons_array");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const weapons_pos = response->find("\"weapons\":[");
        ASSERT_NE(weapons_pos, std::string::npos) << *response;
        // The array's own close bracket sits right before the NEXT top-level key, whatever that
        // key is named (config_server.hpp's own Doxygen does not yet name it -- see this test's
        // own comment above) -- found generically as "]," followed by a quote, rather than a
        // literal key name this test would otherwise be pinning undocumented behaviour to.
        std::size_t const array_end = response->find("],", weapons_pos);
        ASSERT_NE(array_end, std::string::npos) << *response;
        std::string const weapons_array = response->substr(weapons_pos, array_end - weapons_pos);

        EXPECT_EQ(weapons_array.find(R"("token":"sword")"), std::string::npos) << weapons_array;
        EXPECT_EQ(weapons_array.find(R"("token":"shock_baton")"), std::string::npos)
            << weapons_array;
        EXPECT_NE(weapons_array.find(R"("token":"pistol")"), std::string::npos)
            << "a real firing weapon must still be listed";
    });
}

// Finds each of `keys`, in order, as a JSON key ("key":) starting no earlier than `from` -- pins
// an object's own field order straight off config_server.hpp's /loadout_tables Doxygen (fix round
// 1: it now names every per-object key) without needing to know each field's actual value.
void expectKeysAppearInOrderFrom(std::string const& json, std::size_t from,
                                 std::vector<std::string> const& keys) {
    std::size_t pos = from;
    for (std::string const& key : keys) {
        std::string const needle = "\"" + key + "\":";
        std::size_t const found = json.find(needle, pos);
        EXPECT_NE(found, std::string::npos) << "missing/out-of-order key: " << key;
        if (found == std::string::npos) return;
        pos = found + needle.size();
    }
}

// The endpoint's own updated Doxygen names every suit-object key in order, capacity's sub-object
// included -- pinned against the first suit entry.
TEST(ConfigServerTest, LoadoutTablesSuitObjectsCarryEveryDocumentedKeyInOrder) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_suit_keys");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const suits_pos = response->find("\"suits\"");
        ASSERT_NE(suits_pos, std::string::npos) << *response;
        expectKeysAppearInOrderFrom(
            *response, suits_pos,
            {"token", "name", "hitpoints", "shield", "energy", "regen", "mass_kg", "thrusters",
             "grenades", "slots", "radius_mm", "capacity", "sidearm", "small", "medium", "large"});
    });
}

// Each suit object's "radius_mm" is the suit table's capsule radius, suits in SuitType order --
// the browser watch canvas draws agents from it.
TEST(ConfigServerTest, LoadoutTablesSuitRadiiComeFromTheSuitTable) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_suit_radii");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t pos = response->find("\"suits\":[");
        ASSERT_NE(pos, std::string::npos) << *response;
        for (suit::SuitDescription const& row : suit::k_suits) {
            std::string const token = "\"token\":\"" + std::string(suit::name(row.type)) + "\"";
            pos = response->find(token, pos);
            ASSERT_NE(pos, std::string::npos) << token;
            std::string const radius =
                "\"radius_mm\":" + std::to_string(row.radius.numerical_value_in(mm)) + ",";
            std::size_t const next_suit = response->find("\"token\":", pos + token.size());
            std::size_t const found = response->find(radius, pos);
            EXPECT_NE(found, std::string::npos) << radius;
            EXPECT_LT(found, next_suit) << radius;
        }
    });
}

// "categories" lists the four capacity classes in rank order, each with capacityPipCount.
TEST(ConfigServerTest, LoadoutTablesCategoriesCarryRankAndPips) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_categories");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const pos = response->find("\"categories\":[");
        ASSERT_NE(pos, std::string::npos) << *response;
        std::string const array = response->substr(pos, response->find(']', pos) - pos);
        std::size_t from = 0;
        int rank = 0;
        for (weapon::WeaponCategoryType const category :
             {weapon::WeaponCategoryType::k_side_arm, weapon::WeaponCategoryType::k_small,
              weapon::WeaponCategoryType::k_medium, weapon::WeaponCategoryType::k_large}) {
            std::string const entry =
                "{\"token\":\"" + std::string(weapon::name(category)) +
                "\",\"rank\":" + std::to_string(rank) +
                ",\"pips\":" + std::to_string(static_cast<int>(capacityPipCount(category))) + "}";
            std::size_t const found = array.find(entry, from);
            EXPECT_NE(found, std::string::npos) << "missing or out of order: " << entry << "\n"
                                                << array;
            if (found != std::string::npos) from = found + entry.size();
            ++rank;
        }
    });
}

// Every suit object carries its default loadout's tokens, equal to loadoutTokens of
// defaultLoadout(suit), under the documented keys.
TEST(ConfigServerTest, LoadoutTablesSuitsCarryTheirDefaultLoadoutTokens) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_default");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const suits_pos = response->find("\"suits\"");
        ASSERT_NE(suits_pos, std::string::npos) << *response;
        for (suit::SuitType const t :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            std::string const token_key = "\"token\":\"" + std::string(suit::name(t)) + "\"";
            std::size_t const pos = response->find(token_key, suits_pos);
            ASSERT_NE(pos, std::string::npos) << token_key;
            std::size_t const def = response->find("\"default_loadout\":{", pos);
            ASSERT_NE(def, std::string::npos) << token_key;
            std::size_t const next_suit = response->find("\"token\":\"", pos + token_key.size());
            EXPECT_LT(def, next_suit) << "default_loadout belongs to " << token_key;
            std::size_t const end = response->find('}', def);
            ASSERT_NE(end, std::string::npos);
            std::string const object = response->substr(def, end - def);
            LoadoutTokens const want = loadoutTokens(defaultLoadout(t));
            std::vector<std::pair<std::string, std::string>> const fields = {
                {"melee", want.melee},
                {"weapon_1", want.weapon_1},
                {"weapon_2", want.weapon_2},
                {"weapon_3", want.weapon_3},
                {"weapon_4", want.weapon_4},
                {"arm_item", want.arm_item},
                {"grenade_chassis", want.grenade_chassis},
                {"grenade_payload", want.grenade_payload},
                {"arm_weapon", want.arm_weapon}};
            for (auto const& [key, value] : fields) {
                EXPECT_NE(object.find("\"" + key + "\":\"" + value + "\""), std::string::npos)
                    << suit::name(t) << " " << key << " != " << value << " in " << object;
            }
        }
    });
}

// Same, for every weapon-object key.
TEST(ConfigServerTest, LoadoutTablesWeaponObjectsCarryEveryDocumentedKeyInOrder) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_weapon_keys");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const weapons_pos = response->find("\"weapons\"");
        ASSERT_NE(weapons_pos, std::string::npos) << *response;
        expectKeysAppearInOrderFrom(
            *response, weapons_pos,
            {"token", "name", "category", "profile", "dps", "splash_dps", "hits_to_kill",
             "refill_s", "shot_damage", "knockback_ns", "rate", "cooldown_s", "speed_kph",
             "splash_m", "magazine", "reload_s", "arm_only"});
    });
}

// The "weapons" entry of `token` in a /loadout_tables response; empty when it lists none.
std::string weaponEntry(std::string const& response, std::string_view token) {
    std::size_t const begin = response.find("\"weapons\":[");
    std::size_t const end = response.find("\"melee_weapons\"", begin);
    if (begin == std::string::npos || end == std::string::npos) return {};
    std::string const array = response.substr(begin, end - begin);
    std::string const key = "\"token\":\"" + std::string(token) + "\"";
    std::size_t const pos = array.find(key);
    if (pos == std::string::npos) return {};
    return array.substr(pos, array.find("\"token\":", pos + key.size()) - pos);
}

// The number after `"key":` in `entry`.
double jsonNumber(std::string const& entry, std::string const& key) {
    std::string const needle = "\"" + key + "\":";
    std::size_t const pos = entry.find(needle);
    EXPECT_NE(pos, std::string::npos) << key << " in " << entry;
    return pos == std::string::npos ? -1.0 : std::stod(entry.substr(pos + needle.size()));
}

// The raw text of the value after `"key":` in `entry`, up to the next ',' or '}'.
std::string jsonText(std::string const& entry, std::string const& key) {
    std::string const needle = "\"" + key + "\":";
    std::size_t const pos = entry.find(needle);
    EXPECT_NE(pos, std::string::npos) << key << " in " << entry;
    if (pos == std::string::npos) return {};
    std::size_t const begin = pos + needle.size();
    return entry.substr(begin, entry.find_first_of(",}", begin) - begin);
}

// Smoke over the loadout JSON: every listed row carries its WeaponStats, "dps" and "splash_dps" as
// the whole shownDps number, as text, so no fraction is left for the page to round.
TEST(ConfigServerTest, LoadoutTablesWeaponEntriesCarryDpsHitsAndRefillOffWeaponStats) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_dps");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        bool saw_blast = false;
        bool saw_direct_only = false;
        bool saw_railgun = false;
        for (weapon::WeaponDescription const& w : weapon::k_weapons) {
            std::string const entry = weaponEntry(*response, w.name);
            if (entry.empty()) continue;
            WeaponStats const stats = weaponStats(w.type);
            EXPECT_EQ(jsonText(entry, "dps"), std::to_string(shownDps(stats.dps))) << w.name;
            EXPECT_EQ(jsonText(entry, "splash_dps"), std::to_string(shownDps(stats.splash_dps)))
                << w.name;
            EXPECT_EQ(std::llround(jsonNumber(entry, "refill_s")),
                      std::llround(stats.pouch_refill_s))
                << w.name;
            std::string hits = "\"hits_to_kill\":[";
            for (std::size_t i = 0; i < stats.hits_to_kill.size(); ++i) {
                hits += (i > 0 ? "," : "") + std::to_string(stats.hits_to_kill[i]);
            }
            EXPECT_NE(entry.find(hits + "]"), std::string::npos) << hits << " in " << entry;
            saw_blast = saw_blast || stats.splash_dps > 0;
            saw_direct_only = saw_direct_only || (stats.dps > 0 && stats.splash_dps == 0);
            saw_railgun = saw_railgun || w.type == weapon::WeaponType::k_railgun;
        }
        EXPECT_TRUE(saw_blast);
        EXPECT_TRUE(saw_direct_only);
        EXPECT_TRUE(saw_railgun);
    });
}

TEST(ConfigServerTest, LoadoutTablesRailgunEntryHasNoDpsAndARefill) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_railgun");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::string const entry =
            weaponEntry(*response, weapon::describe(weapon::WeaponType::k_railgun).name);
        ASSERT_FALSE(entry.empty()) << *response;
        EXPECT_EQ(jsonNumber(entry, "dps"), 0.0);
        EXPECT_EQ(jsonNumber(entry, "splash_dps"), 0.0);
        EXPECT_GT(jsonNumber(entry, "refill_s"), 0.0);
    });
}

// Same, for every arm-item-object key.
TEST(ConfigServerTest, LoadoutTablesArmItemObjectsCarryEveryDocumentedKeyInOrder) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_arm_item_keys");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const arm_items_pos = response->find("\"arm_items\"");
        ASSERT_NE(arm_items_pos, std::string::npos) << *response;
        expectKeysAppearInOrderFrom(*response, arm_items_pos, {"token", "name", "flag_capable"});
    });
}

// The endpoint's own Doxygen: "flag_capable" is true only for the arm items armCanHandleFlag
// allows (grenade, protector and marker).
TEST(ConfigServerTest, LoadoutTablesFlagCapableMatchesArmCanHandleFlagPerArmItem) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_flag_capable");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        for (ArmItem const item :
             {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_marker_turret,
              ArmItem::k_weapon, ArmItem::k_grapple}) {
            std::string const token_key = "\"token\":\"" + std::string(armItemToken(item)) + "\"";
            std::size_t const pos = response->find(token_key);
            ASSERT_NE(pos, std::string::npos) << "missing arm item token: " << armItemToken(item);
            std::size_t const next_token = response->find("\"token\":\"", pos + token_key.size());
            std::size_t const flag_pos = response->find("\"flag_capable\":", pos);
            ASSERT_NE(flag_pos, std::string::npos) << armItemToken(item);
            ASSERT_LT(flag_pos, next_token)
                << "flag_capable not inside " << armItemToken(item) << "'s own object";
            std::string const expected =
                std::string("\"flag_capable\":") + (armCanHandleFlag(item) ? "true" : "false");
            EXPECT_EQ(response->compare(flag_pos, expected.size(), expected), 0)
                << armItemToken(item) << ": " << *response;
        }
    });
}

// Every "weapons" entry carries "knockback_ns" (checked per object: the
// key count inside the array equals the token count).
TEST(ConfigServerTest, LoadoutTablesEveryWeaponEntryCarriesKnockback) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_knockback");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const begin = response->find("\"weapons\":[");
        ASSERT_NE(begin, std::string::npos) << *response;
        std::size_t const end = response->find("\"melee_weapons\"", begin);
        ASSERT_NE(end, std::string::npos) << *response;
        std::string const array = response->substr(begin, end - begin);
        auto count = [&](std::string const& needle) {
            std::size_t n = 0;
            for (std::size_t p = array.find(needle); p != std::string::npos;
                 p = array.find(needle, p + 1)) {
                ++n;
            }
            return n;
        };
        EXPECT_GT(count("\"token\":"), 0u);
        EXPECT_EQ(count("\"knockback_ns\":"), count("\"token\":")) << array;
    });
}

// Each "melee_weapons" entry carries "armor_damage" =
// meleeHitArmorDamage and a "knockback_ns", after the documented shock keys.
TEST(ConfigServerTest, LoadoutTablesMeleeEntriesCarryArmorDamageAndKnockback) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_melee_armor");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const melee_pos = response->find("\"melee_weapons\"");
        ASSERT_NE(melee_pos, std::string::npos) << *response;
        for (weapon::WeaponType const t :
             {weapon::WeaponType::k_sword, weapon::WeaponType::k_shock_baton,
              weapon::WeaponType::k_speed_lance, weapon::WeaponType::k_buckler}) {
            std::string const token_key = "\"token\":\"" + std::string(weapon::name(t)) + "\"";
            std::size_t const pos = response->find(token_key, melee_pos);
            ASSERT_NE(pos, std::string::npos) << token_key << " " << *response;
            std::size_t const next_token = response->find("\"token\":\"", pos + token_key.size());
            expectKeysAppearInOrderFrom(
                *response, pos,
                {"token", "name", "shock", "energy_cost", "shock_damage_percent", "overcharge_s",
                 "armor_damage", "knockback_ns"});
            std::string const armor_key = "\"armor_damage\":";
            std::size_t const armor_pos = response->find(armor_key, pos);
            ASSERT_LT(armor_pos, next_token) << token_key;
            EXPECT_EQ(std::stoi(response->substr(armor_pos + armor_key.size())),
                      meleeHitArmorDamage(t))
                << token_key;
            EXPECT_LT(response->find("\"knockback_ns\":", pos), next_token) << token_key;
        }
    });
}

// "grenade_blasts" lists every armThrowBehaviors() x armThrowPayloads() pair, each "name" being
// the pair's grenade display name and each "line" grenadeBlastLine for that pair verbatim.
TEST(ConfigServerTest, LoadoutTablesGrenadeBlastsListEveryPairWithItsNameAndLine) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_blasts");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const begin = response->find("\"grenade_blasts\":[");
        ASSERT_NE(begin, std::string::npos) << *response;
        std::size_t const end = response->find(']', begin);
        ASSERT_NE(end, std::string::npos);
        std::string const array = response->substr(begin, end - begin);
        std::size_t entries = 0;
        for (std::size_t p = array.find("\"line\":"); p != std::string::npos;
             p = array.find("\"line\":", p + 1)) {
            ++entries;
        }
        EXPECT_EQ(entries, armThrowBehaviors().size() * armThrowPayloads().size()) << array;
        for (weapon::ImpactBehavior const c : armThrowBehaviors()) {
            for (weapon::PayloadType const p : armThrowPayloads()) {
                std::string const entry =
                    "{\"chassis\":\"" + std::string(weapon::name(c)) + "\",\"payload\":\"" +
                    std::string(weapon::name(p)) + "\",\"name\":\"" +
                    std::string(weapon::describe(weapon::armThrowWeapon(c, p)).display_name) +
                    "\",\"line\":\"" + grenadeBlastLine(c, p) + "\"}";
                EXPECT_NE(array.find(entry), std::string::npos) << entry << "\n" << array;
            }
        }
    });
}

// The endpoint's Doxygen: each arm item's "capacity" object holds armCapacity(suit, item) per
// suit, keyed "light", "medium", "heavy".
TEST(ConfigServerTest, LoadoutTablesArmItemCapacityMatchesArmCapacityPerSuit) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_arm_capacity");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const arm_items_pos = response->find("\"arm_items\"");
        ASSERT_NE(arm_items_pos, std::string::npos) << *response;
        for (ArmItem const item :
             {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_marker_turret,
              ArmItem::k_weapon, ArmItem::k_grapple}) {
            std::string const token_key = "\"token\":\"" + std::string(armItemToken(item)) + "\"";
            std::size_t const pos = response->find(token_key, arm_items_pos);
            ASSERT_NE(pos, std::string::npos) << "missing arm item token: " << armItemToken(item);
            std::size_t const next_token = response->find("\"token\":\"", pos + token_key.size());
            std::size_t const capacity_pos = response->find("\"capacity\":{", pos);
            ASSERT_LT(capacity_pos, next_token)
                << "capacity not inside " << armItemToken(item) << "'s own object";
            for (auto const& [key, suit] : {std::pair{"light", suit::SuitType::k_light},
                                            std::pair{"medium", suit::SuitType::k_medium},
                                            std::pair{"heavy", suit::SuitType::k_heavy}}) {
                std::string const key_text = "\"" + std::string(key) + "\":";
                std::size_t const found = response->find(key_text, capacity_pos);
                ASSERT_LT(found, next_token)
                    << armItemToken(item) << " " << key << ": " << *response;
                EXPECT_EQ(std::stoi(response->substr(found + key_text.size())),
                          armCapacity(suit, item))
                    << armItemToken(item) << " " << key;
            }
        }
    });
}

// A JSON string literal for `s` (quotes and backslashes escaped).
std::string jsonString(std::string const& s) {
    std::string out = "\"";
    for (char const c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

// The endpoint's Doxygen: every arm item carries "deployable" equal to
// isDeployableArmItem, and only the deployables carry "deployable_label" per suit equal to
// deployableLabel.
TEST(ConfigServerTest, LoadoutTablesArmItemDeployableFieldsMatchDeployableChoice) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_deployable");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const arm_items_pos = response->find("\"arm_items\"");
        ASSERT_NE(arm_items_pos, std::string::npos) << *response;
        for (ArmItem const item :
             {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_marker_turret,
              ArmItem::k_weapon, ArmItem::k_grapple}) {
            std::string const token_key = "\"token\":\"" + std::string(armItemToken(item)) + "\"";
            std::size_t const pos = response->find(token_key, arm_items_pos);
            ASSERT_NE(pos, std::string::npos) << "missing arm item token: " << armItemToken(item);
            std::size_t const next_token = response->find("\"token\":\"", pos + token_key.size());
            std::string const object = response->substr(pos, next_token - pos);

            std::string const expected =
                std::string("\"deployable\":") + (isDeployableArmItem(item) ? "true" : "false");
            EXPECT_NE(object.find(expected), std::string::npos)
                << armItemToken(item) << ": " << object;
            std::size_t const label_pos = object.find("\"deployable_label\":{");
            if (!isDeployableArmItem(item)) {
                EXPECT_EQ(label_pos, std::string::npos) << armItemToken(item) << ": " << object;
                continue;
            }
            ASSERT_NE(label_pos, std::string::npos) << armItemToken(item) << ": " << object;
            for (auto const& [key, suit] : {std::pair{"light", suit::SuitType::k_light},
                                            std::pair{"medium", suit::SuitType::k_medium},
                                            std::pair{"heavy", suit::SuitType::k_heavy}}) {
                std::string const entry = "\"" + std::string(key) + "\":" +
                                          jsonString(std::string(deployableLabel(suit, item)));
                EXPECT_NE(object.find(entry, label_pos), std::string::npos)
                    << armItemToken(item) << " " << key << ": " << object;
            }
        }
    });
}

TEST(ConfigServerTest, LoadoutTablesDefaultDeployableIsTheTokenOfDefaultDeployable) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_default_dep");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::string const expected =
            "\"default_deployable\":" + jsonString(std::string(armItemToken(defaultDeployable())));
        EXPECT_NE(response->find(expected), std::string::npos) << *response;
    });
}

// The array under `key`, from its "[" to the first "]" after it.
std::string jsonArray(std::string const& json, std::string const& key) {
    std::size_t const start = json.find("\"" + key + "\":[");
    if (start == std::string::npos) return {};
    std::size_t const end = json.find(']', start);
    return end == std::string::npos ? std::string{} : json.substr(start, end - start + 1);
}

// "chassis" and "payloads": one {"token","description"} object per enum value in enum order,
// the description being the C++ function's own line verbatim.
TEST(ConfigServerTest, LoadoutTablesCarryChassisAndPayloadObjectsWithDescriptions) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_grenades");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());

        std::string const chassis = jsonArray(*response, "chassis");
        ASSERT_FALSE(chassis.empty()) << *response;
        std::size_t pos = 0;
        for (weapon::ImpactBehavior const c : armThrowBehaviors()) {
            std::string const object =
                "{\"token\":" + jsonString(std::string(weapon::name(c))) +
                ",\"description\":" + jsonString(grenadeChassisDescription(c)) + "}";
            std::size_t const found = chassis.find(object, pos);
            ASSERT_NE(found, std::string::npos) << object << "\nin " << chassis;
            pos = found + object.size();
        }

        std::string const payloads = jsonArray(*response, "payloads");
        ASSERT_FALSE(payloads.empty()) << *response;
        pos = 0;
        for (weapon::PayloadType const p : armThrowPayloads()) {
            std::string const object =
                "{\"token\":" + jsonString(std::string(weapon::name(p))) +
                ",\"description\":" + jsonString(grenadePayloadDescription(p)) + "}";
            std::size_t const found = payloads.find(object, pos);
            ASSERT_NE(found, std::string::npos) << object << "\nin " << payloads;
            pos = found + object.size();
        }
    });
}

// Every number the endpoint serves for a suit is read from unbound/game/loadout_stats.hpp, never
// re-derived: each suit's object carries its own loadoutStats() readout under the documented keys.
TEST(ConfigServerTest, LoadoutTablesSuitNumbersMatchWhatLoadoutStatsComputes) {
    std::string const config_dir = tempConfigDir("config_server_test_loadout_tables_numbers");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/loadout_tables");
        ASSERT_TRUE(response.has_value());
        std::size_t const suits_pos = response->find("\"suits\"");
        ASSERT_NE(suits_pos, std::string::npos) << *response;
        for (suit::SuitType const suit :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            std::string const token_key = "\"token\":\"" + std::string(suit::name(suit)) + "\"";
            std::size_t const begin = response->find(token_key, suits_pos);
            ASSERT_NE(begin, std::string::npos) << token_key;
            std::size_t const end = response->find("\"default_loadout\":", begin);
            ASSERT_NE(end, std::string::npos) << token_key;
            std::string const object = response->substr(begin, end - begin);
            LoadoutStats const stats = loadoutStats(defaultLoadout(suit));
            std::vector<std::pair<std::string, int>> const fields = {
                {"hitpoints", stats.armor_max},
                {"shield", stats.shield_max},
                {"energy", stats.energy_max},
                {"regen", stats.energy_regen_per_s},
                {"thrusters", stats.thruster_count},
                {"slots", static_cast<int>(stats.weapon_slot_count)},
            };
            for (auto const& [key, value] : fields) {
                std::string const field = "\"" + key + "\":" + std::to_string(value) + ",";
                EXPECT_NE(object.find(field), std::string::npos) << field << "\nin " << object;
            }
        }
    });
}

// -- Server query answer -------------------------------------------------

// Four newline-terminated lines; the first line's prefix follows serverFull for this build's
// version.
TEST(ServerInfoTextTest, FourLinesWithAFullOrOnlinePrefix) {
    ServerInfoData info;
    info.server_name = "den";
    info.map_name = "flat";
    info.max_players = 4;
    std::string const yours = formatGameVersion(k_game_version);
    for (int const count : {0, 3, 4, 6}) {
        info.player_count = static_cast<std::uint8_t>(count);
        std::string const prefix = serverFull(info) ? "full: " : "online: ";
        EXPECT_EQ(serverInfoText(info), prefix + "den\nversion: " + yours +
                                            "\nmap: flat\nplayers: " + std::to_string(count) +
                                            "/4\n");
    }
    info.max_players = 0;
    info.player_count = 200;
    EXPECT_FALSE(serverFull(info));
    EXPECT_EQ(serverInfoText(info),
              "online: den\nversion: " + yours + "\nmap: flat\nplayers: 200/0\n");
    info.max_players = 4;
    info.player_count = 4;
    EXPECT_EQ(serverInfoText(info).rfind("full: den\n", 0), 0U);
}

// A server info for the version tests below: name "den", map "flat", `count` of 4 players.
ServerInfoData versionedInfo(std::optional<GameVersion> version, int count) {
    ServerInfoData info;
    info.server_name = "den";
    info.map_name = "flat";
    info.max_players = 4;
    info.player_count = static_cast<std::uint8_t>(count);
    info.version = version;
    return info;
}

// The spectator part of line 4 shows as soon as either spectator number is above 0.
TEST(ServerInfoTextTest, SpectatorsFollowThePlayersWhenEitherNumberIsAboveZero) {
    ServerInfoData info = versionedInfo(k_game_version, 3);
    auto const last_line = [&] {
        std::string const text = serverInfoText(info);
        return text.substr(text.find("players: "));
    };
    EXPECT_EQ(last_line(), "players: 3/4\n");
    info.max_spectators = 6;
    EXPECT_EQ(last_line(), "players: 3/4, spectators: 0/6\n");
    info.spectator_count = 2;
    EXPECT_EQ(last_line(), "players: 3/4, spectators: 2/6\n");
    info.max_spectators = 0;
    EXPECT_EQ(last_line(), "players: 3/4, spectators: 2/0\n");
}

// A server whose player places are taken is full only once its spectator places are taken too.
TEST(ServerInfoTextTest, FullFollowsServerFullWithSpectatorPlaces) {
    ServerInfoData info = versionedInfo(k_game_version, 4);
    info.max_spectators = 2;
    for (int const watching : {0, 1, 2}) {
        info.spectator_count = static_cast<std::uint8_t>(watching);
        EXPECT_EQ(serverFull(info), watching == 2) << watching;
        EXPECT_TRUE(
            serverInfoText(info).starts_with(serverFull(info) ? "full: den\n" : "online: den\n"))
            << serverInfoText(info);
    }
}

// Another version's server reads "other version: " whether full or not, and line 2 names both
// versions.
TEST(ServerInfoTextTest, AnotherVersionIsOtherVersionAndNamesBoth) {
    GameVersion const other = k_game_versions.end()[-2].version;
    std::string const yours = formatGameVersion(k_game_version);
    for (int const count : {1, 4}) {
        EXPECT_EQ(serverInfoText(versionedInfo(other, count)),
                  "other version: den\nversion: " + formatGameVersion(other) + " (yours " + yours +
                      ")\nmap: flat\nplayers: " + std::to_string(count) + "/4\n");
    }
}

// A server whose reply carried no version reads "other version: " with an unknown version line.
TEST(ServerInfoTextTest, NoVersionIsOtherVersionAndUnknown) {
    std::string const yours = formatGameVersion(k_game_version);
    for (int const count : {1, 4}) {
        EXPECT_EQ(serverInfoText(versionedInfo(std::nullopt, count)),
                  "other version: den\nversion: unknown (yours " + yours +
                      ")\nmap: flat\nplayers: " + std::to_string(count) + "/4\n");
    }
}

// Every answer is exactly four newline-terminated lines.
TEST(ServerInfoTextTest, EveryAnswerHasFourTerminatedLines) {
    std::vector<std::optional<GameVersion>> const versions = {
        k_game_version, k_game_versions.end()[-2].version, std::nullopt};
    for (auto const& version : versions) {
        for (int const count : {0, 4}) {
            std::string const text = serverInfoText(versionedInfo(version, count));
            EXPECT_EQ(std::count(text.begin(), text.end(), '\n'), 4) << text;
            EXPECT_TRUE(text.ends_with('\n')) << text;
        }
    }
}

// -- Replay browser ------------------------------------------------------

TEST(IsReplayFileNameTest, AcceptsWhatTheRecorderNamesFiles) {
    replay::Header const header{replay::Role::k_server, replay::Fidelity::k_high, "cave",
                                1'700'000'000};
    EXPECT_TRUE(isReplayFileName(replay::replayFileName(header, false)));
    EXPECT_TRUE(isReplayFileName(replay::replayFileName(header, true)));
    EXPECT_TRUE(isReplayFileName("a.replay.ubd"));
}

TEST(IsReplayFileNameTest, AcceptsOneCharacterBeforeTheReplaySuffix) {
    EXPECT_TRUE(isReplayFileName("a" + std::string(k_replay_file_suffix)));
}

TEST(IsReplayFileNameTest, RefusesTheReplaySuffixAlone) {
    EXPECT_FALSE(isReplayFileName(k_replay_file_suffix));
}

TEST(IsReplayFileNameTest, RefusesOtherSuffixes) {
    for (char const* name : {"a.ubreplay", "a.replay", "a.ubd", "a.replay.ubdx"}) {
        EXPECT_FALSE(isReplayFileName(name)) << name;
    }
}

TEST(IsReplayFileNameTest, RefusesAValidNameWithAPathPart) {
    replay::Header const header{replay::Role::k_client, replay::Fidelity::k_low, "cave",
                                1'700'000'000};
    std::string const valid = replay::replayFileName(header, false);
    ASSERT_TRUE(isReplayFileName(valid));
    for (std::string const& name :
         {"dir/" + valid, "dir\\" + valid, "../" + valid, "a.." + valid}) {
        EXPECT_FALSE(isReplayFileName(name)) << name;
    }
}

TEST(IsReplayFileNameTest, RejectsEmptyWrongSuffixAndPathParts) {
    for (char const* name : {"", ".replay.ubd", "x.txt", "../a.replay.ubd", "a/b.replay.ubd",
                             "a\\b.replay.ubd", "a..b.replay.ubd"}) {
        EXPECT_FALSE(isReplayFileName(name)) << name;
    }
}

constexpr std::int64_t k_replay_ms = 1'000'000;
constexpr std::int64_t k_replay_origin_ns = 1'000 * k_replay_ms;  // like a ring file: not 0
constexpr std::int64_t k_replay_step_ns = 100 * k_replay_ms;
constexpr std::int64_t k_replay_worlds = 12;

// World n: two agents moving along x inside flatFloor's 16 m x 16 m.
WorldState replayWorld(std::int64_t n, double shift_mm = 0.0) {
    WorldState w;
    w.tick = tickFromNanos(n * 10 * k_replay_ms);
    w.agents = {makeAgent(shift_mm - 6000.0 + (static_cast<double>(n) * 1013.0), 0.0, 4242),
                makeAgent(5000.0 - (static_cast<double>(n) * 737.0), 0.0, 4343)};
    return w;
}

// A replay file: `header`, then k_replay_worlds world keys (or one message and no world). A
// `viewer` adds a k_viewer record naming it after each world key; `shift_mm` moves agent 4242.
std::vector<std::byte> replayFileBytes(replay::Header const& header, bool with_worlds,
                                       std::optional<std::uint64_t> viewer = std::nullopt,
                                       double shift_mm = 0.0) {
    std::vector<std::byte> out = replay::encodeHeader(header);
    auto const append = [&](replay::Record const& r) {
        std::vector<std::byte> const bytes = replay::encodeRecord(r);
        out.insert(out.end(), bytes.begin(), bytes.end());
    };
    if (!with_worlds) {
        append(replay::Record{
            replay::RecordKind::k_message, NanosecondI64{k_replay_origin_ns * ns}, {}});
        return out;
    }
    for (std::int64_t n = 0; n < k_replay_worlds; ++n) {
        NanosecondI64 const at{(k_replay_origin_ns + (n * k_replay_step_ns)) * ns};
        append(replay::Record{replay::RecordKind::k_world_key, at,
                              serializeWorldState(replayWorld(n, shift_mm))});
        if (viewer.has_value()) {
            std::vector<std::byte> id(8);
            for (std::size_t i = 0; i < 8; ++i) {
                id[i] = static_cast<std::byte>((*viewer >> (8 * i)) & 0xFFu);
            }
            append(replay::Record{replay::RecordKind::k_viewer, at, id});
        }
    }
    return out;
}

void writeBytes(std::string const& path, std::vector<std::byte> const& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<char const*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
}

// Writes a replay of map `stem` started at `started` into `dir`, named as the recorder names it.
std::string writeReplay(std::string const& dir, std::string const& stem, std::int64_t started,
                        bool with_worlds = true) {
    replay::Header const header{replay::Role::k_server, replay::Fidelity::k_low, stem, started};
    std::string const name = replay::replayFileName(header, false);
    writeBytes(dir + "/" + name, replayFileBytes(header, with_worlds));
    return name;
}

struct ReplayDirs {
    std::string config;
    std::string replays;
    std::string maps;
};

// Fresh config/replays/maps dirs under TEST_TMPDIR; the maps dir holds "floor.map.ubd".
ReplayDirs replayDirs(std::string const& name) {
    ReplayDirs dirs{tempConfigDir((name + "_config").c_str()),
                    tempConfigDir((name + "_replays").c_str()),
                    tempConfigDir((name + "_maps").c_str())};
    std::filesystem::create_directories(dirs.replays);
    std::filesystem::create_directories(dirs.maps);
    saveMap(flatFloor(), dirs.maps + "/floor.map.ubd");
    return dirs;
}

// withPanel over explicit replays and maps dirs, recording every start action in `launched`.
void withReplayPanel(ReplayDirs const& dirs, std::vector<StartAction>* launched,
                     std::function<void(std::uint16_t port)> const& body) {
    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    std::thread serve_thread([&] {
        server->servePanel(
            dirs.config,
            [&](StartAction const& action) {
                if (launched != nullptr) launched->push_back(action);
                return "launched (test)";
            },
            dirs.replays, dirs.maps);
    });
    body(port);
    auto const quit = httpRequest(port, "POST", "/start", "quit");
    ASSERT_TRUE(quit.has_value());
    serve_thread.join();
}

// The body of an HTTP response (after the blank line), empty when there is none.
std::string responseBody(std::optional<std::string> const& response) {
    if (!response.has_value()) return {};
    std::size_t const split = response->find("\r\n\r\n");
    return split == std::string::npos ? std::string{} : response->substr(split + 4);
}

TEST(ReplayRoutesTest, AnEmptyReplaysDirListsNothing) {
    ReplayDirs const dirs = replayDirs("replay_routes_empty");
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        auto const listing = httpRequest(port, "GET", "/replays");
        ASSERT_TRUE(listing.has_value());
        EXPECT_NE(listing->find("200 OK"), std::string::npos);
        EXPECT_NE(listing->find("application/json"), std::string::npos);
        EXPECT_NE(listing->find(R"("ok":true)"), std::string::npos) << *listing;
        EXPECT_NE(listing->find(R"("replays":[])"), std::string::npos) << *listing;
    });
}

TEST(ReplayRoutesTest, AMissingReplaysDirListsNothing) {
    ReplayDirs dirs = replayDirs("replay_routes_missing_dir");
    dirs.replays += "/does_not_exist";
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const listing = responseBody(httpRequest(port, "GET", "/replays"));
        EXPECT_NE(listing.find(R"("replays":[])"), std::string::npos) << listing;
    });
}

TEST(ReplayRoutesTest, OneFileIsListedWithItsHeaderAndSize) {
    ReplayDirs const dirs = replayDirs("replay_routes_one");
    std::string const name = writeReplay(dirs.replays, "floor", 1'700'000'000);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const listing = responseBody(httpRequest(port, "GET", "/replays"));
        EXPECT_NE(listing.find("\"" + name + "\""), std::string::npos) << listing;
        EXPECT_NE(listing.find(R"("map":"floor")"), std::string::npos) << listing;
        EXPECT_NE(listing.find(R"("role":"server")"), std::string::npos) << listing;
        EXPECT_NE(listing.find(R"("fidelity":"low")"), std::string::npos) << listing;
        EXPECT_NE(listing.find(R"("started_unix_s":1700000000)"), std::string::npos) << listing;
        EXPECT_NE(listing.find(R"("truncated":false)"), std::string::npos) << listing;
        std::uintmax_t const size = std::filesystem::file_size(dirs.replays + "/" + name);
        EXPECT_NE(listing.find("\"bytes\":" + std::to_string(size)), std::string::npos) << listing;
        EXPECT_EQ(listing.find(R"("ok":false)"), std::string::npos) << listing;
    });
}

TEST(ReplayRoutesTest, FilesAreNewestFirstThenBadOnesAndOtherFilesAreIgnored) {
    ReplayDirs const dirs = replayDirs("replay_routes_three");
    std::string const oldest = writeReplay(dirs.replays, "floor", 1'600'000'000);
    std::string const newest = writeReplay(dirs.replays, "floor", 1'800'000'000);
    std::string const middle = writeReplay(dirs.replays, "floor", 1'700'000'000);
    // "0" sorts before every dated name, so a purely name-ordered listing would put it first.
    std::string const corrupt = "0corrupt.replay.ubd";
    writeBytes(dirs.replays + "/" + corrupt, std::vector<std::byte>(40, std::byte{0x5A}));
    writeBytes(dirs.replays + "/notes.txt", std::vector<std::byte>(4, std::byte{0x41}));
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const listing = responseBody(httpRequest(port, "GET", "/replays"));
        std::size_t const at_newest = listing.find("\"" + newest + "\"");
        std::size_t const at_middle = listing.find("\"" + middle + "\"");
        std::size_t const at_oldest = listing.find("\"" + oldest + "\"");
        std::size_t const at_corrupt = listing.find("\"" + corrupt + "\"");
        ASSERT_NE(at_newest, std::string::npos) << listing;
        ASSERT_NE(at_middle, std::string::npos) << listing;
        ASSERT_NE(at_oldest, std::string::npos) << listing;
        ASSERT_NE(at_corrupt, std::string::npos) << listing;
        EXPECT_LT(at_newest, at_middle) << listing;
        EXPECT_LT(at_middle, at_oldest) << listing;
        EXPECT_LT(at_oldest, at_corrupt) << listing;
        // The corrupt entry is marked bad and carries a reason.
        EXPECT_NE(listing.find(R"("ok":false)", at_corrupt), std::string::npos) << listing;
        EXPECT_NE(listing.find(R"("error":")", at_corrupt), std::string::npos) << listing;
        EXPECT_EQ(listing.find("notes.txt"), std::string::npos) << listing;
    });
}

TEST(ReplayRoutesTest, TerrainOfAnExistingMapIsOk) {
    ReplayDirs const dirs = replayDirs("replay_routes_terrain");
    std::string const name = writeReplay(dirs.replays, "floor", 1'700'000'000);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        auto const terrain = httpRequest(port, "POST", "/replay_terrain", name);
        ASSERT_TRUE(terrain.has_value());
        EXPECT_NE(terrain->find("200 OK"), std::string::npos);
        EXPECT_NE(terrain->find("application/json"), std::string::npos);
        EXPECT_NE(responseBody(terrain).find(R"({"ok":true)"), std::string::npos) << *terrain;
    });
}

TEST(ReplayRoutesTest, TerrainOfAMissingMapSaysNotFound) {
    ReplayDirs const dirs = replayDirs("replay_routes_terrain_missing");
    std::string const name = writeReplay(dirs.replays, "nomap", 1'700'000'000);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const terrain =
            responseBody(httpRequest(port, "POST", "/replay_terrain", name));
        EXPECT_NE(terrain.find(R"({"ok":false,"error":"map 'nomap' not found"})"),
                  std::string::npos)
            << terrain;
    });
}

// Every agent of buildOverviewFrame(reader.worldAt(start + ms), map, viewerAt) must show up in
// `overview` as one agent object with exactly its id, position, heading, team and suit.
void expectOverviewAgentsAt(std::string const& overview, std::string const& replay_path,
                            std::string const& map_path, std::int64_t ms) {
    std::ifstream in(replay_path, std::ios::binary);
    std::vector<char> const raw((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(raw.size());
    std::memcpy(bytes.data(), raw.data(), raw.size());
    replay::ReplayReader reader(replay::decodeReplay(bytes));
    NanosecondI64 const t = reader.start() + NanosecondI64{ms * k_replay_ms * ns};
    OverviewFrame const frame =
        buildOverviewFrame(reader.worldAt(t), loadMap(map_path), reader.viewerAt(t));
    ASSERT_EQ(frame.agents.size(), 2u);
    for (OverviewAgent const& agent : frame.agents) {
        std::string const expected =
            "{\"id\":" + std::to_string(agent.agent_id) + ",\"x\":" + std::to_string(agent.x_mm) +
            ",\"y\":" + std::to_string(agent.y_mm) +
            ",\"hx\":" + std::to_string(agent.heading_milli_x) +
            ",\"hy\":" + std::to_string(agent.heading_milli_y) +
            ",\"team\":" + std::to_string(static_cast<int>(agent.team_id)) +
            ",\"suit\":" + std::to_string(static_cast<int>(agent.suit)) + ",\"color\":\"#";
        EXPECT_NE(overview.find(expected), std::string::npos)
            << ms << ": " << expected << " in " << overview;
    }
}

TEST(ReplayRoutesTest, OverviewAtStartMidAndPastTheEndIsClampedAndMatchesTheReader) {
    ReplayDirs const dirs = replayDirs("replay_routes_overview");
    std::string const name = writeReplay(dirs.replays, "floor", 1'700'000'000);
    std::string const path = dirs.replays + "/" + name;
    std::string const map_path = dirs.maps + "/floor.map.ubd";
    std::int64_t const duration_ms = (k_replay_worlds - 1) * k_replay_step_ns / k_replay_ms;
    std::string const duration = "\"duration_ms\":" + std::to_string(duration_ms);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const at_start =
            responseBody(httpRequest(port, "POST", "/replay_overview", name + " 0"));
        EXPECT_NE(at_start.find(R"("ok":true)"), std::string::npos) << at_start;
        EXPECT_NE(at_start.find(R"("position_ms":0)"), std::string::npos) << at_start;
        EXPECT_NE(at_start.find(duration), std::string::npos) << at_start;
        expectOverviewAgentsAt(at_start, path, map_path, 0);

        std::int64_t const mid = (duration_ms / 2) + 7;  // between two recorded worlds
        std::string const at_mid = responseBody(
            httpRequest(port, "POST", "/replay_overview", name + " " + std::to_string(mid)));
        EXPECT_NE(at_mid.find("\"position_ms\":" + std::to_string(mid)), std::string::npos)
            << at_mid;
        expectOverviewAgentsAt(at_mid, path, map_path, mid);

        std::string const past = responseBody(httpRequest(
            port, "POST", "/replay_overview", name + " " + std::to_string(duration_ms * 10)));
        EXPECT_NE(past.find("\"position_ms\":" + std::to_string(duration_ms)), std::string::npos)
            << past;
        EXPECT_NE(past.find(duration), std::string::npos) << past;
        expectOverviewAgentsAt(past, path, map_path, duration_ms);
    });
}

TEST(ReplayRoutesTest, TheListedDurationIsThePreviewsSpanNotTheRecordSpan) {
    ReplayDirs const dirs = replayDirs("replay_routes_duration");
    replay::Header const header{replay::Role::k_client, replay::Fidelity::k_low, "floor",
                                1'700'000'000};
    std::string const name = replay::replayFileName(header, false);
    std::vector<std::byte> bytes = replay::encodeHeader(header);
    auto const append = [&](replay::Record const& r) {
        std::vector<std::byte> const one = replay::encodeRecord(r);
        bytes.insert(bytes.end(), one.begin(), one.end());
    };
    append(replay::Record{replay::RecordKind::k_message, NanosecondI64{0 * ns}, {}});
    std::vector<std::byte> const worlds = replayFileBytes(header, true);
    std::size_t const header_size = replay::encodeHeader(header).size();
    bytes.insert(bytes.end(), worlds.begin() + static_cast<std::ptrdiff_t>(header_size),
                 worlds.end());
    std::int64_t const after_last_world =
        k_replay_origin_ns + (k_replay_worlds + 5) * k_replay_step_ns;
    append(replay::Record{replay::RecordKind::k_message, NanosecondI64{after_last_world * ns}, {}});
    writeBytes(dirs.replays + "/" + name, bytes);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const listing = responseBody(httpRequest(port, "GET", "/replays"));
        std::string const key = "\"duration_s\":";
        std::size_t const at = listing.find(key);
        ASSERT_NE(at, std::string::npos) << listing;
        double const listed_s = std::strtod(listing.c_str() + at + key.size(), nullptr);

        std::string const preview = responseBody(httpRequest(
            port, "POST", "/replay_overview", name + " " + std::to_string(k_replay_ms)));
        std::string const ms_key = "\"duration_ms\":";
        std::size_t const ms_at = preview.find(ms_key);
        ASSERT_NE(ms_at, std::string::npos) << preview;
        double const preview_s =
            std::strtod(preview.c_str() + ms_at + ms_key.size(), nullptr) / 1e3;
        EXPECT_NEAR(listed_s, preview_s, 1e-3);
    });
}

TEST(ReplayRoutesTest, OverviewWithAMissingOrNonNumericPositionIsABadPosition) {
    ReplayDirs const dirs = replayDirs("replay_routes_bad_position");
    std::string const name = writeReplay(dirs.replays, "floor", 1'700'000'000);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        for (std::string const& body : {name, name + " soon"}) {
            std::string const overview =
                responseBody(httpRequest(port, "POST", "/replay_overview", body));
            EXPECT_NE(overview.find(R"({"ok":false,"error":"bad position"})"), std::string::npos)
                << body << ": " << overview;
        }
    });
}

TEST(ReplayRoutesTest, OverviewOfAFileWithoutWorldsOrWithoutItsMapFailsAsJson) {
    ReplayDirs const dirs = replayDirs("replay_routes_overview_fail");
    std::string const no_world = writeReplay(dirs.replays, "floor", 1'700'000'000, false);
    std::string const no_map = writeReplay(dirs.replays, "nomap", 1'600'000'000);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const empty =
            responseBody(httpRequest(port, "POST", "/replay_overview", no_world + " 0"));
        EXPECT_NE(empty.find(R"({"ok":false,"error":")"), std::string::npos) << empty;
        std::string const missing =
            responseBody(httpRequest(port, "POST", "/replay_overview", no_map + " 0"));
        EXPECT_NE(missing.find(R"({"ok":false,"error":"map 'nomap' not found"})"),
                  std::string::npos)
            << missing;
    });
}

TEST(ReplayRoutesTest, BadReplayNamesAreRejectedOnEveryRoute) {
    ReplayDirs const dirs = replayDirs("replay_routes_bad_names");
    (void)writeReplay(dirs.replays, "floor", 1'700'000'000);
    // A real replay one directory over: reachable only by a traversal.
    writeBytes(
        dirs.maps + "/elsewhere.replay.ubd",
        replayFileBytes({replay::Role::k_server, replay::Fidelity::k_low, "floor", 1}, true));
    // A valid name that is a directory, not a regular file.
    std::filesystem::create_directories(dirs.replays + "/dir.replay.ubd");
    std::string const traversal =
        "../" + std::filesystem::path(dirs.maps).filename().string() + "/elsewhere.replay.ubd";
    std::vector<StartAction> launched;
    withReplayPanel(dirs, &launched, [&](std::uint16_t port) {
        for (std::string const& name :
             {std::string("x.txt"), traversal, std::string("absent.replay.ubd"),
              std::string("dir.replay.ubd"), std::string(".replay.ubd")}) {
            std::string const terrain =
                responseBody(httpRequest(port, "POST", "/replay_terrain", name));
            EXPECT_NE(terrain.find(R"({"ok":false,"error":"bad replay name"})"), std::string::npos)
                << name << ": " << terrain;
            std::string const overview =
                responseBody(httpRequest(port, "POST", "/replay_overview", name + " 0"));
            EXPECT_NE(overview.find(R"({"ok":false,"error":"bad replay name"})"), std::string::npos)
                << name << ": " << overview;
            auto const start = httpRequest(port, "POST", "/start", "replay " + name);
            ASSERT_TRUE(start.has_value());
            EXPECT_NE(start->find("400"), std::string::npos) << name << ": " << *start;
            EXPECT_NE(start->find("bad replay name"), std::string::npos) << name << ": " << *start;
        }
    });
    EXPECT_TRUE(launched.empty());
}

TEST(ReplayRoutesTest, StartReplayHandsAReplayActionWithThatFileToTheLauncher) {
    ReplayDirs const dirs = replayDirs("replay_routes_start");
    std::string const name = writeReplay(dirs.replays, "floor", 1'700'000'000);
    std::vector<StartAction> launched;
    withReplayPanel(dirs, &launched, [&](std::uint16_t port) {
        auto const started = httpRequest(port, "POST", "/start", "replay  " + name + " ");
        ASSERT_TRUE(started.has_value());
        EXPECT_NE(started->find("launched (test)"), std::string::npos) << *started;
    });
    ASSERT_EQ(launched.size(), 1u);
    EXPECT_EQ(launched[0].mode, StartAction::Mode::k_replay);
    EXPECT_EQ(launched[0].replay_file, name);
}

// Writes a replay with an explicit header (and optional viewer) into `dir`.
std::string writeReplayAs(std::string const& dir, replay::Header const& header,
                          std::optional<std::uint64_t> viewer = std::nullopt) {
    std::string const name = replay::replayFileName(header, false);
    writeBytes(dir + "/" + name, replayFileBytes(header, true, viewer));
    return name;
}

TEST(ReplayRoutesTest, ClientAndHighFidelityFilesAreListedWithTheirRoleAndFidelity) {
    ReplayDirs const dirs = replayDirs("replay_routes_roles");
    std::string const client = writeReplayAs(
        dirs.replays, {replay::Role::k_client, replay::Fidelity::k_low, "floor", 1'700'000'000},
        4242);
    std::string const high = writeReplayAs(
        dirs.replays, {replay::Role::k_server, replay::Fidelity::k_high, "floor", 1'600'000'000});
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const listing = responseBody(httpRequest(port, "GET", "/replays"));
        std::size_t const at_client = listing.find("\"" + client + "\"");
        std::size_t const at_high = listing.find("\"" + high + "\"");
        ASSERT_NE(at_client, std::string::npos) << listing;
        ASSERT_NE(at_high, std::string::npos) << listing;
        ASSERT_LT(at_client, at_high) << listing;  // newer first
        std::string const client_entry = listing.substr(at_client, at_high - at_client);
        std::string const high_entry = listing.substr(at_high);
        EXPECT_NE(client_entry.find(R"("role":"client")"), std::string::npos) << listing;
        EXPECT_NE(client_entry.find(R"("fidelity":"low")"), std::string::npos) << listing;
        EXPECT_NE(high_entry.find(R"("role":"server")"), std::string::npos) << listing;
        EXPECT_NE(high_entry.find(R"("fidelity":"high")"), std::string::npos) << listing;
        EXPECT_EQ(listing.find(R"("ok":false)"), std::string::npos) << listing;
    });
}

TEST(ReplayRoutesTest, OverviewOfAClientFileWithAViewerAndOfAHighFidelityFileMatchesTheReader) {
    ReplayDirs const dirs = replayDirs("replay_routes_roles_overview");
    std::string const client = writeReplayAs(
        dirs.replays, {replay::Role::k_client, replay::Fidelity::k_low, "floor", 1'700'000'000},
        4242);
    std::string const plain = writeReplayAs(
        dirs.replays, {replay::Role::k_server, replay::Fidelity::k_low, "floor", 1'650'000'000});
    std::string const high = writeReplayAs(
        dirs.replays, {replay::Role::k_server, replay::Fidelity::k_high, "floor", 1'600'000'000});
    std::string const map_path = dirs.maps + "/floor.map.ubd";
    std::int64_t const mid = 333;
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const at = " " + std::to_string(mid);
        std::string const at_client =
            responseBody(httpRequest(port, "POST", "/replay_overview", client + at));
        std::string const at_plain =
            responseBody(httpRequest(port, "POST", "/replay_overview", plain + at));
        std::string const at_high =
            responseBody(httpRequest(port, "POST", "/replay_overview", high + at));
        for (std::string const* overview : {&at_client, &at_plain, &at_high}) {
            EXPECT_NE(overview->find(R"("ok":true)"), std::string::npos) << *overview;
            EXPECT_NE(overview->find("\"position_ms\":" + std::to_string(mid)), std::string::npos)
                << *overview;
        }
        expectOverviewAgentsAt(at_client, dirs.replays + "/" + client, map_path, mid);
        expectOverviewAgentsAt(at_high, dirs.replays + "/" + high, map_path, mid);
        // A viewer does not move anyone: the client file previews the same agents as the plain one.
        expectOverviewAgentsAt(at_client, dirs.replays + "/" + plain, map_path, mid);
    });
}

TEST(ReplayRoutesTest, AnUnchangedFileIsNotRescannedButOneWithANewModificationTimeIs) {
    ReplayDirs const dirs = replayDirs("replay_routes_cache");
    std::string const name = writeReplay(dirs.replays, "floor", 1'700'000'000);
    std::string const path = dirs.replays + "/" + name;
    auto const mtime = std::filesystem::last_write_time(path);
    // Same size, another start time: the header a rescan would read.
    std::vector<std::byte> const other = replayFileBytes(
        {replay::Role::k_server, replay::Fidelity::k_low, "floor", 1'700'000'555}, true);
    ASSERT_EQ(other.size(), std::filesystem::file_size(path));
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const first = responseBody(httpRequest(port, "GET", "/replays"));
        ASSERT_NE(first.find(R"("started_unix_s":1700000000)"), std::string::npos) << first;

        writeBytes(path, other);
        std::filesystem::last_write_time(path, mtime);
        std::string const cached = responseBody(httpRequest(port, "GET", "/replays"));
        EXPECT_NE(cached.find(R"("started_unix_s":1700000000)"), std::string::npos) << cached;

        std::filesystem::last_write_time(path, mtime + std::chrono::seconds(5));
        std::string const rescanned = responseBody(httpRequest(port, "GET", "/replays"));
        EXPECT_NE(rescanned.find(R"("started_unix_s":1700000555)"), std::string::npos) << rescanned;
    });
}

TEST(ReplayRoutesTest, ThePreviewedFileStaysOpenUntilItsModificationTimeChanges) {
    ReplayDirs const dirs = replayDirs("replay_routes_preview_cache");
    replay::Header const header{replay::Role::k_server, replay::Fidelity::k_low, "floor",
                                1'700'000'000};
    std::string const name = writeReplayAs(dirs.replays, header);
    std::string const path = dirs.replays + "/" + name;
    std::string const map_path = dirs.maps + "/floor.map.ubd";
    auto const mtime = std::filesystem::last_write_time(path);
    std::vector<std::byte> const shifted = replayFileBytes(header, true, std::nullopt, 500.0);
    ASSERT_EQ(shifted.size(), std::filesystem::file_size(path));
    // Copies outside the replays dir to rebuild the expected frames from.
    std::string const original_copy = dirs.maps + "/original.replay.ubd";
    std::filesystem::copy_file(path, original_copy);
    std::string const shifted_copy = dirs.maps + "/shifted.replay.ubd";
    writeBytes(shifted_copy, shifted);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string const first =
            responseBody(httpRequest(port, "POST", "/replay_overview", name + " 0"));
        expectOverviewAgentsAt(first, original_copy, map_path, 0);

        writeBytes(path, shifted);
        std::filesystem::last_write_time(path, mtime);
        std::string const kept =
            responseBody(httpRequest(port, "POST", "/replay_overview", name + " 0"));
        EXPECT_EQ(kept, first);

        std::filesystem::last_write_time(path, mtime + std::chrono::seconds(5));
        std::string const reopened =
            responseBody(httpRequest(port, "POST", "/replay_overview", name + " 0"));
        EXPECT_NE(reopened, first);
        expectOverviewAgentsAt(reopened, shifted_copy, map_path, 0);
    });
}

// -- The routes tab's routes ---------------------------------------

// A 240 m flat floor with team 1's stand at (-40 m, 0, 0), team 2's at (+40 m, 0, 0) and a 1 m
// spawn circle per team 10 m short of the enemy stand (team 1's at +30 m); region index built.
GameMap twoStandFloor() {
    GameMap map = flatGroundMap(60);
    map.objectives.push_back({.kind = ObjectiveKind::k_flag_stand, .team_id = 1, .x_mm = -40000.0});
    map.objectives.push_back({.kind = ObjectiveKind::k_flag_stand, .team_id = 2, .x_mm = 40000.0});
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SpawnZone zone;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = team == 1 ? 30000.0 : -30000.0;
        zone.footprint.radius_mm = 1000.0;
        zone.team_id = team;
        map.spawn_zones.push_back(zone);
    }
    map.flag_modes.two_flag = true;
    buildRegionIndex(&map);
    return map;
}

// A team-1 route on `map` spawning at (x, 0), no waypoints.
route::Route viewRoute(std::string const& map, std::int64_t spawn_x_mm) {
    route::Route r;
    r.map_name = map;
    r.team = 1;
    r.spawn_x_mm = spawn_x_mm;
    r.policies = {route::LegPolicy{}, route::LegPolicy{}};
    return r;
}

struct RouteDirs {
    ReplayDirs base;
    std::string routes;
};

// replayDirs plus a routes dir; the maps dir also holds "flat2.map.ubd" (twoStandFloor).
RouteDirs routeDirs(std::string const& name) {
    RouteDirs dirs{replayDirs(name), tempConfigDir((name + "_routes").c_str())};
    std::filesystem::create_directories(dirs.routes);
    saveMap(twoStandFloor(), dirs.base.maps + "/flat2.map.ubd");
    saveMap(flatFloor(), dirs.base.maps + "/bare.map.ubd");
    return dirs;
}

void writeRouteFile(RouteDirs const& dirs, std::string const& file, route::Route const& r) {
    std::ofstream out(dirs.routes + "/" + file, std::ios::binary);
    out << route::routeToJson(r, route::RouteStands{{-4000, 0, 0}, {4000, 0, 0}}, std::nullopt);
}

// withReplayPanel with servePanel's routes_dir set.
void withRoutePanel(RouteDirs const& dirs, std::function<void(std::uint16_t port)> const& body) {
    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    std::thread serve_thread([&] {
        server->servePanel(
            dirs.base.config, [](StartAction const&) { return "launched (test)"; },
            dirs.base.replays, dirs.base.maps, {}, dirs.routes);
    });
    body(port);
    auto const quit = httpRequest(port, "POST", "/start", "quit");
    ASSERT_TRUE(quit.has_value());
    serve_thread.join();
}

TEST(RouteRoutesTest, GetRoutesListsTheRoutesDir) {
    RouteDirs const dirs = routeDirs("route_routes_listing");
    writeRouteFile(dirs, "r.json", viewRoute("flat2", 30000));
    withRoutePanel(dirs, [&](std::uint16_t port) {
        auto const listing = httpRequest(port, "GET", "/routes");
        ASSERT_TRUE(listing.has_value());
        EXPECT_TRUE(hasStatus(*listing, "200")) << *listing;
        EXPECT_NE(listing->find("application/json"), std::string::npos);
        std::string const body = responseBody(listing);
        EXPECT_NE(body.find(R"("ok":true)"), std::string::npos) << body;
        EXPECT_NE(body.find(R"("file":"r.json")"), std::string::npos) << body;
        EXPECT_NE(body.find(R"("map":"flat2")"), std::string::npos) << body;
    });
}

TEST(RouteRoutesTest, RouteMapOfAnExistingMapCarriesTerrainStandsAndTeamColours) {
    RouteDirs const dirs = routeDirs("route_routes_map");
    withRoutePanel(dirs, [&](std::uint16_t port) {
        auto const map = httpRequest(port, "POST", "/route_map", " flat2\n");
        ASSERT_TRUE(map.has_value());
        EXPECT_TRUE(hasStatus(*map, "200")) << *map;
        std::string const body = responseBody(map);
        EXPECT_NE(body.find(R"({"ok":true)"), std::string::npos) << body;
        std::string const stands = serve::routeStandsJson(twoStandFloor());
        EXPECT_NE(body.find("\"stands\":" + stands), std::string::npos) << body;
        std::size_t const colors = body.find(R"("team_colors":[")");
        ASSERT_NE(colors, std::string::npos) << body;
        std::string const list = body.substr(colors, body.find(']', colors) - colors);
        EXPECT_EQ(countOf(list, "\"#"), 2u) << list;
    });
}

TEST(RouteRoutesTest, RouteMapOfABadStemOrAMissingMapSaysNotFound) {
    RouteDirs const dirs = routeDirs("route_routes_map_bad");
    withRoutePanel(dirs, [&](std::uint16_t port) {
        std::string const missing = responseBody(httpRequest(port, "POST", "/route_map", "nomap"));
        EXPECT_EQ(missing, R"({"ok":false,"error":"map 'nomap' not found"})");
        for (char const* stem : {"../flat2", "a/flat2", "a\\flat2", ""}) {
            std::string const body = responseBody(httpRequest(port, "POST", "/route_map", stem));
            EXPECT_NE(body.find(R"("ok":false)"), std::string::npos) << stem << ": " << body;
            EXPECT_NE(body.find("not found"), std::string::npos) << stem << ": " << body;
        }
    });
}

TEST(RouteRoutesTest, RouteRolloutOfALegalRouteIsTheViewRunAsJson) {
    RouteDirs const dirs = routeDirs("route_routes_rollout");
    route::Route const r = viewRoute("flat2", 30000);
    writeRouteFile(dirs, "ok.json", r);
    withRoutePanel(dirs, [&](std::uint16_t port) {
        auto const rollout = httpRequest(port, "POST", "/route_rollout", " ok.json\n");
        ASSERT_TRUE(rollout.has_value());
        EXPECT_TRUE(hasStatus(*rollout, "200")) << rollout->substr(0, 200);
        GameMap const map = loadMap(dirs.base.maps + "/flat2.map.ubd");
        std::string const body = responseBody(rollout);
        EXPECT_EQ(body, serve::routeRolloutJson("ok.json", serve::runRouteForView(map, r)));
        // The route spawns 10 m short of the enemy stand on open ground: it captures.
        EXPECT_NE(body.find(R"("end":"captured")"), std::string::npos) << body.substr(0, 200);
        std::size_t const grab = body.find(R"("grab_ms":)");
        std::size_t const capture = body.find(R"("capture_ms":)");
        ASSERT_NE(grab, std::string::npos);
        ASSERT_NE(capture, std::string::npos);
        long long const grab_ms = std::stoll(body.substr(grab + 10));
        long long const capture_ms = std::stoll(body.substr(capture + 13));
        EXPECT_GE(grab_ms, 0);
        EXPECT_LT(grab_ms, capture_ms);
    });
}

TEST(RouteRoutesTest, RouteRolloutRefusesABadOrMissingName) {
    RouteDirs const dirs = routeDirs("route_routes_rollout_name");
    writeRouteFile(dirs, "ok.json", viewRoute("flat2", 30000));
    withRoutePanel(dirs, [&](std::uint16_t port) {
        for (char const* name : {"../ok.json", "ok.txt", "missing.json", ""}) {
            EXPECT_EQ(responseBody(httpRequest(port, "POST", "/route_rollout", name)),
                      R"({"ok":false,"error":"bad route name"})")
                << name;
        }
    });
}

TEST(RouteRoutesTest, RouteRolloutOfABrokenFileGivesTheParseError) {
    RouteDirs const dirs = routeDirs("route_routes_rollout_broken");
    std::string const broken = "{ not json";
    {
        std::ofstream out(dirs.routes + "/broken.json", std::ios::binary);
        out << broken;
    }
    std::string const error = route::parseRouteJson(broken).error;
    ASSERT_FALSE(error.empty());
    ASSERT_EQ(error.find_first_of("\"\\"), std::string::npos) << "needs JSON escaping: " << error;
    withRoutePanel(dirs, [&](std::uint16_t port) {
        std::string const body =
            responseBody(httpRequest(port, "POST", "/route_rollout", "broken.json"));
        EXPECT_EQ(body, R"({"ok":false,"error":")" + error + "\"}");
    });
}

TEST(RouteRoutesTest, RouteRolloutOnAMapWithoutStandsSaysSo) {
    RouteDirs const dirs = routeDirs("route_routes_rollout_nostands");
    // No spawn zones, so any in-bounds spawn passes; no stands, so the last check refuses.
    writeRouteFile(dirs, "bare.json", viewRoute("bare", 0));
    withRoutePanel(dirs, [&](std::uint16_t port) {
        EXPECT_EQ(responseBody(httpRequest(port, "POST", "/route_rollout", "bare.json")),
                  R"({"ok":false,"error":"map has no two stands for team 1"})");
    });
}

TEST(RouteRoutesTest, RouteRolloutOfAMissingMapSaysNotFound) {
    RouteDirs const dirs = routeDirs("route_routes_rollout_nomap");
    writeRouteFile(dirs, "nomap.json", viewRoute("nomap", 30000));
    withRoutePanel(dirs, [&](std::uint16_t port) {
        EXPECT_EQ(responseBody(httpRequest(port, "POST", "/route_rollout", "nomap.json")),
                  R"({"ok":false,"error":"map 'nomap' not found"})");
    });
}

TEST(RouteRoutesTest, RouteRolloutOfASpawnOutsideEveryZoneIsRefused) {
    RouteDirs const dirs = routeDirs("route_routes_rollout_spawn");
    writeRouteFile(dirs, "outside.json", viewRoute("flat2", 0));
    withRoutePanel(dirs, [&](std::uint16_t port) {
        EXPECT_EQ(responseBody(httpRequest(port, "POST", "/route_rollout", "outside.json")),
                  R"({"ok":false,"error":"route spawn is not a legal spawn point"})");
    });
}

TEST(ConfigServerTest, PageHasTheRoutesSubTabAfterRecordingAndItsPage) {
    std::string const config_dir = tempConfigDir("config_server_test_routes_tab");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::size_t const recording = page->find("data-page=\"recording\"");
        std::size_t const routes = page->find("data-page=\"routes\"");
        ASSERT_NE(recording, std::string::npos);
        ASSERT_NE(routes, std::string::npos);
        EXPECT_GT(routes, recording);
        EXPECT_NE(page->find("id=\"page-routes\""), std::string::npos);
        std::size_t const sections = page->find("sectionPages");
        ASSERT_NE(sections, std::string::npos);
        std::size_t const record = page->find("record:", sections);
        ASSERT_NE(record, std::string::npos);
        std::string const list = page->substr(record, page->find(']', record) - record);
        EXPECT_NE(list.find("'routes'"), std::string::npos) << list;
    });
}

// -- The default guard ---------------------------------------------

std::map<std::string, std::string> snapshotConfigFiles(std::string const& dir) {
    std::map<std::string, std::string> files;
    for (auto const& entry : std::filesystem::directory_iterator(dir)) {
        std::ifstream in(entry.path(), std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        files[entry.path().filename().string()] = text.str();
    }
    return files;
}

// A first-run config directory: the nine default.<domain>.cfg files seeded by ensureConfigDir.
std::string seededConfigDir(char const* name) {
    std::string const dir = tempConfigDir(name);
    (void)ensureConfigDir(dir);
    return dir;
}

TEST(ConfigServerDefaultGuardTest, GetConfigsActiveAnswersTheSelectionForEveryDomain) {
    std::string const config_dir = seededConfigDir("config_server_test_active_get");
    ASSERT_TRUE(writeActiveSelectionForName(config_dir, "foo"));
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const active = httpRequest(port, "GET", "/configs/active");
        ASSERT_TRUE(active.has_value());
        EXPECT_NE(active->find("200 OK"), std::string::npos);
        for (ConfigSection const domain : allConfigSections()) {
            std::string const entry = "\"" + std::string(configSectionName(domain)) + "\":\"foo\"";
            EXPECT_NE(active->find(entry), std::string::npos) << entry << "\n" << *active;
        }
    });
}

TEST(ConfigServerDefaultGuardTest, GetConfigsActiveReadsDefaultWithoutAnActiveFile) {
    std::string const config_dir = seededConfigDir("config_server_test_active_get_missing");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const active = httpRequest(port, "GET", "/configs/active");
        ASSERT_TRUE(active.has_value());
        for (ConfigSection const domain : allConfigSections()) {
            std::string const entry =
                "\"" + std::string(configSectionName(domain)) + "\":\"default\"";
            EXPECT_NE(active->find(entry), std::string::npos) << entry << "\n" << *active;
        }
    });
}

TEST(ConfigServerDefaultGuardTest, PostNamedDefaultIs403AndWritesNothing) {
    std::string const config_dir = seededConfigDir("config_server_test_default_403");
    auto const before = snapshotConfigFiles(config_dir);
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const rejected = httpRequest(port, "POST", "/configs/hud/default",
                                          "hud_element_4 = type=fps anchor=top-left offset=8,28\n");
        ASSERT_TRUE(rejected.has_value());
        EXPECT_NE(rejected->find("403"), std::string::npos) << *rejected;
        EXPECT_NE(rejected->find("default is read-only; save under another name"),
                  std::string::npos)
            << *rejected;
    });
    EXPECT_EQ(snapshotConfigFiles(config_dir), before);
}

TEST(ConfigServerDefaultGuardTest, PostNamedTutorialLoadoutsIs403AndWritesNothing) {
    std::string const config_dir = seededConfigDir("config_server_test_tutorial_403");
    auto const before = snapshotConfigFiles(config_dir);
    std::string const name(k_tutorial_loadouts_name);
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const rejected = httpRequest(port, "POST", "/configs/loadouts/" + name,
                                          "loadout_1_name = Overwritten\n");
        ASSERT_TRUE(rejected.has_value());
        EXPECT_NE(rejected->find("403"), std::string::npos) << *rejected;
        EXPECT_NE(rejected->find(name + " is read-only; save under another name"),
                  std::string::npos)
            << *rejected;
    });
    EXPECT_EQ(snapshotConfigFiles(config_dir), before);
}

TEST(ConfigServerTest, RecordingDomainNamedConfigRoundTripsAndRejectsAGameKey) {
    std::string const config_dir = tempConfigDir("config_server_test_recording_roundtrip");
    GameConfig flipped;
    flipped.replay_ring = !flipped.replay_ring;
    std::string const body = serializeGameConfigDomain(ConfigSection::k_recording, flipped);
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const saved = httpRequest(port, "POST", "/configs/recording/x", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_NE(saved->find("200 OK"), std::string::npos) << *saved;
        auto const read_back = httpRequest(port, "GET", "/configs/recording/x");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_NE(read_back->find("200 OK"), std::string::npos);
        std::string const response_body = read_back->substr(read_back->find("\r\n\r\n") + 4);
        DomainParseResult const parsed =
            parseGameConfigDomain(ConfigSection::k_recording, response_body);
        ASSERT_TRUE(parsed.ok());
        EXPECT_FALSE(domainDiffers(ConfigSection::k_recording, parsed.config, flipped));

        auto const rejected =
            httpRequest(port, "POST", "/configs/recording/y", "kill_cam = false\n");
        ASSERT_TRUE(rejected.has_value());
        EXPECT_NE(rejected->find("400"), std::string::npos) << *rejected;
        EXPECT_NE(rejected->find("kill_cam"), std::string::npos) << *rejected;
    });
}

// -- First-start setup and player routes --------------------------------------------------------

// The HTTP status code of a response, 0 when there is none.
int statusOf(std::optional<std::string> const& response) {
    if (!response.has_value() || response->size() < 12) return 0;
    return std::stoi(response->substr(9, 3));
}

// A seeded config dir with no active.cfg: what a first start sees.
std::string firstStartDir(char const* name) {
    std::string const dir = seededConfigDir(name);
    std::filesystem::remove(dir + "/active.cfg");
    return dir;
}

std::string const k_player_body = "name=Alice\nsuit=#0aBcDe\neffect=#FF8000\n";
std::string const k_keys_all_yes_body = "jet_up=yes\njet_jump=yes\ndown_jet=yes\nski_down=yes\n";
std::string const k_keys_preselection_body = "jet_up=no\njet_jump=no\ndown_jet=yes\nski_down=no\n";

// Runs `body` against a panel over `config_dir` and returns every start action it handed over.
std::vector<StartAction> withRecordingPanel(std::string const& config_dir,
                                            std::function<void(std::uint16_t)> const& body) {
    std::vector<StartAction> launched;
    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        ADD_FAILURE() << "no loopback TCP here: " << e.what();
        return launched;
    }
    std::uint16_t const port = server->port();
    std::thread serve_thread([&] {
        server->servePanel(config_dir, [&](StartAction const& action) {
            launched.push_back(action);
            return "launched (test)";
        });
    });
    body(port);
    (void)httpRequest(port, "POST", "/start", "quit");
    serve_thread.join();
    return launched;
}

TEST(SetupRoutesTest, GetSetupAnswersNeededUntilAPlayerIsSelected) {
    std::string const config_dir = firstStartDir("config_server_test_setup_needed");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const needed = httpRequest(port, "GET", "/setup");
        EXPECT_EQ(statusOf(needed), 200);
        EXPECT_NE(responseBody(needed).find("\"needed\":true"), std::string::npos) << *needed;
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        auto const done = httpRequest(port, "GET", "/setup");
        EXPECT_NE(responseBody(done).find("\"needed\":false"), std::string::npos) << *done;
    });
}

TEST(SetupRoutesTest, GetPlayersOnADefaultOnlyDirIsEmptyWithNullActive) {
    std::string const config_dir = firstStartDir("config_server_test_players_empty");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const players = httpRequest(port, "GET", "/players");
        EXPECT_EQ(statusOf(players), 200);
        std::string const body = responseBody(players);
        EXPECT_NE(body.find("\"active\":null"), std::string::npos) << body;
        EXPECT_NE(body.find("\"players\":[]"), std::string::npos) << body;
    });
}

TEST(SetupRoutesTest, PostSetupPlayerCreatesAnActiveSetListedWithUpperCaseHex) {
    std::string const config_dir = firstStartDir("config_server_test_setup_player");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const created = httpRequest(port, "POST", "/setup/player",
                                         "effect=#ff8000\r\n\r\nsuit=#0aBcDe\r\nname=Alice\r\n");
        ASSERT_EQ(statusOf(created), 200) << *created;
        std::string body = responseBody(created);
        ASSERT_FALSE(body.empty());
        EXPECT_EQ(body.back(), '\n');
        std::string const slug = body.substr(0, body.size() - 1);
        EXPECT_TRUE(isValidConfigName(slug)) << slug;
        EXPECT_EQ(readActiveSelection(config_dir).at(ConfigSection::k_player), slug);

        std::string const players = responseBody(httpRequest(port, "GET", "/players"));
        EXPECT_NE(players.find("\"active\":\"" + slug + "\""), std::string::npos) << players;
        EXPECT_NE(players.find("\"config\":\"" + slug + "\""), std::string::npos) << players;
        EXPECT_NE(players.find("\"name\":\"Alice\""), std::string::npos) << players;
        EXPECT_NE(players.find("\"color\":\"#0ABCDE\""), std::string::npos) << players;
        EXPECT_NE(players.find("\"effect\":\"#FF8000\""), std::string::npos) << players;
    });
}

TEST(SetupRoutesTest, PostSetupPlayerWithABadBodyIs400AndWritesNothing) {
    std::string const config_dir = firstStartDir("config_server_test_setup_player_bad");
    auto const before = snapshotConfigFiles(config_dir);
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const effect_missing = "name=Alice\nsuit=#0ABCDE\n";
        std::string const unknown_key = "name=Alice\nsuit=#0ABCDE\neffect=#FF8000\ncolor=#000000\n";
        std::string const line_without_equals = "name=Alice\nsuit=#0ABCDE\neffect=#FF8000\njunk\n";
        std::string const colour_without_hash = "name=Alice\nsuit=0ABCDE\neffect=#FF8000\n";
        std::string const colour_of_five_digits = "name=Alice\nsuit=#0ABCD\neffect=#FF8000\n";
        std::string const name_empty_after_trim = "name=   \nsuit=#0ABCDE\neffect=#FF8000\n";
        std::string const empty_body;
        for (std::string const& body :
             {effect_missing, unknown_key, line_without_equals, colour_without_hash,
              colour_of_five_digits, name_empty_after_trim, empty_body}) {
            auto const rejected = httpRequest(port, "POST", "/setup/player", body);
            EXPECT_EQ(statusOf(rejected), 400) << body;
            EXPECT_EQ(responseBody(rejected), "bad setup\n") << body;
        }
    });
    EXPECT_EQ(snapshotConfigFiles(config_dir), before);
}

// The player_gender of the set a 200 POST /setup/player answered with.
std::string genderOfCreatedSet(std::string const& config_dir, std::string const& reply_body) {
    EXPECT_FALSE(reply_body.empty());
    if (reply_body.empty()) {
        return {};
    }
    EXPECT_EQ(reply_body.back(), '\n');
    std::string const slug = reply_body.substr(0, reply_body.size() - 1);
    return loadGameConfigNamedSet(config_dir, slug).player_gender;
}

TEST(SetupRoutesTest, PostSetupPlayerWritesEachValidGender) {
    for (std::string const value : {"male", "female"}) {
        std::string const config_dir =
            firstStartDir(("config_server_test_setup_gender_" + value).c_str());
        withPanel(config_dir, [&](std::uint16_t port) {
            auto const created = httpRequest(port, "POST", "/setup/player",
                                             k_player_body + "gender=" + value + "\n");
            ASSERT_EQ(statusOf(created), 200) << value;
            EXPECT_EQ(genderOfCreatedSet(config_dir, responseBody(created)), value);
        });
    }
}

TEST(SetupRoutesTest, PostSetupPlayerWithoutAGenderLineWritesMale) {
    std::string const config_dir = firstStartDir("config_server_test_setup_gender_none");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const created = httpRequest(port, "POST", "/setup/player", k_player_body);
        ASSERT_EQ(statusOf(created), 200);
        EXPECT_EQ(genderOfCreatedSet(config_dir, responseBody(created)),
                  genderName(Gender::k_male));
    });
}

TEST(SetupRoutesTest, PostSetupPlayerGenderLineEndingInCarriageReturnIsAccepted) {
    std::string const config_dir = firstStartDir("config_server_test_setup_gender_cr");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const created =
            httpRequest(port, "POST", "/setup/player", k_player_body + "gender=female\r\n");
        ASSERT_EQ(statusOf(created), 200);
        EXPECT_EQ(genderOfCreatedSet(config_dir, responseBody(created)), "female");
    });
}

TEST(SetupRoutesTest, PostSetupPlayerWithARejectedGenderIs400AndWritesNothing) {
    std::string const config_dir = firstStartDir("config_server_test_setup_gender_bad");
    auto const before = snapshotConfigFiles(config_dir);
    withPanel(config_dir, [&](std::uint16_t port) {
        for (std::string const value : {"", "Female", "FEMALE", "f", "female ", " female"}) {
            auto const rejected = httpRequest(port, "POST", "/setup/player",
                                              k_player_body + "gender=" + value + "\n");
            EXPECT_EQ(statusOf(rejected), 400) << '"' << value << '"';
            EXPECT_EQ(responseBody(rejected), "bad setup\n") << '"' << value << '"';
        }
    });
    EXPECT_EQ(snapshotConfigFiles(config_dir), before);
    EXPECT_TRUE(listPlayers(config_dir).empty());
    EXPECT_TRUE(firstStartNeeded(config_dir));
}

TEST(SetupRoutesTest, PostSetupPlayerRepeatedGenderKeepsTheLastValue) {
    std::string const config_dir = firstStartDir("config_server_test_setup_gender_repeat");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const created = httpRequest(port, "POST", "/setup/player",
                                         k_player_body + "gender=male\ngender=female\n");
        ASSERT_EQ(statusOf(created), 200);
        EXPECT_EQ(genderOfCreatedSet(config_dir, responseBody(created)), "female");
    });
}

TEST(SetupRoutesTest, PostSetupPlayerGenderLineMayStandAnywhere) {
    std::vector<std::string> const bodies = {
        "gender=female\nname=Ada\nsuit=#FF0000\neffect=#00FFFF\n",
        "name=Ada\ngender=female\nsuit=#FF0000\neffect=#00FFFF\n",
        "name=Ada\nsuit=#FF0000\neffect=#00FFFF\ngender=female\n",
    };
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        std::string const config_dir =
            firstStartDir(("config_server_test_setup_gender_order_" + std::to_string(i)).c_str());
        withPanel(config_dir, [&](std::uint16_t port) {
            auto const created = httpRequest(port, "POST", "/setup/player", bodies[i]);
            ASSERT_EQ(statusOf(created), 200) << bodies[i];
            EXPECT_EQ(genderOfCreatedSet(config_dir, responseBody(created)), "female") << bodies[i];
        });
    }
}

// Smoke: a female pick through the wizard's player route leaves a female set and no first start.
TEST(SetupRoutesTest, SmokeSetupPlayerWithFemaleGenderCreatesAFemaleSet) {
    std::string const config_dir = firstStartDir("config_server_test_setup_gender_smoke");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const created = httpRequest(port, "POST", "/setup/player",
                                         "name=Ada\nsuit=#FF0000\neffect=#00FFFF\ngender=female\n");
        ASSERT_EQ(statusOf(created), 200);
        std::string const body = responseBody(created);
        ASSERT_FALSE(body.empty());
        ASSERT_EQ(body.back(), '\n');
        std::string const slug = body.substr(0, body.size() - 1);
        EXPECT_EQ(genderFromName(loadGameConfigNamedSet(config_dir, slug).player_gender),
                  Gender::k_female);
        auto const setup = httpRequest(port, "GET", "/setup");
        EXPECT_NE(responseBody(setup).find("\"needed\":false"), std::string::npos) << *setup;
    });
}

std::string const k_display_body =
    "width=1920\nheight=1080\nwindow_mode=windowed\ndetail=high\nui_scale_percent=100\n";

TEST(SetupRoutesTest, PostSetupDisplayWithoutAPlayerIs409AndMalformedIs400) {
    std::string const config_dir = firstStartDir("config_server_test_setup_display_409");
    auto const before = snapshotConfigFiles(config_dir);
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const conflict = httpRequest(port, "POST", "/setup/display", k_display_body);
        EXPECT_EQ(statusOf(conflict), 409);
        EXPECT_EQ(responseBody(conflict), "no player selected\n");
        auto const malformed = httpRequest(port, "POST", "/setup/display", "width=wide\n");
        EXPECT_EQ(statusOf(malformed), 400);
        EXPECT_EQ(responseBody(malformed), "bad setup\n");
    });
    EXPECT_EQ(snapshotConfigFiles(config_dir), before);
}

TEST(SetupRoutesTest, PostSetupDisplaySavesGraphicsAndRejectsSizesOutOfBounds) {
    std::string const config_dir = firstStartDir("config_server_test_setup_display");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        std::string const slug = readActiveSelection(config_dir).at(ConfigSection::k_player);
        auto const before = snapshotConfigFiles(config_dir);
        for (std::string const body :
             {std::string("width=1279\nheight=720\nwindow_mode=windowed\ndetail=low\nui_scale_"
                          "percent=100\n"),
              std::string("width=7681\nheight=1080\nwindow_mode=windowed\ndetail=low\nui_scale_"
                          "percent=100\n"),
              std::string("width=1920\nheight=719\nwindow_mode=windowed\ndetail=low\nui_scale_"
                          "percent=100\n"),
              std::string("width=1920\nheight=4321\nwindow_mode=windowed\ndetail=low\nui_scale_"
                          "percent=100\n"),
              std::string(
                  "width=1920\nheight=1080\nwindow_mode=tiny\ndetail=low\nui_scale_percent=100\n"),
              std::string("width=1920\nheight=1080\nwindow_mode=windowed\ndetail=ultra\nui_scale_"
                          "percent=100\n"),
              std::string("width=1920\nheight=1080\nwindow_mode=windowed\n")}) {
            auto const rejected = httpRequest(port, "POST", "/setup/display", body);
            EXPECT_EQ(statusOf(rejected), 400) << body;
        }
        EXPECT_EQ(snapshotConfigFiles(config_dir), before);

        auto const saved = httpRequest(port, "POST", "/setup/display",
                                       "detail=low\r\nwindow_mode=fullscreen\r\nheight=720\r\n"
                                       "width=1280\r\nui_scale_percent=100\r\n");
        EXPECT_EQ(statusOf(saved), 200) << *saved;
        EXPECT_EQ(responseBody(saved), "saved\n");
        GameConfig const set = loadGameConfigNamedSet(config_dir, slug);
        EXPECT_EQ(set.window_width, 1280);
        EXPECT_EQ(set.window_height, 720);
        EXPECT_EQ(set.window_mode, "fullscreen");
        EXPECT_EQ(set.suit_model, "capsule");
    });
}

TEST(SetupRoutesTest, PostSetupDisplaySetsVsyncAndFrameCapOnlyFromTheirLines) {
    std::string const config_dir = firstStartDir("config_server_test_setup_display_vsync");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        std::string const slug = readActiveSelection(config_dir).at(ConfigSection::k_player);
        auto const before = snapshotConfigFiles(config_dir);
        for (std::string const extra :
             {std::string("vsync=yes\n"), std::string("vsync=True\n"),
              std::string("max_render_fps=29\n"), std::string("max_render_fps=1001\n"),
              std::string("max_render_fps=144.5\n")}) {
            auto const rejected =
                httpRequest(port, "POST", "/setup/display", k_display_body + extra);
            EXPECT_EQ(statusOf(rejected), 400) << extra;
            EXPECT_EQ(responseBody(rejected), "bad setup\n") << extra;
        }
        EXPECT_EQ(snapshotConfigFiles(config_dir), before);

        GameConfig const original = loadGameConfigNamedSet(config_dir, slug);
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/display", k_display_body)), 200);
        GameConfig const untouched = loadGameConfigNamedSet(config_dir, slug);
        EXPECT_EQ(untouched.vsync, original.vsync);
        EXPECT_EQ(untouched.max_render_fps, original.max_render_fps);

        auto const capped = httpRequest(port, "POST", "/setup/display",
                                        k_display_body + "vsync=false\nmax_render_fps=144\n");
        EXPECT_EQ(statusOf(capped), 200) << *capped;
        GameConfig const set = loadGameConfigNamedSet(config_dir, slug);
        EXPECT_FALSE(set.vsync);
        EXPECT_EQ(set.max_render_fps, 144.0);
    });
}

TEST(SetupRoutesTest, PostSetupDisplayBelowTheMinimumAnswersTheRangeText) {
    std::string const config_dir = firstStartDir("config_server_test_setup_display_range");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        auto const before = snapshotConfigFiles(config_dir);
        for (std::string const body :
             {std::string("width=1279\nheight=720\nwindow_mode=windowed\ndetail=low\nui_scale_"
                          "percent=100\n"),
              std::string("width=1280\nheight=719\nwindow_mode=windowed\ndetail=low\nui_scale_"
                          "percent=100\n")}) {
            auto const rejected = httpRequest(port, "POST", "/setup/display", body);
            EXPECT_EQ(statusOf(rejected), 400) << body;
            EXPECT_EQ(responseBody(rejected), k_setup_display_range_text) << body;
        }
        auto const malformed = httpRequest(port, "POST", "/setup/display", "width=wide\n");
        EXPECT_EQ(statusOf(malformed), 400);
        EXPECT_EQ(responseBody(malformed), "bad setup\n");
        EXPECT_EQ(snapshotConfigFiles(config_dir), before);
    });
}

TEST(SetupRoutesTest, PostSetupKeysSavesTheAnswersAndRejectsOthers) {
    std::string const config_dir = firstStartDir("config_server_test_setup_keys");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const conflict = httpRequest(port, "POST", "/setup/keys", k_keys_all_yes_body);
        EXPECT_EQ(statusOf(conflict), 409);
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        std::string const slug = readActiveSelection(config_dir).at(ConfigSection::k_player);

        EXPECT_EQ(statusOf(httpRequest(port, "POST", "/setup/keys", "simplified")), 400);
        EXPECT_EQ(statusOf(httpRequest(port, "POST", "/setup/keys", "advanced")), 400);
        auto const all_yes = httpRequest(port, "POST", "/setup/keys", k_keys_all_yes_body);
        EXPECT_EQ(statusOf(all_yes), 200) << *all_yes;
        EXPECT_TRUE(loadGameConfigNamedSet(config_dir, slug).bind_ski.primary.empty());

        EXPECT_EQ(statusOf(httpRequest(port, "POST", "/setup/keys", k_keys_preselection_body)),
                  200);
        EXPECT_FALSE(domainDiffers(ConfigSection::k_input, loadGameConfigNamedSet(config_dir, slug),
                                   loadGameConfigNamedSet(config_dir, "default")));
    });
}

TEST(SetupRoutesTest, PostSetupKeysJetUpWithoutJumpMovesTheDefaultJetKeyToUpJet) {
    std::string const config_dir = firstStartDir("config_server_test_setup_keys_up_jet");
    GameConfig const defaults = loadGameConfigNamedSet(config_dir, "default");
    ASSERT_FALSE(defaults.bind_jet.primary.empty());
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        std::string const slug = readActiveSelection(config_dir).at(ConfigSection::k_player);
        auto const saved = httpRequest(port, "POST", "/setup/keys",
                                       "jet_up=yes\njet_jump=no\ndown_jet=yes\nski_down=no\n");
        EXPECT_EQ(statusOf(saved), 200) << *saved;
        EXPECT_EQ(responseBody(saved), "saved\n");
        GameConfig const set = loadGameConfigNamedSet(config_dir, slug);
        EXPECT_EQ(set.bind_up_jet.primary, defaults.bind_jet.primary);
        EXPECT_EQ(set.bind_up_jet.secondary, defaults.bind_jet.secondary);
        EXPECT_TRUE(set.bind_jet.primary.empty());
        EXPECT_TRUE(set.bind_jet.secondary.empty());
        EXPECT_EQ(set.bind_down.primary, defaults.bind_down.primary);
        EXPECT_TRUE(set.jet_down_enabled);
    });
}

TEST(SetupRoutesTest, PostSetupKeysAcceptsAnyOrderCrlfAndARepeatedKeyKeepsTheLast) {
    std::string const config_dir = firstStartDir("config_server_test_setup_keys_lines");
    GameConfig const defaults = loadGameConfigNamedSet(config_dir, "default");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        std::string const slug = readActiveSelection(config_dir).at(ConfigSection::k_player);
        // Reordered, CRLF, down_jet first "yes" then "no": the last value wins.
        auto const saved = httpRequest(
            port, "POST", "/setup/keys",
            "down_jet=yes\r\nski_down=no\r\n\r\njet_jump=no\r\njet_up=no\r\ndown_jet=no\r\n");
        EXPECT_EQ(statusOf(saved), 200) << *saved;
        EXPECT_EQ(responseBody(saved), "saved\n");
        GameConfig const set = loadGameConfigNamedSet(config_dir, slug);
        EXPECT_FALSE(set.jet_down_enabled);
        EXPECT_TRUE(set.bind_down.primary.empty());
        EXPECT_EQ(set.bind_jet.primary, defaults.bind_jet.primary);
        EXPECT_EQ(set.bind_ski.primary, defaults.bind_ski.primary);
    });
}

TEST(SetupRoutesTest, PostSetupKeysWithABadBodyIs400AndWritesNothing) {
    std::string const config_dir = firstStartDir("config_server_test_setup_keys_bad");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        auto const before = snapshotConfigFiles(config_dir);
        for (std::string const body : {
                 std::string("jet_up=yes\njet_jump=yes\ndown_jet=yes\n"),  // missing ski_down
                 std::string("jet_up=yes\njet_jump=yes\ndown_jet=yes\nski_down=yes\nhover=no\n"),
                 std::string("jet_up=yes\njet_jump=yes\ndown_jet=yes\nski_down\n"),
                 std::string("jet_up=Yes\njet_jump=yes\ndown_jet=yes\nski_down=yes\n"),
                 std::string("jet_up=true\njet_jump=yes\ndown_jet=yes\nski_down=yes\n"),
                 std::string("jet_up=1\njet_jump=yes\ndown_jet=yes\nski_down=yes\n"),
                 std::string("jet_up=\njet_jump=yes\ndown_jet=yes\nski_down=yes\n"),
                 std::string("jet_up= yes\njet_jump=yes\ndown_jet=yes\nski_down=yes\n"),
                 std::string("simplified"),
                 std::string("advanced"),
                 std::string(""),
             }) {
            auto const rejected = httpRequest(port, "POST", "/setup/keys", body);
            EXPECT_EQ(statusOf(rejected), 400) << body;
            EXPECT_EQ(responseBody(rejected), "bad setup\n") << body;
        }
        EXPECT_EQ(snapshotConfigFiles(config_dir), before);
    });
}

TEST(SetupRoutesTest, PostSetupKeysWithoutAPlayerIs409AndAMalformedBodyIs400) {
    std::string const config_dir = firstStartDir("config_server_test_setup_keys_409");
    auto const before = snapshotConfigFiles(config_dir);
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const conflict = httpRequest(port, "POST", "/setup/keys", k_keys_preselection_body);
        EXPECT_EQ(statusOf(conflict), 409);
        EXPECT_EQ(responseBody(conflict), "no player selected\n");
        auto const malformed = httpRequest(port, "POST", "/setup/keys", "jet_up=maybe\n");
        EXPECT_EQ(statusOf(malformed), 400);
        EXPECT_EQ(responseBody(malformed), "bad setup\n");
    });
    EXPECT_EQ(snapshotConfigFiles(config_dir), before);
}

TEST(SetupRoutesTest, PostSetupFinishSkipMarksTheTutorialCompleted) {
    std::string const config_dir = firstStartDir("config_server_test_setup_finish_skip");
    std::vector<StartAction> const launched = withRecordingPanel(config_dir, [&](std::uint16_t p) {
        EXPECT_EQ(statusOf(httpRequest(p, "POST", "/setup/finish", "skip")), 409);
        EXPECT_EQ(statusOf(httpRequest(p, "POST", "/setup/finish", "tutorial")), 409);
        ASSERT_EQ(statusOf(httpRequest(p, "POST", "/setup/player", k_player_body)), 200);
        EXPECT_EQ(statusOf(httpRequest(p, "POST", "/setup/finish", "later")), 400);
        auto const skipped = httpRequest(p, "POST", "/setup/finish", "skip");
        EXPECT_EQ(statusOf(skipped), 200);
        EXPECT_EQ(responseBody(skipped), "saved\n");
    });
    EXPECT_TRUE(launched.empty());
    std::string const slug = readActiveSelection(config_dir).at(ConfigSection::k_player);
    EXPECT_TRUE(loadGameConfigNamedSet(config_dir, slug).tutorial_completed);
}

// Smoke: the panel's skip writes the player file with the bool word, and the set loads it back.
TEST(SetupRoutesTest, SmokeSkipWritesTutorialCompletedTrueToThePlayerFile) {
    std::string const config_dir = firstStartDir("config_server_test_setup_skip_bool");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/finish", "skip")), 200);
    });
    std::string const slug = readActiveSelection(config_dir).at(ConfigSection::k_player);
    std::vector<std::string> warnings;
    EXPECT_TRUE(loadGameConfigNamedSet(config_dir, slug, &warnings).tutorial_completed);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings[0]);
    auto const files = snapshotConfigFiles(config_dir);
    std::string const file = domainFileName(slug, ConfigSection::k_player);
    ASSERT_TRUE(files.contains(file)) << file;
    EXPECT_NE(files.at(file).find("tutorial_completed = true\n"), std::string::npos)
        << files.at(file);
}

TEST(SetupRoutesTest, PostSetupFinishTutorialHandsATutorialStartToTheLauncher) {
    std::string const config_dir = firstStartDir("config_server_test_setup_finish_tutorial");
    std::vector<StartAction> const launched = withRecordingPanel(config_dir, [&](std::uint16_t p) {
        ASSERT_EQ(statusOf(httpRequest(p, "POST", "/setup/player", k_player_body)), 200);
        auto const started = httpRequest(p, "POST", "/setup/finish", "tutorial");
        EXPECT_EQ(statusOf(started), 200);
        EXPECT_NE(responseBody(started).find("launched (test)"), std::string::npos) << *started;
    });
    ASSERT_EQ(launched.size(), 1u);
    EXPECT_EQ(launched[0].mode, StartAction::Mode::k_tutorial);
}

// -- The newcomer loadouts through the setup wizard ------------------------------------------

// A first-start dir holding copies of the shipped config files (default.*, the tutorial
// loadouts) and no active.cfg.
std::string shippedFirstStartDir(char const* name) {
    std::string const dir = tempConfigDir(name);
    std::filesystem::create_directories(dir);
    for (auto const& entry : std::filesystem::directory_iterator("configs")) {
        if (!entry.is_regular_file()) continue;
        std::filesystem::copy_file(entry.path(), dir + "/" + entry.path().filename().string());
    }
    return dir;
}

GameConfig tutorialSet(std::string const& dir) {
    return loadGameConfigNamedSet(dir, std::string(k_tutorial_loadouts_name));
}

std::string activePlayerSlug(std::string const& dir) {
    return readActiveSelection(dir).at(ConfigSection::k_player);
}

TEST(TutorialLoadoutsSetupTest, ANewSetHoldsTheTutorialLoadoutsAndDefaultsElsewhere) {
    RealLoadoutChoices const choices;
    std::string const dir = shippedFirstStartDir("config_server_test_new_set_tutorial_loadouts");
    std::optional<std::string> const slug = createPlayerSet(dir, "Alice", {1, 2, 3}, {4, 5, 6});
    ASSERT_TRUE(slug.has_value());
    GameConfig const set = loadGameConfigNamedSet(dir, *slug);
    GameConfig const defaults = loadGameConfigNamedSet(dir, "default");
    ASSERT_TRUE(domainDiffers(ConfigSection::k_loadouts, tutorialSet(dir), defaults));
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, set, tutorialSet(dir)));
    for (ConfigSection const domain : allConfigSections()) {
        if (domain == ConfigSection::k_loadouts || domain == ConfigSection::k_player) continue;
        EXPECT_FALSE(domainDiffers(domain, set, defaults)) << configSectionName(domain);
    }
}

TEST(TutorialLoadoutsSetupTest, SkipOnTheTutorialLoadoutsGivesTheDefaultLoadouts) {
    RealLoadoutChoices const choices;
    std::string const dir = shippedFirstStartDir("config_server_test_skip_swaps_loadouts");
    withPanel(dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        auto const skipped = httpRequest(port, "POST", "/setup/finish", "skip");
        EXPECT_EQ(statusOf(skipped), 200);
        EXPECT_EQ(responseBody(skipped), "saved\n");
    });
    GameConfig const set = loadGameConfigNamedSet(dir, activePlayerSlug(dir));
    EXPECT_TRUE(set.tutorial_completed);
    EXPECT_FALSE(
        domainDiffers(ConfigSection::k_loadouts, set, loadGameConfigNamedSet(dir, "default")));
}

TEST(TutorialLoadoutsSetupTest, SkipOnEditedLoadoutsLeavesTheLoadoutsFileByteIdentical) {
    RealLoadoutChoices const choices;
    std::string const dir = shippedFirstStartDir("config_server_test_skip_keeps_edited");
    withPanel(dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        std::string const slug = activePlayerSlug(dir);
        std::string const file = domainFileName(slug, ConfigSection::k_loadouts);
        GameConfig edited = loadGameConfigNamedSet(dir, slug);
        edited.loadout_9_name = "My Own";
        std::ofstream(dir + "/" + file)
            << serializeGameConfigDomain(ConfigSection::k_loadouts, edited);
        std::string const before = snapshotConfigFiles(dir).at(file);

        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/finish", "skip")), 200);
        EXPECT_EQ(snapshotConfigFiles(dir).at(file), before);
        EXPECT_TRUE(loadGameConfigNamedSet(dir, slug).tutorial_completed);
    });
}

TEST(TutorialLoadoutsSetupTest, FinishTutorialChangesNoFile) {
    RealLoadoutChoices const choices;
    std::string const dir = shippedFirstStartDir("config_server_test_finish_tutorial_no_write");
    (void)withRecordingPanel(dir, [&](std::uint16_t p) {
        ASSERT_EQ(statusOf(httpRequest(p, "POST", "/setup/player", k_player_body)), 200);
        auto const before = snapshotConfigFiles(dir);
        ASSERT_EQ(statusOf(httpRequest(p, "POST", "/setup/finish", "tutorial")), 200);
        EXPECT_EQ(snapshotConfigFiles(dir), before);
    });
}

// Smoke: two players set up through the panel over the shipped files; the one who skips the
// tutorial plays with default's loadouts, the one who does not keeps the newcomer loadouts.
TEST(TutorialLoadoutsSetupTest, SmokeSkipperGetsDefaultLoadoutsNewcomerKeepsTutorialOnes) {
    RealLoadoutChoices const choices;
    std::string const dir = shippedFirstStartDir("config_server_test_smoke_tutorial_loadouts");
    std::string veteran;
    std::string newcomer;
    withPanel(dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        veteran = activePlayerSlug(dir);
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/finish", "skip")), 200);
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player",
                                       "name=Bob\nsuit=#000000\neffect=#FFFFFF\n")),
                  200);
        newcomer = activePlayerSlug(dir);
    });
    ASSERT_FALSE(veteran.empty());
    ASSERT_FALSE(newcomer.empty());
    ASSERT_NE(veteran, newcomer);
    GameConfig const defaults = loadGameConfigNamedSet(dir, "default");
    ASSERT_TRUE(domainDiffers(ConfigSection::k_loadouts, tutorialSet(dir), defaults));
    std::vector<std::string> warnings;
    GameConfig const veteran_set = loadGameConfigNamedSet(dir, veteran, &warnings);
    GameConfig const newcomer_set = loadGameConfigNamedSet(dir, newcomer, &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings[0]);
    EXPECT_TRUE(veteran_set.tutorial_completed);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, veteran_set, defaults));
    EXPECT_FALSE(newcomer_set.tutorial_completed);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_loadouts, newcomer_set, tutorialSet(dir)));
}

TEST(SetupRoutesTest, PostPlayersSelectSwitchesOrAnswers404) {
    std::string const config_dir = firstStartDir("config_server_test_players_select");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const first =
            responseBody(httpRequest(port, "POST", "/setup/player", k_player_body));
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player",
                                       "name=Bob\nsuit=#000000\neffect=#FFFFFF\n")),
                  200);
        std::string const slug = first.substr(0, first.size() - 1);
        auto const before = snapshotConfigFiles(config_dir);
        for (std::string const name : {"default", "unknown", "Not Valid!"}) {
            auto const missing = httpRequest(port, "POST", "/players/select", name);
            EXPECT_EQ(statusOf(missing), 404) << name;
            EXPECT_EQ(responseBody(missing), "unknown player\n") << name;
        }
        EXPECT_EQ(snapshotConfigFiles(config_dir), before);

        auto const selected = httpRequest(port, "POST", "/players/select", " " + slug + "\n");
        EXPECT_EQ(statusOf(selected), 200);
        EXPECT_EQ(responseBody(selected), "selected " + slug + "\n");
        for (ConfigSection const domain : allConfigSections()) {
            EXPECT_EQ(readActiveSelection(config_dir).at(domain), slug);
        }
    });
}

TEST(SetupRoutesTest, PostPlayersSelectThatCannotWriteIs500) {
    std::string const config_dir = firstStartDir("config_server_test_players_select_500");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const created =
            responseBody(httpRequest(port, "POST", "/setup/player", k_player_body));
        ASSERT_FALSE(created.empty());
        std::string const slug = created.substr(0, created.size() - 1);
        std::filesystem::remove(config_dir + "/active.cfg");
        std::filesystem::create_directories(config_dir + "/active.cfg");

        auto const failed = httpRequest(port, "POST", "/players/select", slug);
        EXPECT_EQ(statusOf(failed), 500) << *failed;
        EXPECT_EQ(responseBody(failed), "could not write config\n");
    });
}

TEST(SetupRoutesTest, PostSetupPlayerThatCannotBeWrittenIs400AndKeepsTheActiveSet) {
    std::string const config_dir = firstStartDir("config_server_test_setup_player_unwritable");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        std::string const active = snapshotConfigFiles(config_dir).at("active.cfg");
        std::filesystem::create_symlink(
            config_dir + "/missing/target.cfg",
            config_dir + "/" + domainFileName("bob", ConfigSection::k_graphics));

        auto const rejected =
            httpRequest(port, "POST", "/setup/player", "name=Bob\nsuit=#000000\neffect=#FFFFFF\n");
        EXPECT_EQ(statusOf(rejected), 400) << *rejected;
        EXPECT_EQ(responseBody(rejected), "bad setup\n");
        EXPECT_EQ(snapshotConfigFiles(config_dir).at("active.cfg"), active);
    });
}

TEST(SetupRoutesTest, PostSetupPlayerWithEveryCandidateSlugTakenIs400AndWritesNothing) {
    std::string const config_dir = firstStartDir("config_server_test_setup_player_all_taken");
    std::ofstream(config_dir + "/" + domainFileName("alice", ConfigSection::k_player)) << "";
    for (int n = 2; n <= 99; ++n) {
        std::ofstream(config_dir + "/" +
                      domainFileName("alice-" + std::to_string(n), ConfigSection::k_player))
            << "";
    }
    auto const before = snapshotConfigFiles(config_dir);
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const rejected = httpRequest(port, "POST", "/setup/player", k_player_body);
        EXPECT_EQ(statusOf(rejected), 400) << *rejected;
        EXPECT_EQ(responseBody(rejected), "bad setup\n");
    });
    EXPECT_EQ(snapshotConfigFiles(config_dir), before);
}

// True when every JSON string literal in `json` is free of raw control bytes (< 0x20), which
// RFC 8259 forbids; escapes are skipped over.
bool jsonStringsHaveNoRawControlBytes(std::string const& json) {
    bool in_string = false;
    for (std::size_t i = 0; i < json.size(); ++i) {
        unsigned char const c = static_cast<unsigned char>(json[i]);
        if (!in_string) {
            if (c == '"') in_string = true;
        } else if (c == '\\') {
            ++i;
        } else if (c == '"') {
            in_string = false;
        } else if (c < 0x20) {
            return false;
        }
    }
    return !in_string;
}

TEST(SetupRoutesTest, GetPlayersStaysValidJsonForANameWithControlCharacters) {
    std::string const config_dir = firstStartDir("config_server_test_players_control_chars");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player",
                                       "name=Ali\tce\x01\x1f!\nsuit=#000000\neffect=#FFFFFF\n")),
                  200);
        auto const players = httpRequest(port, "GET", "/players");
        EXPECT_EQ(statusOf(players), 200);
        std::string const body = responseBody(players);
        EXPECT_TRUE(jsonStringsHaveNoRawControlBytes(body)) << body;
        EXPECT_NE(body.find("\"name\":\"Ali\\"), std::string::npos) << body;
    });
}

TEST(SetupRoutesTest, PostSetupDisplaySavesTheUiScalePercent) {
    std::string const config_dir = firstStartDir("config_server_test_setup_display_ui_scale");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        std::string const slug = readActiveSelection(config_dir).at(ConfigSection::k_player);
        auto const saved =
            httpRequest(port, "POST", "/setup/display",
                        "width=1920\nheight=1080\nwindow_mode=windowed\ndetail=high\n"
                        "ui_scale_percent=125\n");
        EXPECT_EQ(statusOf(saved), 200) << *saved;
        EXPECT_EQ(loadGameConfigNamedSet(config_dir, slug).ui_scale_percent, 125);
    });
}

TEST(SetupRoutesTest, PostSetupDisplayWithABadUiScalePercentIs400AndWritesNothing) {
    std::string const config_dir = firstStartDir("config_server_test_setup_display_ui_scale_bad");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        auto const before = snapshotConfigFiles(config_dir);
        std::string const head = "width=1920\nheight=1080\nwindow_mode=windowed\ndetail=high\n";
        for (std::string const tail :
             {std::string(""), std::string("ui_scale_percent=abc\n"),
              "ui_scale_percent=" + std::to_string(k_min_ui_scale_percent - 1) + "\n",
              "ui_scale_percent=" + std::to_string(k_max_ui_scale_percent + 1) + "\n"}) {
            auto const rejected = httpRequest(port, "POST", "/setup/display", head + tail);
            EXPECT_EQ(statusOf(rejected), 400) << tail;
            EXPECT_EQ(responseBody(rejected), "bad setup\n") << tail;
        }
        EXPECT_EQ(snapshotConfigFiles(config_dir), before);
    });
}

TEST(SetupRoutesTest, PostSetupDisplayWithABadUiScaleAndABadSizeAnswersBadSetup) {
    std::string const config_dir = firstStartDir("config_server_test_setup_display_ui_scale_size");
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        auto const before = snapshotConfigFiles(config_dir);
        auto const rejected = httpRequest(
            port, "POST", "/setup/display",
            "width=1279\nheight=720\nwindow_mode=windowed\ndetail=high\nui_scale_percent=" +
                std::to_string(k_max_ui_scale_percent + 1) + "\n");
        EXPECT_EQ(statusOf(rejected), 400);
        EXPECT_EQ(responseBody(rejected), "bad setup\n");
        EXPECT_EQ(snapshotConfigFiles(config_dir), before);
    });
}

TEST(SetupRoutesTest, PageCarriesTheUiScaleSelect) {
    std::string const config_dir = firstStartDir("config_server_test_setup_page_ui_scale");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const page = responseBody(httpRequest(port, "GET", "/"));
        std::size_t const at = page.find("id=\"setup-ui-scale\"");
        ASSERT_NE(at, std::string::npos);
        std::size_t const open = page.rfind('<', at);
        ASSERT_NE(open, std::string::npos);
        EXPECT_EQ(page.compare(open, 7, "<select"), 0) << page.substr(open, 40);
    });
}

TEST(SetupRoutesTest, PageCarriesTheGenderSelectWithMaleAndFemaleOptions) {
    std::string const config_dir = firstStartDir("config_server_test_setup_page_gender");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const page = responseBody(httpRequest(port, "GET", "/"));
        std::size_t const at = page.find("id=\"setup-gender\"");
        ASSERT_NE(at, std::string::npos);
        std::size_t const open = page.rfind('<', at);
        ASSERT_NE(open, std::string::npos);
        EXPECT_EQ(page.compare(open, 7, "<select"), 0) << page.substr(open, 40);
        std::size_t const end = page.find("</select>", at);
        ASSERT_NE(end, std::string::npos);
        std::string const select = page.substr(at, end - at);
        EXPECT_NE(select.find("value=\"male\""), std::string::npos) << select;
        EXPECT_NE(select.find("value=\"female\""), std::string::npos) << select;
    });
}

TEST(SetupRoutesTest, PageGenderSelectPreselectsMale) {
    std::string const config_dir = firstStartDir("config_server_test_setup_page_gender_selected");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const page = responseBody(httpRequest(port, "GET", "/"));
        std::size_t const at = page.find("id=\"setup-gender\"");
        ASSERT_NE(at, std::string::npos);
        std::size_t const end = page.find("</select>", at);
        ASSERT_NE(end, std::string::npos);
        std::string const select = page.substr(at, end - at);
        // The <option ...> tag carrying `value`.
        auto const option_tag = [&](std::string const& value) {
            std::size_t const v = select.find("value=\"" + value + "\"");
            if (v == std::string::npos) return std::string{};
            std::size_t const open = select.rfind("<option", v);
            std::size_t const close = select.find('>', v);
            if (open == std::string::npos || close == std::string::npos) return std::string{};
            return select.substr(open, close - open + 1);
        };
        std::string const male = option_tag("male");
        std::string const female = option_tag("female");
        ASSERT_FALSE(male.empty()) << select;
        ASSERT_FALSE(female.empty()) << select;
        EXPECT_NE(male.find(" selected"), std::string::npos) << male;
        EXPECT_EQ(female.find("selected"), std::string::npos) << female;
    });
}

TEST(SetupRoutesTest, PageCarriesTheWizardAndNameplateIdsWithDownJetPreselected) {
    std::string const config_dir = firstStartDir("config_server_test_setup_page");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const page = responseBody(httpRequest(port, "GET", "/"));
        for (std::string const id :
             {"setup-wizard", "setup-step-player", "setup-step-display", "setup-step-keys",
              "setup-step-tutorial", "setup-key-jet-up", "setup-key-jet-jump", "setup-key-down-jet",
              "setup-key-ski-down", "setup-keys-done", "setup-keys-customize",
              "setup-tutorial-start", "setup-tutorial-skip", "player-plate", "player-menu"}) {
            EXPECT_NE(page.find("id=\"" + id + "\""), std::string::npos) << id;
        }
        std::size_t const at = page.find("id=\"setup-key-down-jet\"");
        ASSERT_NE(at, std::string::npos);
        std::size_t const open = page.rfind('<', at);
        std::size_t const close = page.find('>', at);
        ASSERT_NE(open, std::string::npos);
        ASSERT_NE(close, std::string::npos);
        EXPECT_NE(page.substr(open, close - open).find("checked"), std::string::npos)
            << page.substr(open, close - open);
    });
}

TEST(SetupRoutesTest, PageKeyStepChecksOnlyDownJetAndDropsTheSchemeButtons) {
    std::string const config_dir = firstStartDir("config_server_test_setup_page_keys");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const page = responseBody(httpRequest(port, "GET", "/"));
        auto const tag_of = [&](std::string const& id) {
            std::size_t const at = page.find("id=\"" + id + "\"");
            if (at == std::string::npos) return std::string();
            std::size_t const open = page.rfind('<', at);
            std::size_t const close = page.find('>', at);
            if (open == std::string::npos || close == std::string::npos) return std::string();
            return page.substr(open, close - open);
        };
        std::size_t const step = page.find("id=\"setup-step-keys\"");
        ASSERT_NE(step, std::string::npos);
        for (std::string const id : {"setup-key-jet-up", "setup-key-jet-jump", "setup-key-down-jet",
                                     "setup-key-ski-down"}) {
            std::string const tag = tag_of(id);
            ASSERT_FALSE(tag.empty()) << id;
            EXPECT_NE(tag.find("checkbox"), std::string::npos) << tag;
            EXPECT_GT(page.find("id=\"" + id + "\""), step) << id;
            bool const want_checked = id == "setup-key-down-jet";
            EXPECT_EQ(tag.find("checked") != std::string::npos, want_checked) << tag;
        }
        for (std::string const id : {"setup-keys-done", "setup-keys-customize"}) {
            EXPECT_NE(page.find("id=\"" + id + "\""), std::string::npos) << id;
        }
        for (std::string const id : {"setup-keys-simplified", "setup-keys-advanced",
                                     "setup-keys-manual", "setup-keys-wizard"}) {
            EXPECT_EQ(page.find("id=\"" + id + "\""), std::string::npos) << id;
        }
    });
}

// The plan's smoke: player, display, then every key question answered yes on a fresh dir.
TEST(SetupRoutesTest, SmokeAllYesKeyAnswersBundleJetAndDownJetOntoTheDefaultKeys) {
    std::string const config_dir = firstStartDir("config_server_test_setup_keys_smoke");
    GameConfig const defaults = loadGameConfigNamedSet(config_dir, "default");
    ASSERT_FALSE(defaults.bind_jet.primary.empty());
    ASSERT_FALSE(defaults.bind_ski.primary.empty());
    std::string slug;
    withPanel(config_dir, [&](std::uint16_t p) {
        auto const created = httpRequest(p, "POST", "/setup/player", k_player_body);
        ASSERT_EQ(statusOf(created), 200);
        slug = responseBody(created);
        slug.pop_back();
        EXPECT_EQ(statusOf(httpRequest(p, "POST", "/setup/display", k_display_body)), 200);
        EXPECT_EQ(statusOf(httpRequest(p, "POST", "/setup/keys", k_keys_all_yes_body)), 200);
    });
    ASSERT_FALSE(slug.empty());
    std::vector<std::string> warnings;
    GameConfig const set = loadGameConfigFromDomains(config_dir, &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    EXPECT_EQ(set.bind_up_jump_jet.primary, defaults.bind_jet.primary);
    EXPECT_EQ(set.bind_up_jump_jet.secondary, defaults.bind_jet.secondary);
    EXPECT_EQ(set.bind_ski_down.primary, defaults.bind_ski.primary);
    EXPECT_EQ(set.bind_ski_down.secondary, defaults.bind_ski.secondary);
    EXPECT_TRUE(set.bind_jet.primary.empty() && set.bind_jet.secondary.empty());
    EXPECT_TRUE(set.bind_ski.primary.empty() && set.bind_ski.secondary.empty());
    EXPECT_TRUE(set.bind_down.primary.empty() && set.bind_down.secondary.empty());
    EXPECT_TRUE(set.jet_down_enabled);
    EXPECT_EQ(set.bind_up_jump.primary, defaults.bind_up_jump.primary);
}

// The wizard's whole HTTP sequence on a fresh dir, then the resulting set as the game loads it.
TEST(SetupRoutesTest, SmokeWizardSequenceLeavesALoadableActiveSet) {
    std::string const config_dir = firstStartDir("config_server_test_setup_smoke");
    auto const defaults_before = snapshotConfigFiles(config_dir);
    GameConfig const defaults = loadGameConfigNamedSet(config_dir, "default");
    std::string slug;
    std::vector<StartAction> const launched = withRecordingPanel(config_dir, [&](std::uint16_t p) {
        EXPECT_NE(responseBody(httpRequest(p, "GET", "/setup")).find("\"needed\":true"),
                  std::string::npos);
        auto const created = httpRequest(p, "POST", "/setup/player", k_player_body);
        ASSERT_EQ(statusOf(created), 200);
        slug = responseBody(created);
        slug.pop_back();
        EXPECT_EQ(statusOf(httpRequest(p, "POST", "/setup/display", k_display_body)), 200);
        EXPECT_EQ(statusOf(httpRequest(p, "POST", "/setup/keys", k_keys_all_yes_body)), 200);
        EXPECT_EQ(statusOf(httpRequest(p, "POST", "/setup/finish", "skip")), 200);
        EXPECT_NE(responseBody(httpRequest(p, "GET", "/setup")).find("\"needed\":false"),
                  std::string::npos);
        std::string const players = responseBody(httpRequest(p, "GET", "/players"));
        EXPECT_NE(players.find("\"active\":\"" + slug + "\""), std::string::npos) << players;
        std::size_t entries = 0;
        for (std::size_t at = players.find("\"config\":"); at != std::string::npos;
             at = players.find("\"config\":", at + 1)) {
            ++entries;
        }
        EXPECT_EQ(entries, 1u) << players;
    });
    EXPECT_TRUE(launched.empty());
    ASSERT_FALSE(slug.empty());

    // Criterion 3: nine files, all domains active, a fresh uid, default files untouched.
    for (ConfigSection const domain : allConfigSections()) {
        EXPECT_TRUE(std::filesystem::exists(config_dir + "/" + domainFileName(slug, domain)));
        EXPECT_EQ(readActiveSelection(config_dir).at(domain), slug);
        std::string const file = domainFileName("default", domain);
        EXPECT_EQ(snapshotConfigFiles(config_dir).at(file), defaults_before.at(file)) << file;
    }

    std::vector<std::string> warnings;
    GameConfig const loaded = loadGameConfigFromDomains(config_dir, &warnings);
    EXPECT_TRUE(warnings.empty()) << (warnings.empty() ? "" : warnings.front());
    EXPECT_FALSE(loaded.player_uid.empty());
    EXPECT_NE(loaded.player_uid, defaults.player_uid);
    EXPECT_EQ(loaded.player_name, "Alice");

    // Criterion 4: graphics and hud are the display step applied to the default set.
    GameConfig const displayed =
        applyDisplaySetup(defaults, 1920, 1080, WindowMode::k_windowed, DetailLevel::k_high, 100);
    EXPECT_FALSE(domainDiffers(ConfigSection::k_graphics, loaded, displayed));
    EXPECT_FALSE(domainDiffers(ConfigSection::k_hud, loaded, displayed));

    // Criterion 6: the input domain is the all-yes key answers on the default set.
    EXPECT_FALSE(domainDiffers(
        ConfigSection::k_input, loaded,
        applyKeyWizard(defaults, defaults,
                       KeyWizardAnswers{
                           .jet_up = true, .jet_jump = true, .down_jet = true, .ski_down = true})));

    // Criterion 7, skip: the tutorial counts as done.
    EXPECT_TRUE(loaded.tutorial_completed);
}

// --- POST /model_view and GET /model_view.png (config_server.hpp's route table) ---

// Like withPanel, but serving with a render_model callback.
void withModelPanel(std::string const& config_dir,
                    std::function<ModelRenderResult(ModelShotSpec const&)> render,
                    std::function<void(std::uint16_t port)> const& body) {
    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    std::thread serve_thread([&] {
        server->servePanel(
            config_dir, [](StartAction const&) { return "launched (test)"; }, {}, {},
            std::move(render));
    });
    body(port);
    auto const quit = httpRequest(port, "POST", "/start", "quit");
    ASSERT_TRUE(quit.has_value());
    serve_thread.join();
}

std::string statusLine(std::string const& response) {
    return response.substr(0, response.find("\r\n"));
}

void writeBytes(std::string const& path, std::string const& bytes) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << bytes;
}

// The route serves the file's bytes verbatim, so distinct byte strings with a PNG signature stand
// in for two renders (the smoke test below uses a real 1x1 PNG).
std::string const k_png_a = std::string("\x89PNG\r\n\x1a\n", 8) + "first render";
std::string const k_png_b = std::string("\x89PNG\r\n\x1a\n", 8) + "second render";

TEST(ConfigServerModelViewTest, WithoutACallbackPostAnswers503) {
    std::string const config_dir = tempConfigDir("config_server_test_model_503");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "POST", "/model_view", "suit = heavy\n");
        ASSERT_TRUE(response.has_value());
        EXPECT_NE(statusLine(*response).find("503"), std::string::npos) << *response;
        EXPECT_NE(response->find("application/json"), std::string::npos) << *response;
        EXPECT_EQ(responseBody(*response), R"({"error":"model viewer unavailable"})");
    });
}

TEST(ConfigServerModelViewTest, ABadSpecAnswers400WithTheParserMessageAndNoRender) {
    std::string const config_dir = tempConfigDir("config_server_test_model_400");
    int calls = 0;
    withModelPanel(
        config_dir,
        [&](ModelShotSpec const&) {
            ++calls;
            return ModelRenderResult{};
        },
        [&](std::uint16_t port) {
            std::string const body = "suit = heavy\nloadout = 10\n";
            auto const response = httpRequest(port, "POST", "/model_view", body);
            ASSERT_TRUE(response.has_value());
            EXPECT_NE(statusLine(*response).find("400"), std::string::npos) << *response;
            EXPECT_NE(response->find("text/plain"), std::string::npos) << *response;
            auto const parsed = parseModelShotText(body);
            ASSERT_TRUE(std::holds_alternative<std::string>(parsed));
            EXPECT_EQ(responseBody(*response), std::get<std::string>(parsed) + "\n");
        });
    EXPECT_EQ(calls, 0);
}

TEST(ConfigServerModelViewTest, RendersCountFromOneAndThePngIsServedAfterwards) {
    std::string const config_dir = tempConfigDir("config_server_test_model_200");
    std::string const png_a = config_dir + "/out/a.png";
    std::string const png_b = config_dir + "/out/b.png";
    std::vector<ModelShotSpec> seen;
    withModelPanel(
        config_dir,
        [&](ModelShotSpec const& spec) {
            seen.push_back(spec);
            std::string const& path = seen.size() == 1 ? png_a : png_b;
            writeBytes(path, seen.size() == 1 ? k_png_a : k_png_b);
            return ModelRenderResult{.ok = true, .png_path = path, .message = {}};
        },
        [&](std::uint16_t port) {
            auto const before = httpRequest(port, "GET", "/model_view.png");
            ASSERT_TRUE(before.has_value());
            EXPECT_NE(statusLine(*before).find("404"), std::string::npos) << *before;
            EXPECT_EQ(responseBody(*before), "no model view\n");

            auto const first = httpRequest(port, "POST", "/model_view", "suit = heavy\n");
            ASSERT_TRUE(first.has_value());
            EXPECT_NE(statusLine(*first).find("200"), std::string::npos) << *first;
            EXPECT_NE(first->find("application/json"), std::string::npos) << *first;
            EXPECT_EQ(responseBody(*first), R"({"image":"/model_view.png?v=1"})");

            auto const png1 = httpRequest(port, "GET", "/model_view.png?v=1");
            ASSERT_TRUE(png1.has_value());
            EXPECT_NE(statusLine(*png1).find("200"), std::string::npos) << *png1;
            EXPECT_NE(png1->find("image/png"), std::string::npos) << *png1;
            EXPECT_EQ(responseBody(*png1), k_png_a);

            auto const second = httpRequest(port, "POST", "/model_view", "");
            ASSERT_TRUE(second.has_value());
            EXPECT_EQ(responseBody(*second), R"({"image":"/model_view.png?v=2"})");
            auto const png2 = httpRequest(port, "GET", "/model_view.png");
            ASSERT_TRUE(png2.has_value());
            EXPECT_EQ(responseBody(*png2), k_png_b);
        });
    ASSERT_EQ(seen.size(), 2U);
    ModelShotSpec heavy;
    heavy.suit = suit::SuitType::k_heavy;
    EXPECT_EQ(seen[0], heavy);
    EXPECT_EQ(seen[1], ModelShotSpec{});
}

TEST(ConfigServerModelViewTest, AFailedRenderAnswers500AndKeepsThePreviousPng) {
    std::string const config_dir = tempConfigDir("config_server_test_model_500");
    std::string const png = config_dir + "/out/a.png";
    int calls = 0;
    withModelPanel(
        config_dir,
        [&](ModelShotSpec const&) {
            ++calls;
            if (calls == 1) {
                writeBytes(png, k_png_a);
                return ModelRenderResult{.ok = true, .png_path = png, .message = {}};
            }
            return ModelRenderResult{.ok = false, .png_path = {}, .message = "no \"GPU\" here"};
        },
        [&](std::uint16_t port) {
            ASSERT_TRUE(httpRequest(port, "POST", "/model_view", "").has_value());
            auto const failed = httpRequest(port, "POST", "/model_view", "");
            ASSERT_TRUE(failed.has_value());
            EXPECT_NE(statusLine(*failed).find("500"), std::string::npos) << *failed;
            EXPECT_EQ(responseBody(*failed), R"({"error":"no \"GPU\" here"})");

            auto const still = httpRequest(port, "GET", "/model_view.png");
            ASSERT_TRUE(still.has_value());
            EXPECT_EQ(responseBody(*still), k_png_a);

            auto const next = httpRequest(port, "POST", "/model_view", "");
            ASSERT_TRUE(next.has_value());
            EXPECT_NE(statusLine(*next).find("500"), std::string::npos) << *next;
        });
}

TEST(ConfigServerModelViewTest, ARenderedFileThatCannotBeReadIs404) {
    std::string const config_dir = tempConfigDir("config_server_test_model_gone");
    std::string const png = config_dir + "/out/gone.png";
    withModelPanel(
        config_dir,
        [&](ModelShotSpec const&) {
            writeBytes(png, k_png_a);
            return ModelRenderResult{.ok = true, .png_path = png, .message = {}};
        },
        [&](std::uint16_t port) {
            ASSERT_TRUE(httpRequest(port, "POST", "/model_view", "").has_value());
            std::filesystem::remove(png);
            auto const gone = httpRequest(port, "GET", "/model_view.png");
            ASSERT_TRUE(gone.has_value());
            EXPECT_NE(statusLine(*gone).find("404"), std::string::npos) << *gone;
        });
}

// Smoke: the page's flow -- post a spec, the renderer writes a real 1x1 PNG, the image URL the
// answer names serves exactly those bytes (read from disk on every request).
TEST(ConfigServerModelViewTest, SmokePostThenFetchTheRenderedPng) {
    std::string const config_dir = tempConfigDir("config_server_test_model_smoke");
    std::string const png = config_dir + "/generated/model_view.png";
    std::string const one_pixel(
        "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52\x00\x00\x00\x01\x00"
        "\x00\x00\x01\x08\x06\x00\x00\x00\x1f\x15\xc4\x89\x00\x00\x00\x0d\x49\x44\x41\x54\x78"
        "\x9c\x63\xf8\xcf\xc0\xf0\x1f\x00\x05\x00\x01\xff\x89\x99\x3d\x1d\x00\x00\x00\x00\x49"
        "\x45\x4e\x44\xae\x42\x60\x82",
        70);
    withModelPanel(
        config_dir,
        [&](ModelShotSpec const&) {
            writeBytes(png, one_pixel);
            return ModelRenderResult{.ok = true, .png_path = png, .message = {}};
        },
        [&](std::uint16_t port) {
            auto const posted =
                httpRequest(port, "POST", "/model_view",
                            "suit = heavy\nlook_pitch = -89\nteam = deep\nflag = core\n"
                            "weapon_4 = chaingun_l\nin_hand = weapon_4\n");
            ASSERT_TRUE(posted.has_value());
            std::string const json = responseBody(*posted);
            std::string const prefix = R"({"image":")";
            ASSERT_EQ(json.rfind(prefix, 0), 0U) << json;
            std::string const url = json.substr(prefix.size(), json.size() - prefix.size() - 2);
            auto const fetched = httpRequest(port, "GET", url);
            ASSERT_TRUE(fetched.has_value());
            EXPECT_NE(fetched->find("image/png"), std::string::npos) << *fetched;
            EXPECT_EQ(responseBody(*fetched), one_pixel);
        });
}

// --- GET /maps and mapListJson -------------------------------------------------------------

// The JSON strings of a {"maps":[...]} body, decoded (\" and \\ unescaped); nullopt when the
// body is not exactly that shape.
std::optional<std::vector<std::string>> decodeMapList(std::string const& body) {
    std::string_view const prefix = R"({"maps":[)";
    if (!body.starts_with(prefix)) return std::nullopt;
    std::vector<std::string> stems;
    std::size_t i = prefix.size();
    if (i < body.size() && body[i] == ']') {
        if (body.substr(i) != "]}") return std::nullopt;
        return stems;
    }
    for (;;) {
        if (i >= body.size() || body[i] != '"') return std::nullopt;
        ++i;
        std::string stem;
        while (i < body.size() && body[i] != '"') {
            if (body[i] == '\\') {
                ++i;
                if (i >= body.size() || (body[i] != '"' && body[i] != '\\')) return std::nullopt;
            }
            stem += body[i++];
        }
        if (i >= body.size()) return std::nullopt;
        ++i;
        stems.push_back(stem);
        if (i < body.size() && body[i] == ',') {
            ++i;
            continue;
        }
        if (body.substr(i) != "]}") return std::nullopt;
        return stems;
    }
}

MapCatalog catalogOf(std::vector<std::string> all, std::vector<std::string> const& internal) {
    return makeMapCatalog(std::move(all), internal);
}

TEST(MapListJsonTest, AnEmptyListedGivesAnEmptyArray) {
    EXPECT_EQ(mapListJson(MapCatalog{}), R"({"maps":[]})");
    EXPECT_EQ(mapListJson(catalogOf({"lab"}, {"lab"})), R"({"maps":[]})");
}

TEST(MapListJsonTest, OneStemIsListed) {
    auto const stems = decodeMapList(mapListJson(catalogOf({"drop"}, {})));
    ASSERT_TRUE(stems.has_value());
    EXPECT_EQ(*stems, std::vector<std::string>{"drop"});
}

TEST(MapListJsonTest, SeveralStemsKeepCatalogueOrder) {
    MapCatalog const catalog = catalogOf({"zeta", "alpha", "mid"}, {});
    auto const stems = decodeMapList(mapListJson(catalog));
    ASSERT_TRUE(stems.has_value());
    EXPECT_EQ(*stems, catalog.listed);
}

TEST(MapListJsonTest, AnInternalStemIsAbsent) {
    MapCatalog const catalog = catalogOf({"drop", "lab", "ring"}, {"lab"});
    ASSERT_EQ(catalog.all.size(), 3U);
    auto const stems = decodeMapList(mapListJson(catalog));
    ASSERT_TRUE(stems.has_value());
    EXPECT_EQ(*stems, (std::vector<std::string>{"drop", "ring"}));
}

TEST(MapListJsonTest, QuoteAndBackslashAreEscapedAndReadBackEqual) {
    MapCatalog const catalog = catalogOf({R"(a"b)", R"(c\d)"}, {});
    auto const stems = decodeMapList(mapListJson(catalog));
    ASSERT_TRUE(stems.has_value()) << mapListJson(catalog);
    EXPECT_EQ(*stems, catalog.listed);
}

// A fresh maps dir with one flat-floor map per stem, plus internal_maps.txt when a manifest is
// given.
std::string mapsDirWith(std::string const& name, std::vector<std::string> const& stems,
                        std::optional<std::string> const& internal_manifest) {
    std::string const dir = tempConfigDir(name.c_str());
    std::filesystem::create_directories(dir);
    for (std::string const& stem : stems) saveMap(flatFloor(), dir + "/" + stem + ".map.ubd");
    if (internal_manifest.has_value()) {
        std::ofstream(dir + "/" + std::string(k_internal_maps_file_name)) << *internal_manifest;
    }
    return dir;
}

std::optional<std::vector<std::string>> getMaps(std::uint16_t port, std::string* raw = nullptr) {
    auto const response = httpRequest(port, "GET", "/maps");
    if (!response.has_value()) return std::nullopt;
    if (raw != nullptr) *raw = *response;
    return decodeMapList(responseBody(response));
}

TEST(MapsRouteTest, WithoutAManifestEveryStemIsListed) {
    ReplayDirs dirs = replayDirs("maps_route_no_manifest");
    dirs.maps = mapsDirWith("maps_route_no_manifest_m", {"beta", "alpha", "gamma"}, std::nullopt);
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string raw;
        auto const stems = getMaps(port, &raw);
        EXPECT_TRUE(hasStatus(raw, "200")) << raw;
        EXPECT_NE(raw.find("application/json"), std::string::npos) << raw;
        ASSERT_TRUE(stems.has_value()) << raw;
        EXPECT_EQ(*stems, (std::vector<std::string>{"alpha", "beta", "gamma"}));
    });
}

TEST(MapsRouteTest, StemsNamedInTheManifestAreMissing) {
    ReplayDirs dirs = replayDirs("maps_route_manifest");
    dirs.maps = mapsDirWith("maps_route_manifest_m", {"beta", "alpha", "gamma", "lab"},
                            std::string("lab\n# test only\ngamma\n"));
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        std::string raw;
        auto const stems = getMaps(port, &raw);
        ASSERT_TRUE(stems.has_value()) << raw;
        EXPECT_EQ(*stems, (std::vector<std::string>{"alpha", "beta"}));
    });
}

TEST(MapsRouteTest, AMissingMapsDirAnswersAnEmptyListWith200) {
    ReplayDirs dirs = replayDirs("maps_route_missing");
    dirs.maps += "/does_not_exist";
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        auto const response = httpRequest(port, "GET", "/maps");
        ASSERT_TRUE(response.has_value());
        EXPECT_TRUE(hasStatus(*response, "200")) << *response;
        EXPECT_EQ(responseBody(response), R"({"maps":[]})");
    });
}

// Smoke: the host tab's flow -- list the maps, read the schema, and every offered
// "maps/<stem>.map.ubd" is a map_path the server domain accepts without warning.
TEST(MapsRouteTest, SmokeEveryListedStemIsAnAcceptedMapPath) {
    ReplayDirs dirs = replayDirs("maps_route_smoke");
    dirs.maps = mapsDirWith("maps_route_smoke_m", {"drop", "ring", "lab"}, std::string("lab\n"));
    withReplayPanel(dirs, nullptr, [&](std::uint16_t port) {
        auto const stems = getMaps(port);
        ASSERT_TRUE(stems.has_value());
        EXPECT_FALSE(stems->empty());
        std::string const schema = responseBody(httpRequest(port, "GET", "/schema"));
        EXPECT_NE(schema.find("\"map_path\""), std::string::npos);
        for (std::string const& stem : *stems) {
            std::string const value = "maps/" + stem + ".map.ubd";
            DomainParseResult const parsed =
                parseGameConfigDomain(ConfigSection::k_server, "map_path = " + value + "\n");
            EXPECT_TRUE(parsed.ok()) << stem;
            EXPECT_TRUE(parsed.warnings.empty()) << stem;
            EXPECT_EQ(parsed.config.map_path, value);
        }
    });
}

// -- Mode rows, help tooltips, per-bar save -----------------------------------

// GET / has no global save control, a `.off-mode` class selector and the `has-help` class
// (config_server.hpp's GET / doc).
TEST(ConfigServerTest, PageHasNoGlobalSaveAndCarriesTheModeAndHelpRowClasses) {
    std::string const config_dir = tempConfigDir("config_server_test_mode_rows");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        EXPECT_EQ(page->find("onclick=\"save()\""), std::string::npos);
        EXPECT_NE(page->find(".off-mode"), std::string::npos);
        EXPECT_NE(page->find("has-help"), std::string::npos);
        EXPECT_TRUE(duplicateIds(*page).empty()) << ::testing::PrintToString(duplicateIds(*page));
    });
}

// The crosshair zoom select follows its label in the markup (config_server.hpp's GET / doc).
TEST(ConfigServerTest, PageCrosshairZoomSelectFollowsItsLabel) {
    std::string const config_dir = tempConfigDir("config_server_test_zoom_label");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::size_t const label = page->find(R"(id="crosshair-zoom-label")");
        std::size_t const select = page->find(R"(id="crosshair-zoom")");
        ASSERT_NE(label, std::string::npos);
        ASSERT_NE(select, std::string::npos);
        EXPECT_LT(label, select);
    });
}

// The model tab's mesh armour control is a checkbox input (config_server.hpp's GET / doc).
TEST(ConfigServerTest, PageModelMeshArmorIsACheckbox) {
    std::string const config_dir = tempConfigDir("config_server_test_mesh_armor_box");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const page = httpRequest(port, "GET", "/");
        ASSERT_TRUE(page.has_value());
        std::size_t const pos = page->find(R"(id="model-mesh-armor")");
        ASSERT_NE(pos, std::string::npos);
        std::string const tag = tagAround(*page, pos);
        EXPECT_TRUE(tag.starts_with("<input")) << tag;
        EXPECT_NE(tag.find(R"(type="checkbox")"), std::string::npos) << tag;
    });
}

// The schema object text for `key`: from its "key" entry up to the next field's.
std::string schemaObjectIn(std::string const& schema, std::string const& key) {
    std::size_t const pos = schema.find("\"key\":\"" + key + "\"");
    if (pos == std::string::npos) return {};
    std::size_t const next = schema.find("\"key\":\"", pos + 1);
    return schema.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
}

// Smoke: the served schema carries each mode-dependent key's modes as fieldAppliesToMode
// decides them, and a default server domain saved under a name reads back unchanged.
TEST(ConfigServerTest, ServedSchemaModesAndServerDomainSaveRoundTrip) {
    std::string const config_dir = tempConfigDir("config_server_test_modes_smoke");
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const schema_response = httpRequest(port, "GET", "/schema");
        ASSERT_TRUE(schema_response.has_value());
        std::string const schema = responseBody(*schema_response);
        for (std::string const key : {"score_limit", "match_limit"}) {
            std::string const object = schemaObjectIn(schema, key);
            ASSERT_FALSE(object.empty()) << key;
            std::string expected = "\"modes\":[";
            bool first = true;
            for (ModeKind const kind : k_all_mode_kinds) {
                if (!fieldAppliesToMode(key, kind)) continue;
                if (!first) expected += ",";
                expected += "\"" + std::string(modeName(kind)) + "\"";
                first = false;
            }
            expected += "]";
            EXPECT_NE(object.find(expected), std::string::npos) << expected << " in " << object;
        }

        std::string const body = serializeGameConfigDomain(ConfigSection::k_server, GameConfig{});
        auto const saved = httpRequest(port, "POST", "/configs/server/smokeorder", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_TRUE(hasStatus(*saved, "200")) << *saved;
        auto const read_back = httpRequest(port, "GET", "/configs/server/smokeorder");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_TRUE(hasStatus(*read_back, "200")) << *read_back;
        EXPECT_EQ(responseBody(*read_back), body);
    });
}

// -- FOV order warning on a game save -------------------------------

// config_server.hpp's POST /configs/<domain>/<name>: a game save whose FOV trio is out of order
// still saves (200) and carries fovOrderWarning's line; the file is written regardless.
TEST(ConfigServerTest, GameSaveWithAnOutOfOrderFovTrioWarnsAndSaves) {
    std::string const config_dir = tempConfigDir("config_server_test_fov_out_of_order");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body = "fov_min_deg = 100\nfov_deg = 90\nfov_max_deg = 80\n";
        auto const saved = httpRequest(port, "POST", "/configs/game/fovbad", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_TRUE(hasStatus(*saved, "200")) << *saved;
        EXPECT_NE(saved->find("saved"), std::string::npos) << *saved;
        std::optional<std::string> const warning = fovOrderWarning(100, 90, 80);
        ASSERT_TRUE(warning.has_value());
        EXPECT_NE(responseBody(*saved).find(*warning), std::string::npos) << *saved;

        auto const read_back = httpRequest(port, "GET", "/configs/game/fovbad");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_TRUE(hasStatus(*read_back, "200")) << *read_back;
        EXPECT_NE(read_back->find("fov_min_deg = 100"), std::string::npos) << *read_back;
    });
}

// An in-order game save carries no FOV order line.
TEST(ConfigServerTest, GameSaveWithAnInOrderFovTrioCarriesNoOrderWarning) {
    std::string const config_dir = tempConfigDir("config_server_test_fov_in_order");
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body = "fov_min_deg = 60\nfov_deg = 90\nfov_max_deg = 110\n";
        auto const saved = httpRequest(port, "POST", "/configs/game/fovgood", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_TRUE(hasStatus(*saved, "200")) << *saved;
        EXPECT_EQ(saved->find("does not hold"), std::string::npos) << *saved;
    });
}

// config_server.hpp's POST /configs/<domain>/<name>: the check runs on the posted game file
// parsed over the defaults, so a missing FOV key counts as its GameConfig default.
TEST(ConfigServerTest, GameSaveFovCheckFillsMissingKeysFromTheDefaults) {
    std::string const config_dir = tempConfigDir("config_server_test_fov_partial");
    GameConfig const defaults;
    int const min = defaults.fov_max_deg + 1;
    std::optional<std::string> const warning =
        fovOrderWarning(min, defaults.fov_deg, defaults.fov_max_deg);
    ASSERT_TRUE(warning.has_value());
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const saved = httpRequest(port, "POST", "/configs/game/fovpartial",
                                       "fov_min_deg = " + std::to_string(min) + "\n");
        ASSERT_TRUE(saved.has_value());
        EXPECT_TRUE(hasStatus(*saved, "200")) << *saved;
        EXPECT_NE(responseBody(*saved).find(*warning), std::string::npos) << *saved;

        auto const in_order =
            httpRequest(port, "POST", "/configs/game/fovpartialok",
                        "fov_deg = " + std::to_string(defaults.fov_min_deg) + "\n");
        ASSERT_TRUE(in_order.has_value());
        EXPECT_TRUE(hasStatus(*in_order, "200")) << *in_order;
        EXPECT_EQ(in_order->find("does not hold"), std::string::npos) << *in_order;
    });
}

// The FOV order line belongs to the game domain only: a save of another domain never carries it.
TEST(ConfigServerTest, NonGameDomainSaveNeverCarriesTheFovOrderWarning) {
    std::string const config_dir = tempConfigDir("config_server_test_fov_other_domain");
    withPanel(config_dir, [&](std::uint16_t port) {
        for (char const* domain : {"input", "graphics", "hud", "loadouts"}) {
            auto const saved =
                httpRequest(port, "POST", std::string("/configs/") + domain + "/fovother", "");
            ASSERT_TRUE(saved.has_value()) << domain;
            EXPECT_TRUE(hasStatus(*saved, "200")) << domain << ": " << *saved;
            EXPECT_EQ(saved->find("fov_min_deg <= fov_deg"), std::string::npos)
                << domain << ": " << *saved;
        }
    });
}

// -- Connection limit warning on a server save -----------------------

// What every connectionLimitWarning line starts with.
constexpr std::string_view k_connection_limit_line = "max_players + max_spectators is over";

// A server save whose places do not fit one session answers 200 with the warning and writes the
// file as sent.
TEST(ConfigServerTest, ServerSaveWithPlacesThatDoNotFitWarnsAndSaves) {
    std::string const config_dir = tempConfigDir("config_server_test_places_over");
    int const spectators = k_max_connections - k_max_players_limit + 1;
    std::string const warning = *connectionLimitWarning(k_max_players_limit, spectators);
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const body = "max_players = " + std::to_string(k_max_players_limit) +
                                 "\nmax_spectators = " + std::to_string(spectators) + "\n";
        auto const saved = httpRequest(port, "POST", "/configs/server/crowd", body);
        ASSERT_TRUE(saved.has_value());
        EXPECT_TRUE(hasStatus(*saved, "200")) << *saved;
        EXPECT_NE(responseBody(*saved).find(warning), std::string::npos) << *saved;

        auto const read_back = httpRequest(port, "GET", "/configs/server/crowd");
        ASSERT_TRUE(read_back.has_value());
        EXPECT_EQ(responseBody(*read_back), body);
    });
}

// A file without max_players is checked against the default player places.
TEST(ConfigServerTest, ServerSavePlacesCheckFillsAMissingKeyFromTheDefaults) {
    std::string const config_dir = tempConfigDir("config_server_test_places_partial");
    int const players = GameConfig{}.max_players;
    int const fitting = k_max_connections - players;
    ASSERT_LT(fitting, k_max_players_limit);
    std::string const warning = *connectionLimitWarning(players, fitting + 1);
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const over = httpRequest(port, "POST", "/configs/server/crowd",
                                      "max_spectators = " + std::to_string(fitting + 1) + "\n");
        ASSERT_TRUE(over.has_value());
        EXPECT_TRUE(hasStatus(*over, "200")) << *over;
        EXPECT_NE(responseBody(*over).find(warning), std::string::npos) << *over;

        auto const fits = httpRequest(port, "POST", "/configs/server/crowdfits",
                                      "max_spectators = " + std::to_string(fitting) + "\n");
        ASSERT_TRUE(fits.has_value());
        EXPECT_TRUE(hasStatus(*fits, "200")) << *fits;
        EXPECT_EQ(fits->find(k_connection_limit_line), std::string::npos) << *fits;
    });
}

// The line belongs to a server save: another domain of a set whose server file does not fit
// saves without it.
TEST(ConfigServerTest, NonServerDomainSaveNeverCarriesTheConnectionLimitWarning) {
    std::string const config_dir = tempConfigDir("config_server_test_places_other_domain");
    std::string const most = std::to_string(k_max_players_limit);
    withPanel(config_dir, [&](std::uint16_t port) {
        auto const server =
            httpRequest(port, "POST", "/configs/server/crowd",
                        "max_players = " + most + "\nmax_spectators = " + most + "\n");
        ASSERT_TRUE(server.has_value());
        ASSERT_NE(server->find(k_connection_limit_line), std::string::npos) << *server;
        for (char const* domain : {"game", "input", "graphics", "hud", "loadouts"}) {
            auto const saved =
                httpRequest(port, "POST", std::string("/configs/") + domain + "/crowd", "");
            ASSERT_TRUE(saved.has_value()) << domain;
            EXPECT_TRUE(hasStatus(*saved, "200")) << domain << ": " << *saved;
            EXPECT_EQ(saved->find(k_connection_limit_line), std::string::npos)
                << domain << ": " << *saved;
        }
    });
}

// -- Requests from other pages -------------------------------------------------------------------

// Every request here succeeds with the panel's own headers (the second half), so a refusal in the
// first half is the headers' doing.
TEST(ConfigServerForeignRequestTest, ForeignRequestsAre403AndDoNothing) {
    struct Case {
        std::string method, target, body;
    };
    // In an order that works when they are answered: the save before its selection, quit last.
    std::vector<Case> const cases = {{"GET", "/", ""},
                                     {"GET", "/configs/input/default", ""},
                                     {"POST", "/configs/input/foreign", "bind_jump = F1, \n"},
                                     {"POST", "/configs/active", "input = foreign\n"},
                                     {"POST", "/start", "local"},
                                     {"POST", "/start", "quit"}};
    std::string const config_dir = seededConfigDir("config_server_test_foreign");
    auto const before = snapshotConfigFiles(config_dir);
    std::optional<ConfigServer> server;
    try {
        server.emplace(0);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::uint16_t const port = server->port();
    std::atomic<int> launches{0};
    std::thread serve_thread([&] {
        server->servePanel(config_dir, [&](StartAction const&) {
            ++launches;
            return "launched (test)";
        });
    });

    for (auto const& [foreign, headers] : foreignHeaders(port)) {
        for (Case const& c : cases) {
            if (HasFailure()) break;
            std::string const what = c.method + " " + c.target + " " + c.body + " with " + foreign;
            auto const refused = httpRequestWithHeaders(port, c.method, c.target, headers, c.body);
            EXPECT_EQ(statusOf(refused), 403) << what;
            EXPECT_EQ(refused.value_or("").find("Access-Control-"), std::string::npos) << what;
            EXPECT_EQ(launches.load(), 0) << what;
            EXPECT_EQ(snapshotConfigFiles(config_dir), before) << what;
            EXPECT_EQ(statusOf(httpRequestWithHeaders(port, "GET", "/configs", ownHeaders(port))),
                      200)
                << "no longer serving after " << what;
        }
    }

    int last_status = 0;
    for (Case const& c : cases) {
        last_status =
            statusOf(httpRequestWithHeaders(port, c.method, c.target, ownHeaders(port), c.body));
        EXPECT_EQ(last_status, 200) << c.method << " " << c.target << " " << c.body;
    }
    if (last_status != 200) (void)httpRequest(port, "POST", "/start", "quit");
    serve_thread.join();
    EXPECT_EQ(launches.load(), 1);
    auto const after = snapshotConfigFiles(config_dir);
    EXPECT_GT(after.size(), before.size()) << "the save wrote a new file";
    EXPECT_EQ(loadGameConfigFromDomains(config_dir).bind_jump.primary, "F1");
}

// The values of every header `name` (lower case) of a response; header names are case-insensitive.
std::vector<std::string> headerValues(std::string const& response, std::string const& name) {
    std::vector<std::string> values;
    std::istringstream head(response.substr(0, response.find("\r\n\r\n")));
    for (std::string line; std::getline(head, line);) {
        if (line.ends_with('\r')) line.pop_back();
        std::size_t const colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = line.substr(0, colon);
        std::ranges::transform(key, key.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::size_t const value = line.find_first_not_of(' ', colon + 1);
        if (key == name) values.push_back(value == std::string::npos ? "" : line.substr(value));
    }
    return values;
}

TEST(ConfigServerTest, EveryAnswerForbidsForeignFramingAndContentSniffing) {
    withPanel(seededConfigDir("config_server_test_frame_headers"), [](std::uint16_t port) {
        struct Case {
            std::string method, target, headers;
            int status;
        };
        std::string const own = ownHeaders(port);
        std::vector<Case> cases = {{"GET", "/", own, 200},
                                   {"GET", "/info?embedded", own, 200},
                                   {"GET", "/editor/", own, 200},
                                   {"GET", "/config", own, 200},
                                   {"GET", "/favicon.ico", own, 204},
                                   {"POST", "/setup/player", own, 400},
                                   {"GET", "/nope", own, 404},
                                   {"GET", "/editor/nope.js", own, 404}};
        for (auto const& [foreign, headers] : foreignHeaders(port)) {
            cases.push_back({"GET", "/", headers, 403});
        }
        for (Case const& c : cases) {
            std::string const what = c.method + " " + c.target + " with " + c.headers;
            auto const response = httpRequestWithHeaders(port, c.method, c.target, c.headers);
            EXPECT_EQ(statusOf(response), c.status) << what;
            EXPECT_EQ(headerValues(response.value_or(""), "x-frame-options"),
                      std::vector<std::string>{"SAMEORIGIN"})
                << what;
            EXPECT_EQ(headerValues(response.value_or(""), "x-content-type-options"),
                      std::vector<std::string>{"nosniff"})
                << what;
        }
    });
}

// The documented limit of the rule: a browser may leave the Origin out of a cross-origin GET.
TEST(ConfigServerForeignRequestTest, AGetWithoutAnOriginIsAnswered) {
    withPanel(seededConfigDir("config_server_test_no_origin"), [](std::uint16_t port) {
        std::string const host = "Host: localhost:" + std::to_string(port) + "\r\n";
        auto const page = httpRequestWithHeaders(port, "GET", "/", host);
        EXPECT_EQ(statusOf(page), 200);
        EXPECT_EQ(page.value_or("").find("Access-Control-"), std::string::npos);
    });
}

// -- What a GET and a player save do to the player's uid -----------------------------------------

std::string const k_stored_uid = "0123456789abcdef";
std::string const k_default_uid = "deadbeefcafef00d";

std::string playerPath(std::string const& config_dir, std::string const& name) {
    return config_dir + "/" + domainFileName(name, ConfigSection::k_player);
}

std::string readText(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void writeText(std::string const& path, std::string const& text) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::vector<std::string> linesOf(std::string const& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

// Selects "alice" in a seeded folder whose default player has a uid of its own; alice's player file
// holds `player_text`, or is missing without one.
void selectAlice(std::string const& config_dir, std::optional<std::string> const& player_text) {
    (void)ensureConfigDir(config_dir);
    writeText(playerPath(config_dir, "default"),
              "player_name = Shipped\nplayer_uid = " + k_default_uid + "\n");
    ASSERT_TRUE(writeActiveSelectionForName(config_dir, "alice"));
    if (player_text) writeText(playerPath(config_dir, "alice"), *player_text);
}

TEST(ConfigServerPlayerUidTest, GetConfigGivesTheStoredUidOnlyAndWritesNothing) {
    struct Case {
        std::string what;
        std::optional<std::string> player_text;
        std::string uid;
    };
    for (Case const& c : std::vector<Case>{
             {"no uid", "player_name = Alice\n", ""},
             {"an empty uid", "player_name = Alice\nplayer_uid = \n", ""},
             {"no player file", std::nullopt, ""},
             {"a uid", "player_name = Alice\nplayer_uid = " + k_stored_uid + "\n", k_stored_uid}}) {
        std::string const config_dir = tempConfigDir("config_server_test_get_config_uid");
        selectAlice(config_dir, c.player_text);
        auto const before = snapshotConfigFiles(config_dir);
        withPanel(config_dir, [&](std::uint16_t port) {
            auto const config = httpRequest(port, "GET", "/config");
            ASSERT_EQ(statusOf(config), 200) << c.what;
            EXPECT_EQ(parseGameConfig(responseBody(config)).player_uid, c.uid) << c.what;
            EXPECT_EQ(responseBody(config).find(k_default_uid), std::string::npos) << c.what;
        });
        EXPECT_EQ(snapshotConfigFiles(config_dir), before) << c.what;
    }
}

// Every GET of the route table, with two states of the selected player: a player file without a
// uid, and no player file.
TEST(ConfigServerPlayerUidTest, NoGetWritesAFileOrStartsAProgram) {
    for (std::optional<std::string> const& player_text :
         {std::optional<std::string>("player_name = Alice\n"), std::optional<std::string>()}) {
        std::string const root = tempConfigDir("config_server_test_gets");
        std::string const config_dir = root + "/configs";
        std::string const maps_dir = root + "/maps";
        std::string const replays_dir = root + "/replays";
        std::string const routes_dir = root + "/routes";
        selectAlice(config_dir, player_text);
        writeText(maps_dir + "/demo_source/demo.json", "{}\n");
        saveMap(flatFloor(), maps_dir + "/floor.map.ubd");
        std::filesystem::create_directories(replays_dir);
        (void)writeReplay(replays_dir, "floor", 1'700'000'000);
        std::filesystem::create_directories(routes_dir);
        std::ofstream(routes_dir + "/r.json") << route::routeToJson(
            viewRoute("floor", 0), route::RouteStands{{-4000, 0, 0}, {4000, 0, 0}}, std::nullopt);

        auto const snapshot = [&root] {
            std::map<std::string, std::string> entries;
            for (auto const& entry : std::filesystem::recursive_directory_iterator(root)) {
                entries[entry.path().string()] =
                    entry.is_directory() ? "" : readText(entry.path().string());
            }
            return entries;
        };
        auto const before = snapshot();

        std::optional<ConfigServer> server;
        try {
            server.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback TCP here: " << e.what();
        }
        std::uint16_t const port = server->port();
        std::atomic<int> launches{0};
        std::thread serve_thread([&] {
            server->servePanel(
                config_dir,
                [&](StartAction const&) {
                    ++launches;
                    return "launched (test)";
                },
                replays_dir, maps_dir, {}, routes_dir, {},
                MapEditorSetup{maps_dir, root + "/no_compiler", root + "/bake.log"});
        });
        std::map<std::string, int> const targets = {
            {"/", 200},
            {"/favicon.ico", 204},
            {"/info", 200},
            {"/config", 200},
            {"/schema", 200},
            {"/configs", 200},
            {"/configs/active", 200},
            {"/configs/player/default", 200},
            {"/configs/player/alice", player_text ? 200 : 404},
            {"/maps", 200},
            {"/crosshairs", 200},
            {"/crosshairs/default", 200},
            {"/crosshair_selectors", 200},
            {"/loadout_tables", 200},
            {"/replays", 200},
            {"/routes", 200},
            {"/setup", 200},
            {"/players", 200},
            {"/model_view.png", 404},
            {"/editor/", 200},
            {"/editor/index.html", 200},
            {"/editor/api/maps", 200},
            {"/editor/api/maps/demo", 200},
            {"/editor/api/bake", 200}};
        for (auto const& [target, status] : targets) {
            EXPECT_EQ(statusOf(httpRequest(port, "GET", target)), status) << target;
            EXPECT_TRUE(snapshot() == before) << target << " changed a file";
        }
        EXPECT_EQ(launches.load(), 0);
        EXPECT_EQ(responseBody(httpRequest(port, "GET", "/editor/api/bake")),
                  R"({"state":"idle"})");
        (void)httpRequest(port, "POST", "/start", "quit");
        serve_thread.join();
    }
}

TEST(ConfigServerPlayerUidTest, APlayerSaveWithoutAUidKeepsTheStoredOneAsLastLine) {
    std::string const config_dir = tempConfigDir("config_server_test_uid_kept");
    std::string const stored = "player_name = Alice\nplayer_uid = " + k_stored_uid + "\n";
    std::string const uid_line = "player_uid = " + k_stored_uid;
    std::string const name_line = "player_name = Bob";
    std::string const color_line = "player_color = #102030";
    std::vector<std::pair<std::string, std::vector<std::string>>> const cases = {
        {name_line + "\n" + color_line + "\n", {name_line, color_line, uid_line}},
        {name_line + "\n" + color_line, {name_line, color_line, uid_line}},
        {"player_uid = \n" + name_line + "\n", {name_line, uid_line}},
        {name_line + "\nplayer_uid =\n" + color_line + "\n", {name_line, color_line, uid_line}},
        {name_line + "\nplayer_uid = ", {name_line, uid_line}},
        {"player_uid = \n" + name_line + "\nplayer_uid = \n", {name_line, uid_line}}};
    selectAlice(config_dir, stored);
    withPanel(config_dir, [&](std::uint16_t port) {
        for (auto const& [body, expected] : cases) {
            writeText(playerPath(config_dir, "alice"), stored);
            EXPECT_EQ(statusOf(httpRequest(port, "POST", "/configs/player/alice", body)), 200)
                << body;
            EXPECT_EQ(linesOf(readText(playerPath(config_dir, "alice"))), expected) << body;
            GameConfig const saved = loadGameConfigNamedSet(config_dir, "alice");
            EXPECT_EQ(saved.player_uid, k_stored_uid) << body;
            EXPECT_EQ(saved.player_name, "Bob") << body;
        }
    });
}

TEST(ConfigServerPlayerUidTest, TheLastOfSeveralUidLinesCounts) {
    std::string const config_dir = tempConfigDir("config_server_test_uid_last_counts");
    std::string const stored = "player_name = Alice\nplayer_uid = " + k_stored_uid + "\n";
    std::string const sent = "player_uid = fedcba9876543210\n";
    std::string const ends_empty = sent + "player_name = Bob\nplayer_uid = \n";
    std::string const ends_filled = "player_uid = \nplayer_name = Bob\n" + sent;
    selectAlice(config_dir, stored);
    withPanel(config_dir, [&](std::uint16_t port) {
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/configs/player/alice", ends_empty)), 200);
        EXPECT_EQ(readText(playerPath(config_dir, "alice")),
                  "player_name = Bob\nplayer_uid = " + k_stored_uid + "\n");

        writeText(playerPath(config_dir, "alice"), stored);
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/configs/player/alice", ends_filled)), 200);
        EXPECT_EQ(readText(playerPath(config_dir, "alice")), ends_filled);
    });
}

TEST(ConfigServerPlayerUidTest, AnEmptyUidLineIsDroppedWhateverWhitespaceSurroundsItsKey) {
    std::string const config_dir = tempConfigDir("config_server_test_uid_whitespace");
    std::string const stored = "player_name = Alice\nplayer_uid = " + k_stored_uid + "\n";
    selectAlice(config_dir, stored);
    withPanel(config_dir, [&](std::uint16_t port) {
        for (std::string const uid_line : {"  player_uid  =", "\tplayer_uid\t=", "\rplayer_uid\r=",
                                           " \t\rplayer_uid \t\r= \r"}) {
            std::string const what = ::testing::PrintToString(uid_line);
            writeText(playerPath(config_dir, "alice"), stored);
            std::string const body = uid_line + "\nplayer_name = Bob\n";
            EXPECT_EQ(statusOf(httpRequest(port, "POST", "/configs/player/alice", body)), 200)
                << what;
            EXPECT_EQ(readText(playerPath(config_dir, "alice")),
                      "player_name = Bob\nplayer_uid = " + k_stored_uid + "\n")
                << what;
        }
    });
}

TEST(ConfigServerPlayerUidTest, APlayerSaveIsOtherwiseTheBodyByteForByte) {
    std::string const alice = "player_name = Alice\n";
    std::string const stored = alice + "player_uid = " + k_stored_uid + "\n";
    std::string const with_uid = "# mine\n player_uid=fedcba9876543210 \n\nplayer_name = Bob";
    struct Case {
        std::string what;
        std::optional<std::string> file;
        std::string body;
    };
    std::vector<Case> const cases = {
        {"a uid over a stored one", stored, with_uid},
        {"a uid over none", alice, with_uid},
        {"a uid into a new file", std::nullopt, with_uid},
        {"no uid, new file", std::nullopt, "# mine\nplayer_name = Bob"},
        {"empty uid, new file", std::nullopt, "player_uid = \nplayer_name = Bob\n"},
        {"no uid, none stored", alice, "# mine\nplayer_name = Bob"},
        {"empty uid, none stored", alice, "player_uid = \nplayer_name = Bob\n"},
        {"no uid, an empty one stored", alice + "player_uid = \n", "player_name = Bob\n"}};
    std::string const config_dir = tempConfigDir("config_server_test_uid_verbatim");
    selectAlice(config_dir, std::nullopt);
    withPanel(config_dir, [&](std::uint16_t port) {
        for (Case const& c : cases) {
            std::filesystem::remove(playerPath(config_dir, "alice"));
            if (c.file) writeText(playerPath(config_dir, "alice"), *c.file);
            EXPECT_EQ(statusOf(httpRequest(port, "POST", "/configs/player/alice", c.body)), 200)
                << c.what;
            EXPECT_EQ(readText(playerPath(config_dir, "alice")), c.body) << c.what;
        }
    });
}

TEST(ConfigServerPlayerUidTest, ARefusedPlayerSaveLeavesTheFileUnchanged) {
    std::string const config_dir = tempConfigDir("config_server_test_uid_refused");
    selectAlice(config_dir, "player_name = Alice\nplayer_uid = " + k_stored_uid + "\n");
    auto const before = snapshotConfigFiles(config_dir);
    withPanel(config_dir, [&](std::uint16_t port) {
        std::string const foreign_key = "player_name = Bob\nbind_jump = F1\n";
        for (std::string const uid : {"", "player_uid = \n", "player_uid = fedcba9876543210\n"}) {
            EXPECT_EQ(
                statusOf(httpRequest(port, "POST", "/configs/player/alice", foreign_key + uid)),
                400)
                << uid;
            EXPECT_EQ(snapshotConfigFiles(config_dir), before) << uid;
        }
    });
}

TEST(ConfigServerPlayerUidTest, TheSetupRoutesKeepAStoredUid) {
    std::string const config_dir = tempConfigDir("config_server_test_uid_setup");
    std::string const stored = "player_name = Alice\nplayer_uid = " + k_stored_uid + "\n";
    selectAlice(config_dir, stored);
    withPanel(config_dir, [&](std::uint16_t port) {
        // A second Alice gets a set of her own; selecting the first one back rewrites nothing.
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/player", k_player_body)), 200);
        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/players/select", "alice")), 200);
        EXPECT_EQ(readText(playerPath(config_dir, "alice")), stored);

        ASSERT_EQ(statusOf(httpRequest(port, "POST", "/setup/finish", "skip")), 200);
    });
    GameConfig const skipped = loadGameConfigNamedSet(config_dir, "alice");
    EXPECT_TRUE(skipped.tutorial_completed);
    EXPECT_EQ(skipped.player_uid, k_stored_uid);
}

}  // namespace
}  // namespace unbound
