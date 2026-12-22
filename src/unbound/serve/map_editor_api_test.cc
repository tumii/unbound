/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/map_editor_api.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/serve/config_server.hpp"
#include "src/unbound/serve/http_test_client.hpp"
#include "src/unbound/serve/json_text.hpp"

// The browser map editor's HTTP endpoints against temporary map sources: static files, list, open,
// save and bake, first without a socket, then through a running ConfigServer.
namespace unbound {
namespace {

namespace fs = std::filesystem;

constexpr std::size_t k_small_request_bytes = std::size_t{128} * 1024;

void writeFile(fs::path const& path, std::string const& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << bytes;
}

std::string readFile(fs::path const& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Everything below `dir`: relative path to bytes, a folder as "<path>/" with no bytes.
std::map<std::string, std::string> tree(fs::path const& dir) {
    std::map<std::string, std::string> entries;
    for (fs::directory_entry const& entry : fs::recursive_directory_iterator(dir)) {
        std::string const name = entry.path().lexically_relative(dir).generic_string();
        if (entry.is_directory()) {
            entries[name + "/"] = "";
        } else {
            entries[name] = readFile(entry.path());
        }
    }
    return entries;
}

bool holdsTemporaryFile(fs::path const& dir) {
    auto const entries = tree(dir);
    return std::ranges::any_of(entries, [](auto const& entry) {
        return entry.first.find(".unbound-tmp") != std::string::npos;
    });
}

using Files = std::vector<std::pair<std::string, std::string>>;

std::string frame(std::string const& name, std::string const& bytes) {
    return std::to_string(bytes.size()) + " " + name + "\n" + bytes;
}

std::string frames(Files const& files) {
    std::string body;
    for (auto const& [name, bytes] : files) body += frame(name, bytes);
    return body;
}

// The files of a frame body in their order; nullopt when it is malformed.
std::optional<Files> parseFrames(std::string const& body) {
    Files files;
    std::size_t at = 0;
    while (at < body.size()) {
        std::size_t const line_end = body.find('\n', at);
        if (line_end == std::string::npos) return std::nullopt;
        std::string const line = body.substr(at, line_end - at);
        std::size_t const space = line.find(' ');
        if (space == std::string::npos || space == 0 ||
            line.find_first_not_of("0123456789") != space) {
            return std::nullopt;
        }
        std::size_t const count = std::stoull(line.substr(0, space));
        if (count > body.size() - line_end - 1) return std::nullopt;
        files.emplace_back(line.substr(space + 1), body.substr(line_end + 1, count));
        at = line_end + 1 + count;
    }
    return files;
}

// The text a JSON string literal at the start of `json` stands for; nullopt when it is not valid
// JSON (a raw control byte, an unknown escape, no closing quote). \u escapes above 0xFF are not
// needed here and count as invalid. `rest`, when given, receives what follows the literal.
std::optional<std::string> parseJsonString(std::string_view json, std::string* rest = nullptr) {
    std::map<char, char> const simple = {{'"', '"'},  {'\\', '\\'}, {'/', '/'},  {'b', '\b'},
                                         {'f', '\f'}, {'n', '\n'},  {'r', '\r'}, {'t', '\t'}};
    if (!json.starts_with('"')) return std::nullopt;
    std::string text;
    for (std::size_t i = 1; i < json.size(); ++i) {
        char const c = json[i];
        if (c == '"') {
            if (rest != nullptr) *rest = json.substr(i + 1);
            return text;
        }
        if (static_cast<unsigned char>(c) < 0x20) return std::nullopt;
        if (c != '\\') {
            text += c;
            continue;
        }
        if (++i >= json.size()) return std::nullopt;
        if (auto const it = simple.find(json[i]); it != simple.end()) {
            text += it->second;
            continue;
        }
        std::string const hex(json.substr(i + 1, 4));
        if (json[i] != 'u' || hex.size() != 4 || !hex.starts_with("00") ||
            hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
            return std::nullopt;
        }
        text += static_cast<char>(std::stoi(hex, nullptr, 16));
        i += 4;
    }
    return std::nullopt;
}

struct FinishedBake {
    std::string name;
    int exit_code = 0;
    std::string tail;
};

// The fields of a `{"state":"done",...}` body; nullopt for any other body.
std::optional<FinishedBake> parseFinishedBake(std::string const& body) {
    std::string const head = R"({"state":"done","name":)";
    std::string const exit_key = R"(,"exitCode":)";
    std::string const tail_key = R"(,"tail":)";
    if (!body.starts_with(head)) return std::nullopt;
    std::string rest;
    auto const name = parseJsonString(std::string_view(body).substr(head.size()), &rest);
    if (!name || !rest.starts_with(exit_key)) return std::nullopt;
    std::size_t const tail_at = rest.find(tail_key);
    if (tail_at == std::string::npos) return std::nullopt;
    int const exit_code = std::stoi(rest.substr(exit_key.size(), tail_at - exit_key.size()));
    std::string end;
    auto const tail =
        parseJsonString(std::string_view(rest).substr(tail_at + tail_key.size()), &end);
    if (!tail || end != "}") return std::nullopt;
    return FinishedBake{*name, exit_code, *tail};
}

// Polls `done` for up to 10 s.
bool eventually(std::function<bool()> const& done) {
    auto const deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!done()) {
        if (std::chrono::steady_clock::now() > deadline) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

bool hasStatus(EditorReply const& reply, std::string_view code) {
    return std::string_view(reply.status).starts_with(std::string(code) + " ");
}

void expectError(EditorReply const& reply, std::string_view code, std::string const& what) {
    EXPECT_TRUE(hasStatus(reply, code)) << what << ": " << reply.status << " " << reply.body;
    EXPECT_STREQ(reply.content_type, "application/json") << what;
    std::string const head = R"({"error":)";
    ASSERT_TRUE(reply.body.starts_with(head)) << what << ": " << reply.body;
    std::string rest;
    EXPECT_TRUE(parseJsonString(std::string_view(reply.body).substr(head.size()), &rest)) << what;
    EXPECT_EQ(rest, "}") << what;
}

void expectJson(EditorReply const& reply, std::string const& body) {
    EXPECT_TRUE(hasStatus(reply, "200")) << reply.status;
    EXPECT_STREQ(reply.content_type, "application/json");
    EXPECT_EQ(reply.body, body);
}

// An empty folder of its own per test, with `maps/` as the maps_dir and a shell script in the place
// of map_compile.
class MapEditorApiTest : public ::testing::Test {
   protected:
    void SetUp() override {
        m_root = fs::path(::testing::TempDir()) /
                 (std::string("map_editor_") +
                  ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(m_root);
        m_maps = m_root / "maps";
        fs::create_directories(m_maps);
        m_setup = {m_maps.string(), (m_root / "compile.sh").string(),
                   (m_root / "bake.log").string()};
    }

    fs::path source(std::string const& name) const { return m_maps / (name + "_source"); }

    void addSource(std::string const& name) const {
        writeFile(source(name) / (name + ".json"), "{\"map\":\"" + name + "\"}\n");
    }

    void setCompileScript(std::string const& script) const {
        writeFile(m_setup.map_compile, "#!/bin/sh\n" + script);
        fs::permissions(m_setup.map_compile, fs::perms::owner_all);
    }

    // Shell text that waits until openGate(), giving up after about 20 s.
    std::string waitForGate() const {
        return "i=0; while [ ! -e '" + (m_root / "gate").string() +
               "' ] && [ $i -lt 400 ]; do sleep 0.05; i=$((i+1)); done\n";
    }
    void openGate() const { writeFile(m_root / "gate", ""); }

    static std::optional<FinishedBake> waitForBake(MapEditorApi& api) {
        std::optional<FinishedBake> finished;
        eventually([&] {
            finished = parseFinishedBake(api.handle("GET", "/editor/api/bake", "").body);
            return finished.has_value();
        });
        return finished;
    }

    fs::path m_root;
    fs::path m_maps;
    MapEditorSetup m_setup;
};

// -- jsonString ----------------------------------------------------------------------------------

TEST(JsonStringTest, PlainTextIsOnlyQuoted) {
    EXPECT_EQ(jsonString(""), "\"\"");
    EXPECT_EQ(jsonString("plain text, 1/2"), "\"plain text, 1/2\"");
    EXPECT_EQ(jsonString("N\xC2\xB7s"), "\"N\xC2\xB7s\"");
}

TEST(JsonStringTest, QuotesBackslashesAndControlBytesReadBackFromValidJson) {
    std::string every_control;
    for (char c = 0; c < 0x20; ++c) every_control += c;
    for (std::string const& text :
         {std::string("say \"hi\""), std::string("a\\b"), std::string("a\nb"), every_control}) {
        std::string rest;
        auto const parsed = parseJsonString(jsonString(text), &rest);
        ASSERT_TRUE(parsed.has_value()) << jsonString(text);
        EXPECT_EQ(*parsed, text);
        EXPECT_EQ(rest, "");
    }
}

// -- Setup and pure functions --------------------------------------------------------------------

TEST_F(MapEditorApiTest, DefaultSetupInARepoCheckoutBakesWithBazel) {
    writeFile(m_root / "MODULE.bazel", "");
    MapEditorSetup const made = defaultMapEditorSetup(m_root.string(), "/run/maps", "/exe", "/log");
    EXPECT_EQ(made.maps_dir, m_root.string() + "/maps");
    EXPECT_EQ(made.map_compile, "");
    EXPECT_EQ(made.bake_log, "/log");
}

TEST_F(MapEditorApiTest, DefaultSetupElsewhereBakesWithTheProgramBesideTheExecutable) {
    fs::path const neither = m_root / "neither";
    fs::create_directories(neither);
    fs::path const only_module = m_root / "only_module";
    writeFile(only_module / "MODULE.bazel", "");
    fs::path const only_maps = m_root / "only_maps";
    fs::create_directories(only_maps / "maps");
    fs::path const module_is_a_folder = m_root / "module_is_a_folder";
    fs::create_directories(module_is_a_folder / "MODULE.bazel");
    fs::create_directories(module_is_a_folder / "maps");
    fs::path const maps_is_a_file = m_root / "maps_is_a_file";
    writeFile(maps_is_a_file / "MODULE.bazel", "");
    writeFile(maps_is_a_file / "maps", "");

    for (fs::path const& dir :
         {neither, only_module, only_maps, module_is_a_folder, maps_is_a_file}) {
        MapEditorSetup const made =
            defaultMapEditorSetup(dir.string(), "/run/maps", "/exe", "/log");
        EXPECT_EQ(made.maps_dir, "/run/maps") << dir;
        EXPECT_EQ(made.map_compile, "/exe/map_compile") << dir;
        EXPECT_EQ(made.bake_log, "/log") << dir;
    }
}

TEST_F(MapEditorApiTest, DefaultSetupAddsASlashAlsoAfterAFolderEndingInOne) {
    std::string const checkout = (m_root / "checkout").string() + "/";
    writeFile(checkout + "MODULE.bazel", "");
    fs::create_directories(checkout + "maps");
    MapEditorSetup const repo = defaultMapEditorSetup(checkout, "/run/maps/", "/exe/", "/log");
    EXPECT_EQ(repo.maps_dir, checkout + "/maps");
    EXPECT_EQ(repo.map_compile, "");

    std::string const elsewhere = (m_root / "elsewhere").string() + "/";
    fs::create_directories(elsewhere);
    MapEditorSetup const shipped = defaultMapEditorSetup(elsewhere, "/run/maps/", "/exe/", "/log");
    EXPECT_EQ(shipped.maps_dir, "/run/maps/");
    EXPECT_EQ(shipped.map_compile, "/exe//map_compile");
}

TEST(MapEditorBakeCommandTest, WithoutAProgramItIsABazelBuildOfTheMap) {
    BakeCommand const command = bakeCommand({"/m", "", "/log"}, "ridge_2", "ridge_2.json");
    EXPECT_EQ(command.exe, "bazel");
    EXPECT_EQ(command.args, (std::vector<std::string>{"build", "//maps:ridge_2"}));
}

TEST(MapEditorBakeCommandTest, WithAProgramItCompilesTheManifestToTheMapFile) {
    BakeCommand const command = bakeCommand({"/m", "/exe/map_compile", "/log"}, "ridge", "x.json");
    EXPECT_EQ(command.exe, "/exe/map_compile");
    EXPECT_EQ(command.args,
              (std::vector<std::string>{"/m/ridge_source/x.json", "/m/ridge.map.ubd"}));
}

TEST(MapEditorTargetTest, OnlyTargetsBelowEditorBelongToTheApi) {
    for (char const* target : {"/editor/", "/editor/x.js", "/editor/api/maps/x"}) {
        EXPECT_TRUE(isMapEditorTarget(target)) << target;
    }
    for (char const* target : {"/editor", "/editorx", "/", "", "/x/editor/"}) {
        EXPECT_FALSE(isMapEditorTarget(target)) << target;
    }
}

TEST(MapEditorTargetTest, OnlyAMapSaveGetsTheLargeBodyCap) {
    std::size_t const other = 1000;
    EXPECT_EQ(mapEditorBodyCap("PUT", "/editor/api/maps/x", other), k_max_map_save_bytes);
    EXPECT_EQ(mapEditorBodyCap("GET", "/editor/api/maps/x", other), other);
    EXPECT_EQ(mapEditorBodyCap("POST", "/editor/api/maps/x", other), other);
    for (char const* target :
         {"/editor/api/maps", "/editor/api/bake/x", "/editor/", "/editor", "/editorx", "/"}) {
        EXPECT_EQ(mapEditorBodyCap("PUT", target, other), other) << target;
    }
}

// -- Static files --------------------------------------------------------------------------------

TEST_F(MapEditorApiTest, EveryEditorFileIsServedVerbatimWithItsType) {
    MapEditorApi api(m_setup);
    int scripts = 0;
    for (fs::directory_entry const& entry : fs::directory_iterator("maps/tools/editor")) {
        std::string const name = entry.path().filename().string();
        EditorReply const reply = api.handle("GET", "/editor/" + name, "");
        EXPECT_TRUE(hasStatus(reply, "200")) << name << ": " << reply.status;
        bool const is_script = name.ends_with(".js");
        EXPECT_STREQ(reply.content_type,
                     is_script ? "text/javascript; charset=utf-8" : "text/html; charset=utf-8")
            << name;
        EXPECT_TRUE(reply.body == readFile(entry.path())) << name;
        if (is_script) ++scripts;
    }
    EXPECT_GT(scripts, 0);
}

TEST_F(MapEditorApiTest, TheRootIsTheIndexPageAndAQueryIsIgnored) {
    MapEditorApi api(m_setup);
    EditorReply const index = api.handle("GET", "/editor/index.html", "");
    ASSERT_TRUE(hasStatus(index, "200"));
    for (char const* target : {"/editor/", "/editor/?x=1", "/editor/index.html?x=1"}) {
        EditorReply const reply = api.handle("GET", target, "");
        EXPECT_TRUE(hasStatus(reply, "200")) << target;
        EXPECT_STREQ(reply.content_type, "text/html; charset=utf-8") << target;
        EXPECT_TRUE(reply.body == index.body) << target;
    }
}

TEST_F(MapEditorApiTest, EveryScriptTheIndexNamesIsServed) {
    MapEditorApi api(m_setup);
    std::string const page = api.handle("GET", "/editor/", "").body;
    std::string const key = "<script src=\"";
    int count = 0;
    for (std::size_t at = page.find(key); at != std::string::npos; at = page.find(key, at + 1)) {
        std::size_t const start = at + key.size();
        std::string const name = page.substr(start, page.find('"', start) - start);
        EditorReply const reply = api.handle("GET", "/editor/" + name, "");
        EXPECT_TRUE(hasStatus(reply, "200")) << name;
        EXPECT_STREQ(reply.content_type, "text/javascript; charset=utf-8") << name;
        ++count;
    }
    EXPECT_GT(count, 0);
}

TEST_F(MapEditorApiTest, UnknownPathsAreNotFound) {
    MapEditorApi api(m_setup);
    for (char const* target :
         {"/editor/nope.js", "/editor/../index.html", "/editor/../maps", "/editor/x/index.html",
          "/editor/api", "/editor/api/", "/editor/api/nope", "/editor/api/bake/"}) {
        expectError(api.handle("GET", target, ""), "404", target);
    }
}

// -- Methods and map names -----------------------------------------------------------------------

TEST_F(MapEditorApiTest, AKnownPathWithAnotherMethodIsNotAllowed) {
    MapEditorApi api(m_setup);
    // The maps named here do not exist: the method is what is wrong.
    std::vector<std::pair<char const*, char const*>> const requests = {
        {"POST", "/editor/"},
        {"PUT", "/editor/index.html"},
        {"POST", "/editor/api/maps"},
        {"PUT", "/editor/api/maps"},
        {"POST", "/editor/api/maps/nope"},
        {"DELETE", "/editor/api/maps/nope"},
        {"OPTIONS", "/editor/api/maps/nope"},
        {"POST", "/editor/api/bake"},
        {"GET", "/editor/api/bake/nope"},
        {"PUT", "/editor/api/bake/nope"},
    };
    for (auto const& [method, target] : requests) {
        expectError(api.handle(method, target, ""), "405", std::string(method) + " " + target);
    }
}

TEST_F(MapEditorApiTest, AnInvalidMapNameIsNotFoundAndWritesNothing) {
    MapEditorApi api(m_setup);
    setCompileScript("exit 0\n");
    for (std::string const name : {"Upper", "a-b", "a.b", "a%20b", "../x", "a/b", "a;b"}) {
        addSource(name);
        auto const before = tree(m_maps);
        expectError(api.handle("GET", "/editor/api/maps/" + name, ""), "404", "open " + name);
        expectError(api.handle("PUT", "/editor/api/maps/" + name, frame(name + ".json", "{}")),
                    "404", "save " + name);
        expectError(api.handle("POST", "/editor/api/bake/" + name, ""), "404", "bake " + name);
        EXPECT_EQ(tree(m_maps), before) << name;
    }
    expectJson(api.handle("GET", "/editor/api/bake", ""), R"({"state":"idle"})");
}

// -- List ----------------------------------------------------------------------------------------

TEST_F(MapEditorApiTest, ListHoldsTheMapSourcesSortedByName) {
    for (char const* name : {"ridge", "alp", "ridge_2"}) addSource(name);
    MapEditorApi api(m_setup);
    expectJson(api.handle("GET", "/editor/api/maps", ""), R"({"maps":["alp","ridge","ridge_2"]})");
    expectJson(api.handle("GET", "/editor/api/maps?x=1", ""),
               R"({"maps":["alp","ridge","ridge_2"]})");
}

TEST_F(MapEditorApiTest, ListLeavesOutWhatIsNoMapSource) {
    writeFile(m_maps / "plain" / "plain.json", "{}");
    writeFile(m_maps / "file_source", "{}");
    writeFile(source("no_manifest") / "layer.png", "x");
    writeFile(source("only_editor") / "editor.json", "{}");
    writeFile(source("nested_only") / "sub" / "nested_only.json", "{}");
    addSource("two");
    writeFile(source("two") / "other.json", "{}");
    addSource("Upper");
    addSource("good");
    MapEditorApi api(m_setup);
    expectJson(api.handle("GET", "/editor/api/maps", ""), R"({"maps":["good"]})");
    for (std::string const name :
         {"plain", "file", "no_manifest", "only_editor", "nested_only", "two", "missing"}) {
        expectError(api.handle("GET", "/editor/api/maps/" + name, ""), "404", name);
    }
}

TEST_F(MapEditorApiTest, EditorJsonNestedJsonAndAJsonFolderAreNoSecondManifest) {
    addSource("good");
    writeFile(source("good") / "editor.json", "{}");
    writeFile(source("good") / "sub" / "other.json", "{}");
    fs::create_directories(source("good") / "folder.json");
    MapEditorApi api(m_setup);
    expectJson(api.handle("GET", "/editor/api/maps", ""), R"({"maps":["good"]})");
}

TEST_F(MapEditorApiTest, AMissingMapsFolderListsNothingUntilItAppears) {
    fs::remove_all(m_maps);
    MapEditorApi api(m_setup);
    expectJson(api.handle("GET", "/editor/api/maps", ""), R"({"maps":[]})");
    addSource("late");
    expectJson(api.handle("GET", "/editor/api/maps", ""), R"({"maps":["late"]})");
}

// -- Open ----------------------------------------------------------------------------------------

TEST_F(MapEditorApiTest, OpenSendsTheFoldersExactBytesSortedByName) {
    // The manifest may have any name.
    Files const files = {{"B upper.txt", "spaces in the name"},
                         {"a-b.bin", std::string("\0\n12 fake.txt\n\0\r\n\xFF", 19)},
                         {"a/deep/z.bin", std::string(5000, '\n')},
                         {"empty.txt", ""},
                         {"level.json", "{}\n"}};
    for (auto const& [name, bytes] : files) writeFile(source("demo") / name, bytes);
    writeFile(source("demo") / "__pycache__" / "gen.pyc", "x");
    writeFile(source("demo") / "a" / "__pycache__" / "gen.pyc", "x");

    MapEditorApi api(m_setup);
    EditorReply const reply = api.handle("GET", "/editor/api/maps/demo", "");
    EXPECT_TRUE(hasStatus(reply, "200")) << reply.status;
    EXPECT_STREQ(reply.content_type, "application/octet-stream");
    auto const parsed = parseFrames(reply.body);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(*parsed, files);
}

TEST_F(MapEditorApiTest, OpenOfASourceWithAnUnreadableFileIsAServerError) {
    addSource("demo");
    fs::path const locked = source("demo") / "locked.png";
    writeFile(locked, "x");
    fs::permissions(locked, fs::perms::none);
    if (std::ifstream(locked).is_open()) GTEST_SKIP() << "this user reads any file";
    MapEditorApi api(m_setup);
    expectError(api.handle("GET", "/editor/api/maps/demo", ""), "500", "open");
}

// -- Save ----------------------------------------------------------------------------------------

TEST_F(MapEditorApiTest, SavingAnOpenedSourceBackChangesNothing) {
    addSource("demo");
    writeFile(source("demo") / "layers" / "0.png", std::string("\x89PNG\r\n\0\n", 8));
    writeFile(source("demo") / "empty.txt", "");
    auto const before = tree(m_maps);
    MapEditorApi api(m_setup);
    std::string const body = api.handle("GET", "/editor/api/maps/demo", "").body;
    expectJson(api.handle("PUT", "/editor/api/maps/demo", body),
               R"({"written":3,"dir":"maps/demo_source"})");
    EXPECT_EQ(tree(m_maps), before);
}

TEST_F(MapEditorApiTest, SavingANewMapCreatesItsFolderAndSubfolders) {
    MapEditorApi api(m_setup);
    std::string const body = frames({{"fresh.json", "{}"},
                                     {"editor.json", "{\"grid\":1}"},
                                     {"sub/deep/more notes.json", std::string("\0\n", 2)}});
    expectJson(api.handle("PUT", "/editor/api/maps/fresh", body),
               R"({"written":3,"dir":"maps/fresh_source"})");
    std::map<std::string, std::string> const expected = {
        {"editor.json", "{\"grid\":1}"},
        {"fresh.json", "{}"},
        {"sub/", ""},
        {"sub/deep/", ""},
        {"sub/deep/more notes.json", std::string("\0\n", 2)}};
    EXPECT_EQ(tree(source("fresh")), expected);
    expectJson(api.handle("GET", "/editor/api/maps", ""), R"({"maps":["fresh"]})");
}

TEST_F(MapEditorApiTest, SaveReplacesTheNamedFilesAndKeepsTheOthers) {
    addSource("demo");
    writeFile(source("demo") / "gen_demo.py", "print()");
    writeFile(source("demo") / "layer.png", "a much longer old layer");
    fs::perms const odd = fs::perms::owner_all;
    fs::permissions(source("demo") / "layer.png", odd);
    MapEditorApi api(m_setup);
    EditorReply const reply = api.handle(
        "PUT", "/editor/api/maps/demo", frames({{"demo.json", "{\"v\":2}"}, {"layer.png", "new"}}));
    EXPECT_TRUE(hasStatus(reply, "200")) << reply.body;
    std::map<std::string, std::string> const expected = {
        {"demo.json", "{\"v\":2}"}, {"gen_demo.py", "print()"}, {"layer.png", "new"}};
    EXPECT_EQ(tree(source("demo")), expected);
    EXPECT_EQ(fs::status(source("demo") / "layer.png").permissions(), odd);
}

TEST_F(MapEditorApiTest, ARefusedSaveWritesNothing) {
    addSource("demo");
    writeFile(source("demo") / "layer.png", "old");
    // A valid manifest first, so the rest of the body is the only reason to refuse.
    auto const with_manifest = [](std::string const& map, std::string const& rest) {
        return frame(map + ".json", "{\"v\":2}") + rest;
    };
    std::vector<std::pair<std::string, std::string>> const bad = {
        {"truncated bytes", "5 layer.png\nabc"},
        {"no bytes at all", "5 layer.png\n"},
        {"count that overflows", "99999999999999999999999999 layer.png\nabc"},
        {"missing count", " layer.png\nabc"},
        {"only a name", "layer.png\nabc"},
        {"only a count", "3\nabc"},
        {"non-numeric count", "three layer.png\nabc"},
        {"negative count", "-3 layer.png\nabc"},
        {"signed count", "+3 layer.png\nabc"},
        {"hexadecimal count", "0x3 layer.png\nabc"},
        {"no line end", "3 layer.png"},
        {"bytes after the last file", "3 layer.png\nabcd"},
        {"line end between files", "3 layer.png\nabc\n3 b.png\nabc"},
        {"repeated name", frame("a.png", "1") + frame("a.png", "1")},
        {"empty name", frame("", "x")},
        {"dot", frame(".", "x")},
        {"dot dot", frame("..", "x")},
        {"parent folder", frame("../x.png", "x")},
        {"parent folder inside", frame("a/../x.png", "x")},
        {"dot component", frame("./x.png", "x")},
        {"absolute name", frame("/x.png", "x")},
        {"trailing slash", frame("a/", "x")},
        {"doubled slash", frame("a//x.png", "x")},
        {"backslash", frame("a\\x.png", "x")},
        {"colon", frame("c:x.png", "x")},
        {"control byte", frame("a\x01.png", "x")},
        {"tab", frame("a\t.png", "x")},
        {"NUL", frame(std::string("a\0.png", 6), "x")},
        {"second manifest", frame("other.json", "{}")},
    };
    MapEditorApi api(m_setup);
    auto const before = tree(m_root);
    for (std::string const map : {"demo", "fresh"}) {
        for (auto const& [what, rest] : bad) {
            expectError(api.handle("PUT", "/editor/api/maps/" + map, with_manifest(map, rest)),
                        "400", map + ": " + what);
            EXPECT_EQ(tree(m_root), before) << map << ": " << what;
        }
        std::vector<std::pair<std::string, std::string>> const no_manifest = {
            {"empty body", ""},
            {"no manifest", frame("layer.png", "x")},
            {"only editor.json", frame("editor.json", "{}")},
            {"manifest of another name", frame("other.json", "{}")},
            {"nested manifest", frame("sub/" + map + ".json", "{}")},
        };
        for (auto const& [what, body] : no_manifest) {
            expectError(api.handle("PUT", "/editor/api/maps/" + map, body), "400",
                        map + ": " + what);
            EXPECT_EQ(tree(m_root), before) << map << ": " << what;
        }
    }
}

TEST_F(MapEditorApiTest, ASaveIntoAFolderWithAnotherManifestIsRefusedAndNamesTheFirst) {
    // Each folder's files, the first foreign manifest by name in front.
    std::map<std::string, std::vector<std::string>> const folders = {
        {"alone", {"level.json", "editor.json"}},
        {"beside", {"level.json", "beside.json"}},
        {"several", {"level.json", "other.json", "several.json"}}};
    for (auto const& [map, files] : folders) {
        for (std::string const& file : files) writeFile(source(map) / file, "{\"v\":1}");
    }
    MapEditorApi api(m_setup);
    auto const before = tree(m_root);
    for (auto const& [map, files] : folders) {
        EditorReply const reply = api.handle(
            "PUT", "/editor/api/maps/" + map,
            frames({{map + ".json", "{\"v\":2}"}, {"layer.png", "x"}, {"sub/b.png", "x"}}));
        expectError(reply, "400", map);
        EXPECT_NE(reply.body.find(files.front()), std::string::npos) << map << ": " << reply.body;
        EXPECT_EQ(tree(m_root), before) << map;
    }
}

TEST_F(MapEditorApiTest, ASaveIntoAFolderWithoutAnotherRootManifestIsAccepted) {
    addSource("demo");
    writeFile(source("demo") / "editor.json", "{}");
    writeFile(source("demo") / "sub" / "level.json", "{}");
    fs::create_directories(source("demo") / "folder.json");
    fs::create_directories(source("empty"));
    MapEditorApi api(m_setup);
    for (std::string const map : {"demo", "empty"}) {
        EditorReply const reply = api.handle(
            "PUT", "/editor/api/maps/" + map,
            frames({{map + ".json", "{\"v\":2}"}, {"editor.json", "[]"}, {"sub/a.json", "[]"}}));
        EXPECT_TRUE(hasStatus(reply, "200")) << map << ": " << reply.body;
        EXPECT_EQ(readFile(source(map) / (map + ".json")), "{\"v\":2}") << map;
        EXPECT_EQ(readFile(source(map) / "sub" / "a.json"), "[]") << map;
    }
    expectJson(api.handle("GET", "/editor/api/maps", ""), R"({"maps":["demo","empty"]})");
}

TEST_F(MapEditorApiTest, ASaveIntoAFolderThatCannotBeListedIsAServerError) {
    addSource("demo");
    auto const before = tree(m_root);
    // Files could still be written into it.
    fs::permissions(source("demo"), fs::perms::owner_write | fs::perms::owner_exec);
    std::error_code error;
    fs::directory_iterator const listing(source("demo"), error);
    if (!error) {
        fs::permissions(source("demo"), fs::perms::owner_all);
        GTEST_SKIP() << "this user lists any folder";
    }
    MapEditorApi api(m_setup);
    EditorReply const reply =
        api.handle("PUT", "/editor/api/maps/demo", frames({{"demo.json", "{\"v\":2}"}}));
    fs::permissions(source("demo"), fs::perms::owner_all);
    expectError(reply, "500", "unlistable folder");
    EXPECT_EQ(tree(m_root), before);
}

TEST_F(MapEditorApiTest, ANameThatIsAlsoAFolderOfAnotherIsRefused) {
    addSource("demo");
    std::vector<std::vector<std::string>> const clashes = {
        {"a", "a/b"},
        {"a/b", "a"},
        {"a/b", "a/b/c"},
        {"a", "a/b/c"},
        // Names that sort between the two.
        {"a", "a b", "a-b", "a.b", "a/b"},
    };
    MapEditorApi api(m_setup);
    auto const before = tree(m_root);
    for (std::string const map : {"demo", "fresh"}) {
        for (std::vector<std::string> const& names : clashes) {
            Files files = {{map + ".json", "{\"v\":2}"}};
            for (std::string const& name : names) files.emplace_back(name, "x");
            std::string const what = map + ": " + ::testing::PrintToString(names);
            expectError(api.handle("PUT", "/editor/api/maps/" + map, frames(files)), "400", what);
            EXPECT_EQ(tree(m_root), before) << what;
        }
        std::string const under_manifest =
            frames({{map + ".json", "{\"v\":2}"}, {map + ".json/x", "x"}});
        expectError(api.handle("PUT", "/editor/api/maps/" + map, under_manifest), "400", map);
        EXPECT_EQ(tree(m_root), before) << map;
    }
}

TEST_F(MapEditorApiTest, NamesThatOnlyStartLikeAFolderDoNotClash) {
    MapEditorApi api(m_setup);
    Files const files = {{"a.b", "1"}, {"a/b", "2"}, {"ab", "3"}, {"demo.json", "{}"}};
    EditorReply const reply = api.handle("PUT", "/editor/api/maps/demo", frames(files));
    EXPECT_TRUE(hasStatus(reply, "200")) << reply.body;
    std::map<std::string, std::string> const expected = {
        {"a.b", "1"}, {"a/", ""}, {"a/b", "2"}, {"ab", "3"}, {"demo.json", "{}"}};
    EXPECT_EQ(tree(source("demo")), expected);
}

TEST_F(MapEditorApiTest, AMapNamedEditorCannotBeSaved) {
    MapEditorApi api(m_setup);
    for (std::string const& body :
         {frame("editor.json", "{}"), frames({{"editor.json", "{}"}, {"other.json", "{}"}})}) {
        expectError(api.handle("PUT", "/editor/api/maps/editor", body), "400", body);
        EXPECT_TRUE(tree(m_maps).empty()) << body;
    }
}

TEST_F(MapEditorApiTest, ANameMayHave255BytesAndNoMore) {
    std::string const folder = std::string(100, 'd') + "/";
    std::string const longest = folder + std::string(255 - folder.size(), 'f');
    MapEditorApi api(m_setup);
    expectError(api.handle("PUT", "/editor/api/maps/demo",
                           frames({{"demo.json", "{}"}, {longest + "f", "x"}})),
                "400", "256 bytes");
    EXPECT_FALSE(fs::exists(source("demo")));
    EditorReply const reply =
        api.handle("PUT", "/editor/api/maps/demo", frames({{"demo.json", "{}"}, {longest, "x"}}));
    EXPECT_TRUE(hasStatus(reply, "200")) << reply.body;
    EXPECT_EQ(readFile(source("demo") / longest), "x");
    EXPECT_FALSE(holdsTemporaryFile(m_maps));
}

TEST_F(MapEditorApiTest, ASaveThatHitsADiskErrorIsAServerErrorAndLeavesNoTemporaryFile) {
    addSource("demo");
    // A folder where the save wants to put a file.
    writeFile(source("demo") / "layer.png" / "inside.txt", "kept");
    MapEditorApi api(m_setup);
    expectError(api.handle("PUT", "/editor/api/maps/demo",
                           frames({{"demo.json", "{}"}, {"layer.png", "x"}})),
                "500", "file over a folder");
    EXPECT_EQ(readFile(source("demo") / "layer.png" / "inside.txt"), "kept");
    EXPECT_FALSE(holdsTemporaryFile(m_maps));
}

// -- Bake ----------------------------------------------------------------------------------------

TEST_F(MapEditorApiTest, ABakeGoesFromIdleOverRunningToDone) {
    addSource("demo");
    addSource("other");
    setCompileScript(waitForGate() + "echo out\necho err >&2\nexit 7\n");
    MapEditorApi api(m_setup);
    expectJson(api.handle("GET", "/editor/api/bake", ""), R"({"state":"idle"})");

    EditorReply const started = api.handle("POST", "/editor/api/bake/demo", "");
    EXPECT_TRUE(hasStatus(started, "202")) << started.status;
    EXPECT_STREQ(started.content_type, "application/json");
    EXPECT_EQ(started.body, R"({"name":"demo"})");
    expectJson(api.handle("GET", "/editor/api/bake", ""), R"({"state":"running","name":"demo"})");

    for (char const* name : {"demo", "other"}) {
        expectError(api.handle("POST", std::string("/editor/api/bake/") + name, ""), "409", name);
    }
    expectJson(api.handle("GET", "/editor/api/bake", ""), R"({"state":"running","name":"demo"})");

    openGate();
    auto const finished = waitForBake(api);
    ASSERT_TRUE(finished.has_value());
    EXPECT_EQ(finished->name, "demo");
    EXPECT_EQ(finished->exit_code, 7);
    EXPECT_EQ(finished->tail, "out\nerr");
}

TEST_F(MapEditorApiTest, ABakeRunsTheBakeCommandOfTheSourcesManifest) {
    writeFile(source("demo") / "level.json", "{}");
    setCompileScript("printf '%s\\n' \"$@\"\n");
    MapEditorApi api(m_setup);
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/demo", ""), "202"));
    auto const finished = waitForBake(api);
    ASSERT_TRUE(finished.has_value());
    std::vector<std::string> const args = bakeCommand(m_setup, "demo", "level.json").args;
    ASSERT_EQ(args.size(), 2U);
    EXPECT_EQ(finished->exit_code, 0);
    EXPECT_EQ(finished->tail, args[0] + "\n" + args[1]);
}

TEST_F(MapEditorApiTest, TheTailIsTheLastTwentyLinesOfBothStreams) {
    addSource("demo");
    setCompileScript(
        "i=1; while [ $i -le 30 ]; do echo \"out $i\"; echo \"err $i\" >&2; i=$((i+1)); done\n");
    MapEditorApi api(m_setup);
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/demo", ""), "202"));
    auto const finished = waitForBake(api);
    ASSERT_TRUE(finished.has_value());
    std::string expected;
    for (int i = 21; i <= 30; ++i) {
        std::string const n = std::to_string(i);
        expected += (i > 21 ? "\n" : "") + ("out " + n) + "\nerr " + n;
    }
    EXPECT_EQ(finished->tail, expected);
}

TEST_F(MapEditorApiTest, TheTailDropsCarriageReturnsAndTrailingNewlines) {
    addSource("demo");
    setCompileScript("printf 'say \"a\"\\r\\nb\\\\c\\r\\n\\n'\n");
    MapEditorApi api(m_setup);
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/demo", ""), "202"));
    auto const finished = waitForBake(api);
    ASSERT_TRUE(finished.has_value());
    EXPECT_EQ(finished->tail, "say \"a\"\nb\\c");
}

TEST_F(MapEditorApiTest, BlankLinesCountTowardTheTailOnlyBetweenOthers) {
    addSource("demo");
    // Every number is followed by a blank line, the last one by many.
    setCompileScript(
        "i=1; while [ $i -le 30 ]; do printf '%s\\n\\n' $i; i=$((i+1)); done\n"
        "i=1; while [ $i -le 25 ]; do printf '\\r\\n\\n'; i=$((i+1)); done\n");
    MapEditorApi api(m_setup);
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/demo", ""), "202"));
    auto const finished = waitForBake(api);
    ASSERT_TRUE(finished.has_value());
    // Ten numbers, each after its blank line: twenty lines.
    std::string expected;
    for (int i = 21; i <= 30; ++i) expected += (i > 21 ? "\n\n" : "\n") + std::to_string(i);
    EXPECT_EQ(finished->tail, expected);
}

TEST_F(MapEditorApiTest, ASilentBakeHasAnEmptyTail) {
    addSource("demo");
    setCompileScript("exit 0\n");
    MapEditorApi api(m_setup);
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/demo", ""), "202"));
    auto const finished = waitForBake(api);
    ASSERT_TRUE(finished.has_value());
    EXPECT_EQ(finished->tail, "");
}

TEST_F(MapEditorApiTest, TheTailOfOneHugeLineIsBounded) {
    addSource("demo");
    setCompileScript("head -c 200000 /dev/zero | tr '\\0' 'x'\necho end\n");
    MapEditorApi api(m_setup);
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/demo", ""), "202"));
    auto const finished = waitForBake(api);
    ASSERT_TRUE(finished.has_value());
    EXPECT_LE(finished->tail.size(), std::size_t{64} * 1024);
    EXPECT_TRUE(finished->tail.ends_with("xend"));
}

TEST_F(MapEditorApiTest, ASecondBakeReplacesTheFirstResult) {
    addSource("one");
    addSource("two");
    setCompileScript("case \"$1\" in */one.json) echo first; exit 3;; esac\necho second\n");
    MapEditorApi api(m_setup);
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/one", ""), "202"));
    auto const first = waitForBake(api);
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->exit_code, 3);
    EXPECT_EQ(first->tail, "first");
    EXPECT_TRUE(parseFinishedBake(api.handle("GET", "/editor/api/bake", "").body).has_value())
        << "a finished job stays done";

    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/two", ""), "202"));
    auto const second = waitForBake(api);
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->name, "two");
    EXPECT_EQ(second->exit_code, 0);
    EXPECT_EQ(second->tail, "second");
}

TEST_F(MapEditorApiTest, ABakeThatDoesNotStartChangesNoState) {
    addSource("demo");
    addSource("other");
    MapEditorApi api(m_setup);
    expectError(api.handle("POST", "/editor/api/bake/demo", ""), "500", "no program");
    expectJson(api.handle("GET", "/editor/api/bake", ""), R"({"state":"idle"})");

    setCompileScript("echo baked\nexit 5\n");
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/demo", ""), "202"));
    ASSERT_TRUE(waitForBake(api).has_value());
    std::string const done = api.handle("GET", "/editor/api/bake", "").body;
    fs::remove(m_setup.map_compile);
    expectError(api.handle("POST", "/editor/api/bake/other", ""), "500", "program gone");
    expectJson(api.handle("GET", "/editor/api/bake", ""), done);
}

TEST_F(MapEditorApiTest, ABakeOfAMissingSourceIsNotFound) {
    setCompileScript("exit 0\n");
    writeFile(source("no_manifest") / "layer.png", "x");
    MapEditorApi api(m_setup);
    expectError(api.handle("POST", "/editor/api/bake/missing", ""), "404", "missing");
    expectError(api.handle("POST", "/editor/api/bake/no_manifest", ""), "404", "no manifest");
    expectJson(api.handle("GET", "/editor/api/bake", ""), R"({"state":"idle"})");
}

TEST_F(MapEditorApiTest, ABakeOfAMissingSourceIsNotFoundAlsoWhileAnotherRuns) {
    addSource("demo");
    setCompileScript(waitForGate() + "exit 0\n");
    MapEditorApi api(m_setup);
    ASSERT_TRUE(hasStatus(api.handle("POST", "/editor/api/bake/demo", ""), "202"));
    expectError(api.handle("POST", "/editor/api/bake/missing", ""), "404", "missing");
    expectJson(api.handle("GET", "/editor/api/bake", ""), R"({"state":"running","name":"demo"})");
    openGate();
    EXPECT_TRUE(waitForBake(api).has_value());
}

TEST_F(MapEditorApiTest, AnUnreadableExitStatusIsMinusOne) {
    addSource("demo");
    setCompileScript("exit 0\n");
    // With SIGCHLD ignored the system drops the child's exit status.
    auto* const previous = std::signal(SIGCHLD, SIG_IGN);
    MapEditorApi api(m_setup);
    EditorReply const started = api.handle("POST", "/editor/api/bake/demo", "");
    auto const finished = waitForBake(api);
    std::signal(SIGCHLD, previous);
    EXPECT_TRUE(hasStatus(started, "202")) << started.body;
    ASSERT_TRUE(finished.has_value());
    EXPECT_EQ(finished->exit_code, -1);
}

TEST_F(MapEditorApiTest, ABakeOutlivesTheApi) {
    addSource("demo");
    fs::path const marker = m_root / "finished";
    setCompileScript(waitForGate() + "echo x > '" + marker.string() + "'\n");
    auto api = std::make_unique<MapEditorApi>(m_setup);
    ASSERT_TRUE(hasStatus(api->handle("POST", "/editor/api/bake/demo", ""), "202"));
    api.reset();
    EXPECT_FALSE(fs::exists(marker));
    openGate();
    EXPECT_TRUE(eventually([&] { return fs::exists(marker); }));
}

// -- Through the panel ---------------------------------------------------------------------------

// A panel serving on its own thread; the destructor quits it.
class RunningPanel {
   public:
    RunningPanel(std::string const& config_dir, MapEditorSetup const& setup)
        : m_thread([this, config_dir, setup] {
              m_server.servePanel(
                  config_dir,
                  [this](StartAction const&) {
                      ++m_launches;
                      return "launched (test)";
                  },
                  {}, {}, {}, {}, {}, setup);
          }) {}
    ~RunningPanel() {
        (void)request("POST", "/start", "quit");
        m_thread.join();
    }
    RunningPanel(RunningPanel const&) = delete;
    RunningPanel& operator=(RunningPanel const&) = delete;

    std::optional<std::string> request(std::string const& method, std::string const& target,
                                       std::string const& body = {}) const {
        return httpRequest(m_server.port(), method, target, body);
    }
    std::optional<std::string> requestAs(std::string const& headers, std::string const& method,
                                         std::string const& target,
                                         std::string const& body = {}) const {
        return httpRequestWithHeaders(m_server.port(), method, target, headers, body);
    }
    std::uint16_t port() const { return m_server.port(); }
    int launches() const { return m_launches.load(); }

   private:
    ConfigServer m_server;
    std::atomic<int> m_launches{0};
    std::thread m_thread;
};

std::string bodyOf(std::optional<std::string> const& response) {
    if (!response) return {};
    std::size_t const end = response->find("\r\n\r\n");
    return end == std::string::npos ? std::string{} : response->substr(end + 4);
}

// The HTTP status code of a response, 0 when there is none.
int statusOf(std::optional<std::string> const& response) {
    if (!response || response->size() < 12) return 0;
    return std::stoi(response->substr(9, 3));
}

// Smoke: list, open, save and bake the testbed with the real map compiler as the browser does.
TEST_F(MapEditorApiTest, PanelOpensSavesAndBakesTheTestbed) {
    fs::copy("maps/ubdev_testbed_source", source("ubdev_testbed"), fs::copy_options::recursive);
    // Makes the save larger than any other request may be.
    writeFile(source("ubdev_testbed") / "notes" / "big.bin",
              std::string(2 * k_small_request_bytes, '\0'));
    m_setup.map_compile = fs::absolute("src/unbound/world/map_compile").string();
    std::unique_ptr<RunningPanel> panel;
    try {
        panel = std::make_unique<RunningPanel>((m_root / "configs").string(), m_setup);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    EXPECT_NE(bodyOf(panel->request("GET", "/editor/")).find("<script"), std::string::npos);
    EXPECT_EQ(bodyOf(panel->request("GET", "/editor/api/maps")), R"({"maps":["ubdev_testbed"]})");

    auto const before = tree(source("ubdev_testbed"));
    std::string const opened = bodyOf(panel->request("GET", "/editor/api/maps/ubdev_testbed"));
    ASSERT_GT(opened.size(), k_small_request_bytes);
    auto const saved = panel->request("PUT", "/editor/api/maps/ubdev_testbed", opened);
    ASSERT_TRUE(saved.has_value());
    EXPECT_NE(bodyOf(saved).find("\"written\":"), std::string::npos) << *saved;
    EXPECT_TRUE(tree(source("ubdev_testbed")) == before);

    auto const started = panel->request("POST", "/editor/api/bake/ubdev_testbed");
    ASSERT_TRUE(started.has_value());
    EXPECT_NE(started->find(" 202 "), std::string::npos) << *started;
    std::optional<FinishedBake> finished;
    ASSERT_TRUE(eventually([&] {
        finished = parseFinishedBake(bodyOf(panel->request("GET", "/editor/api/bake")));
        return finished.has_value();
    }));
    EXPECT_EQ(finished->exit_code, 0) << finished->tail;
    EXPECT_TRUE(fs::is_regular_file(m_maps / "ubdev_testbed.map.ubd"));
}

TEST_F(MapEditorApiTest, PanelClosesOtherLargeRequestsUnanswered) {
    std::unique_ptr<RunningPanel> panel;
    try {
        panel = std::make_unique<RunningPanel>((m_root / "configs").string(), m_setup);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::string const large(k_small_request_bytes + 1, 'x');
    for (char const* target : {"/config", "/editor/api/bake/demo", "/editor/api/maps/demo"}) {
        auto const response = panel->request("POST", target, large);
        EXPECT_TRUE(!response || response->empty()) << target << ": " << *response;
    }
    EXPECT_TRUE(panel->request("GET", "/editor/api/maps").has_value()) << "still serving";
}

TEST_F(MapEditorApiTest, PanelClosesAMapSaveAnnouncedAboveTheCapUnanswered) {
    std::unique_ptr<RunningPanel> panel;
    try {
        panel = std::make_unique<RunningPanel>((m_root / "configs").string(), m_setup);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    // The client's own Content-Length follows this one; the server reads the first.
    std::string const headers = ownHeaders(panel->port()) +
                                "Content-Length: " + std::to_string(k_max_map_save_bytes + 1) +
                                "\r\n";
    auto const start = std::chrono::steady_clock::now();
    auto const response = panel->requestAs(headers, "PUT", "/editor/api/maps/demo");
    auto const waited = std::chrono::steady_clock::now() - start;
    EXPECT_EQ(response.value_or(""), "");
    // A server that waited for the announced body would close unanswered too, at its 2 s receive
    // timeout; only the refusal closes well before that.
    EXPECT_LT(waited, std::chrono::seconds(1)) << "not closed at once";
    EXPECT_TRUE(tree(m_maps).empty());
    EXPECT_EQ(statusOf(panel->request("GET", "/editor/api/maps")), 200) << "still serving";
}

TEST_F(MapEditorApiTest, PanelReadsAMapSaveOfExactlyTheCap) {
    std::unique_ptr<RunningPanel> panel;
    try {
        panel = std::make_unique<RunningPanel>((m_root / "configs").string(), m_setup);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::string const no_frames(k_max_map_save_bytes, 'x');
    auto const response =
        panel->requestAs(ownHeaders(panel->port()), "PUT", "/editor/api/maps/demo", no_frames);
    EXPECT_EQ(statusOf(response), 400);
    EXPECT_TRUE(tree(m_maps).empty());
}

TEST_F(MapEditorApiTest, PanelGivesOtherOriginsNoPermission) {
    std::unique_ptr<RunningPanel> panel;
    try {
        panel = std::make_unique<RunningPanel>((m_root / "configs").string(), m_setup);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    auto const preflight = panel->request("OPTIONS", "/editor/api/maps/demo");
    ASSERT_TRUE(preflight.has_value());
    EXPECT_NE(preflight->find(" 405 "), std::string::npos) << *preflight;
    EXPECT_EQ(preflight->find("Access-Control-"), std::string::npos) << *preflight;
    auto const list = panel->request("GET", "/editor/api/maps");
    ASSERT_TRUE(list.has_value());
    EXPECT_EQ(list->find("Access-Control-"), std::string::npos) << *list;
}

TEST_F(MapEditorApiTest, PanelForbidsCachingOfEveryAnswer) {
    std::unique_ptr<RunningPanel> panel;
    try {
        panel = std::make_unique<RunningPanel>((m_root / "configs").string(), m_setup);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    std::string const own = ownHeaders(panel->port());
    struct Case {
        std::string target, headers;
        int status;
    };
    std::vector<Case> cases = {{"/", own, 200},
                               {"/editor/", own, 200},
                               {"/editor/frames.js", own, 200},
                               {"/editor/api/maps", own, 200},
                               {"/editor/nope.js", own, 404}};
    for (auto const& [foreign, headers] : foreignHeaders(panel->port())) {
        cases.push_back({"/editor/", headers, 403});
    }
    for (Case const& c : cases) {
        std::string const what = c.target + " with " + c.headers;
        auto const response = panel->requestAs(c.headers, "GET", c.target);
        EXPECT_EQ(statusOf(response), c.status) << what;
        // Header names are case-insensitive.
        std::string head = response.value_or("");
        head.resize(std::min(head.size(), head.find("\r\n\r\n")));
        head += "\r\n";
        std::ranges::transform(head, head.begin(), [](char ch) {
            return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
        });
        std::string const name = "\r\ncache-control:";
        std::size_t const first = head.find(name);
        EXPECT_NE(head.find(name + " no-store\r\n"), std::string::npos) << what << head;
        EXPECT_EQ(first, head.rfind(name)) << what << head;
    }
}

// -- Requests from other pages -------------------------------------------------------------------

// Every request here succeeds with the panel's own headers (the second half), so a refusal in the
// first half is the headers' doing.
TEST_F(MapEditorApiTest, PanelRefusesForeignMapRequestsAndDoesNothing) {
    addSource("demo");
    fs::path const baked = m_root / "baked";
    setCompileScript("touch '" + baked.string() + "'\n");
    auto const before = tree(m_maps);
    std::unique_ptr<RunningPanel> panel;
    try {
        panel = std::make_unique<RunningPanel>((m_root / "configs").string(), m_setup);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }

    struct Case {
        std::string method, target, body;
        int own_status;
    };
    std::string const large(2 * k_small_request_bytes, 'x');
    std::vector<Case> const cases = {
        {"GET", "/editor/", "", 200},
        {"GET", "/editor/api/maps", "", 200},
        {"GET", "/editor/api/maps/demo", "", 200},
        {"OPTIONS", "/editor/api/maps/demo", "", 405},
        {"PUT", "/editor/api/maps/demo", frames({{"demo.json", "{\"v\":2}"}}), 200},
        {"PUT", "/editor/api/maps/fresh", frames({{"fresh.json", "{}"}, {"big.bin", large}}), 200},
        {"POST", "/editor/api/bake/demo", "", 202}};
    std::string const own = ownHeaders(panel->port());

    for (auto const& [foreign, headers] : foreignHeaders(panel->port())) {
        for (Case const& c : cases) {
            std::string const what = c.method + " " + c.target + " with " + foreign;
            auto const refused = panel->requestAs(headers, c.method, c.target, c.body);
            EXPECT_EQ(statusOf(refused), 403) << what;
            EXPECT_EQ(refused.value_or("").find("Access-Control-"), std::string::npos) << what;
            EXPECT_TRUE(tree(m_maps) == before) << what;
            EXPECT_EQ(bodyOf(panel->requestAs(own, "GET", "/editor/api/bake")),
                      R"({"state":"idle"})")
                << what;
        }
    }
    EXPECT_FALSE(fs::exists(baked));

    for (Case const& c : cases) {
        EXPECT_EQ(statusOf(panel->requestAs(own, c.method, c.target, c.body)), c.own_status)
            << c.method << " " << c.target;
    }
    EXPECT_EQ(readFile(source("demo") / "demo.json"), "{\"v\":2}");
    EXPECT_TRUE(readFile(source("fresh") / "big.bin") == large);
    EXPECT_TRUE(eventually([&] { return fs::exists(baked); }));
}

// Smoke: `body` is, byte for byte, what maps/tools/editor_tests/frames_test.js pins as the editor's
// encoding: change both together.
TEST_F(MapEditorApiTest, SaveAcceptsTheEditorsBytesAndOpenReturnsThem) {
    using namespace std::string_literals;
    std::string const body = "3 demo.json\n{}\n0 empty.txt\n5 sub/\xC3\xBC.bin\n\x00\n7 \xFF"s;
    MapEditorApi api(m_setup);
    expectJson(api.handle("PUT", "/editor/api/maps/demo", body),
               R"({"written":3,"dir":"maps/demo_source"})");
    std::map<std::string, std::string> const expected = {{"demo.json", "{}\n"},
                                                         {"empty.txt", ""},
                                                         {"sub/", ""},
                                                         {"sub/\xC3\xBC.bin", "\x00\n7 \xFF"s}};
    EXPECT_EQ(tree(source("demo")), expected);
    EditorReply const opened = api.handle("GET", "/editor/api/maps/demo", "");
    EXPECT_TRUE(hasStatus(opened, "200")) << opened.status;
    EXPECT_EQ(opened.body, body);
}

// Smoke: what the panel's own pages do, at both addresses the panel can be opened at.
TEST_F(MapEditorApiTest, SmokePanelsOwnPagesSaveAndStart) {
    addSource("demo");
    std::unique_ptr<RunningPanel> panel;
    try {
        panel = std::make_unique<RunningPanel>((m_root / "configs").string(), m_setup);
    } catch (std::exception const& e) {
        GTEST_SKIP() << "no loopback TCP here: " << e.what();
    }
    int launches = 0;
    for (std::string const host : {"127.0.0.1", "localhost"}) {
        std::string const own = ownHeaders(panel->port(), host);
        std::string const config = "player_name = At " + host + "\n";
        EXPECT_EQ(statusOf(panel->requestAs(own, "POST", "/configs/player/smoke", config)), 200)
            << host;
        EXPECT_EQ(bodyOf(panel->requestAs(own, "GET", "/configs/player/smoke")), config);

        std::string const map = frames({{"demo.json", "{\"at\":\"" + host + "\"}"}});
        EXPECT_EQ(statusOf(panel->requestAs(own, "PUT", "/editor/api/maps/demo", map)), 200)
            << host;
        EXPECT_EQ(bodyOf(panel->requestAs(own, "GET", "/editor/api/maps/demo")), map);

        EXPECT_EQ(statusOf(panel->requestAs(own, "POST", "/start", "local")), 200) << host;
        EXPECT_EQ(panel->launches(), ++launches) << host;
    }
}

}  // namespace
}  // namespace unbound
