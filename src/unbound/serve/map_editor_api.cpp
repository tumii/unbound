/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/map_editor_api.hpp"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "src/unbound/platform/logged_child.hpp"
#include "src/unbound/serve/json_text.hpp"
#include "src/unbound/serve/map_editor_files.hpp"
#include "unbound/common/file_kinds.hpp"

namespace unbound {
namespace {

constexpr std::string_view k_editor_prefix = "/editor/";
constexpr std::string_view k_maps_path = "/editor/api/maps";
constexpr std::string_view k_map_prefix = "/editor/api/maps/";
constexpr std::string_view k_bake_path = "/editor/api/bake";
constexpr std::string_view k_bake_prefix = "/editor/api/bake/";
constexpr std::string_view k_source_suffix = "_source";
constexpr std::string_view k_temporary_suffix = ".unbound-tmp";
constexpr std::size_t k_max_name_bytes = 255;
constexpr std::size_t k_tail_lines = 20;
constexpr std::streamoff k_tail_bytes = 64 * 1024;
#ifdef _WIN32
constexpr std::string_view k_map_compile_name = "map_compile.exe";
#else
constexpr std::string_view k_map_compile_name = "map_compile";
#endif

/// \brief The files of a save, name to content, as views into the request body.
using FrameMap = std::map<std::string_view, std::string_view>;

/// \brief A parsed save body, or why it is refused.
struct ParsedFrames {
    FrameMap files;
    std::string error;  ///< Empty when the body is accepted.
};

/// \brief A JSON answer.
EditorReply jsonReply(char const* status, std::string body) {
    return {status, "application/json", std::move(body)};
}

/// \brief An error answer with `text` as its message.
EditorReply errorReply(char const* status, std::string const& text) {
    return jsonReply(status, "{\"error\":" + jsonString(text) + "}");
}

/// \brief The 404 answer.
EditorReply notFound() { return errorReply("404 Not Found", "not found"); }

/// \brief The 404 answer for a map without a source folder.
EditorReply noSuchSource(std::string const& name) {
    return errorReply("404 Not Found", "no map source " + name);
}

/// \brief The 405 answer.
EditorReply methodNotAllowed() {
    return errorReply("405 Method Not Allowed", "method not allowed");
}

/// \brief Whether `name` matches [a-z0-9_]+.
bool isMapName(std::string_view name) {
    return !name.empty() && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    });
}

/// \brief `path` as UTF-8 with '/' separators.
std::string utf8Name(std::filesystem::path const& path) {
    std::u8string const text = path.generic_u8string();
    return {text.begin(), text.end()};
}

/// \brief The path a UTF-8 name with '/' separators spells.
std::filesystem::path pathOfName(std::string_view name) {
    return {std::u8string(name.begin(), name.end())};
}

/// \brief The source folder of map `name`.
std::filesystem::path sourceDir(std::string const& maps_dir, std::string const& name) {
    return std::filesystem::path(maps_dir) / (name + std::string(k_source_suffix));
}

/// \brief Whether a file of this name can be a source's manifest: a root-level "*.json" other than
///   "editor.json".
bool isManifestName(std::string_view name) {
    return name.find('/') == std::string_view::npos && name.ends_with(".json") &&
           name != "editor.json";
}

/// \brief The names of the manifests (isManifestName, regular files) at the root of `dir`, sorted.
/// \detail `error` is set when `dir` cannot be listed, a missing folder included; the result then
///   holds what was listed before.
std::vector<std::string> rootManifests(std::filesystem::path const& dir, std::error_code& error) {
    std::vector<std::string> names;
    std::filesystem::directory_iterator entry(dir, error);
    for (; !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
        std::error_code status_error;
        std::string name = utf8Name(entry->path().filename());
        if (!isManifestName(name) || !entry->is_regular_file(status_error)) continue;
        names.push_back(std::move(name));
    }
    std::ranges::sort(names);
    return names;
}

/// \brief The name of the one manifest in source folder `dir`, or nullopt when `dir` is not a map
///   source or cannot be listed.
std::optional<std::string> sourceManifest(std::filesystem::path const& dir) {
    std::error_code error;
    std::vector<std::string> manifests = rootManifests(dir, error);
    if (error || manifests.size() != 1) return std::nullopt;
    return std::move(manifests.front());
}

/// \brief The first by name of the manifests at the root of `dir` other than `own`; nullopt when
///   there is none or `dir` does not exist.
/// \throws std::filesystem::filesystem_error when `dir` exists and cannot be listed.
std::optional<std::string> otherManifest(std::filesystem::path const& dir, std::string const& own) {
    std::error_code error;
    std::vector<std::string> manifests = rootManifests(dir, error);
    if (error == std::errc::no_such_file_or_directory) return std::nullopt;
    if (error) throw std::filesystem::filesystem_error("cannot list the folder", dir, error);
    auto const other =
        std::ranges::find_if(manifests, [&own](std::string const& name) { return name != own; });
    if (other == manifests.end()) return std::nullopt;
    return std::move(*other);
}

/// \brief The names of every map source in `maps_dir`, sorted.
std::vector<std::string> listSources(std::string const& maps_dir) {
    std::vector<std::string> names;
    std::error_code error;
    std::filesystem::directory_iterator entry(maps_dir, error);
    for (; !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
        std::string name = utf8Name(entry->path().filename());
        if (!name.ends_with(k_source_suffix)) continue;
        name.resize(name.size() - k_source_suffix.size());
        if (isMapName(name) && sourceManifest(entry->path())) names.push_back(std::move(name));
    }
    std::ranges::sort(names);
    return names;
}

/// \brief The names of every regular file below `dir`, sorted, without those under __pycache__.
/// \throws std::filesystem::filesystem_error when a folder cannot be listed.
std::vector<std::string> sourceFiles(std::filesystem::path const& dir) {
    std::vector<std::string> names;
    std::filesystem::recursive_directory_iterator entry(dir);
    for (; entry != std::filesystem::recursive_directory_iterator(); ++entry) {
        if (entry->is_directory() && entry->path().filename() == "__pycache__") {
            entry.disable_recursion_pending();
        } else if (entry->is_regular_file()) {
            names.push_back(utf8Name(entry->path().lexically_relative(dir)));
        }
    }
    std::ranges::sort(names);
    return names;
}

/// \brief The bytes of `file`.
/// \throws std::system_error when it cannot be read.
std::string readFile(std::filesystem::path const& file) {
    std::ifstream in(file, std::ios::binary);
    std::string content{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (!in.is_open() || in.bad()) {
        throw std::system_error(std::make_error_code(std::errc::io_error), utf8Name(file));
    }
    return content;
}

/// \brief Whether a save may write a file of this name (MapEditorApi, "Save").
bool isSafeName(std::string_view name) {
    if (name.empty() || name.size() > k_max_name_bytes) return false;
    if (std::ranges::any_of(name, [](char c) {
            return c == '\\' || c == ':' || static_cast<unsigned char>(c) < 0x20;
        })) {
        return false;
    }
    std::size_t begin = 0;
    while (begin <= name.size()) {
        std::size_t const end = std::min(name.find('/', begin), name.size());
        std::string_view const component = name.substr(begin, end - begin);
        if (component.empty() || component == "." || component == "..") return false;
        begin = end + 1;
    }
    return true;
}

/// \brief Splits a save body into its files and checks every name.
/// \detail The views in the result point into `body`.
ParsedFrames parseFrames(std::string_view body) {
    ParsedFrames parsed;
    while (!body.empty()) {
        std::size_t const line_end = body.find('\n');
        std::string_view const line = body.substr(0, line_end);
        std::size_t const space = line.find(' ');
        if (line_end == std::string_view::npos || space == std::string_view::npos) {
            return {{}, "malformed frame header"};
        }
        std::uint64_t count = 0;
        char const* const count_end = line.data() + space;
        auto const [stop, error] = std::from_chars(line.data(), count_end, count);
        if (error != std::errc{} || stop != count_end) return {{}, "malformed byte count"};
        std::string_view const name = line.substr(space + 1);
        if (!isSafeName(name)) return {{}, "unsafe file name: " + std::string(name)};
        body.remove_prefix(line_end + 1);
        if (count > body.size()) return {{}, "truncated file: " + std::string(name)};
        std::size_t const size = static_cast<std::size_t>(count);
        if (!parsed.files.emplace(name, body.substr(0, size)).second) {
            return {{}, "repeated file name: " + std::string(name)};
        }
        body.remove_prefix(size);
    }
    return parsed;
}

/// \brief For the first name in `files`, in map order, that lies below a folder which is itself a
///   name of `files` (`a/b` beside `a`, at any depth): that folder, the outermost one; else
///   nullopt.
std::optional<std::string_view> fileAndFolder(FrameMap const& files) {
    for (auto const& file : files) {
        std::string_view const name = file.first;
        for (std::size_t slash = name.find('/'); slash != std::string_view::npos;
             slash = name.find('/', slash + 1)) {
            std::string_view const folder = name.substr(0, slash);
            if (files.contains(folder)) return folder;
        }
    }
    return std::nullopt;
}

/// \brief Replaces `target` with `content` through a temporary file beside it, creating its folder.
/// \detail Keeps an existing target's permissions. On failure the temporary file is removed and
///   `target` is unchanged.
/// \throws std::system_error on a disk error.
void replaceFile(std::filesystem::path const& target, std::string_view content) {
    std::filesystem::create_directories(target.parent_path());
    std::filesystem::path temporary = target;
    temporary += k_temporary_suffix;
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.close();
    std::error_code error;
    if (!out) {
        error = std::make_error_code(std::errc::io_error);
    } else {
        std::error_code ignored;
        std::filesystem::file_status const previous = std::filesystem::status(target, ignored);
        if (std::filesystem::is_regular_file(previous)) {
            std::filesystem::permissions(temporary, previous.permissions(), ignored);
        }
        std::filesystem::rename(temporary, target, error);
    }
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::system_error(error, utf8Name(target));
    }
}

/// \brief The answer to GET /editor/api/maps.
EditorReply listMaps(std::string const& maps_dir) {
    std::string body = "{\"maps\":[";
    for (std::string const& name : listSources(maps_dir)) {
        if (body.back() != '[') body += ',';
        body += jsonString(name);
    }
    return jsonReply("200 OK", body + "]}");
}

/// \brief The answer to GET /editor/api/maps/`name`.
EditorReply openMap(std::string const& maps_dir, std::string const& name) {
    std::filesystem::path const dir = sourceDir(maps_dir, name);
    if (!sourceManifest(dir)) return noSuchSource(name);
    try {
        std::string body;
        for (std::string const& file : sourceFiles(dir)) {
            std::string const content = readFile(dir / pathOfName(file));
            body += std::to_string(content.size()) + " " + file + "\n";
            body += content;
        }
        return {"200 OK", "application/octet-stream", std::move(body)};
    } catch (std::system_error const& failure) {
        return errorReply("500 Internal Server Error",
                          std::string("could not read the map source: ") + failure.what());
    }
}

/// \brief The answer to PUT /editor/api/maps/`name` (MapEditorApi, "Save").
/// \detail Every refusal (400) comes before the first write.
EditorReply saveMap(std::string const& maps_dir, std::string const& name, std::string const& body) {
    ParsedFrames const parsed = parseFrames(body);
    if (!parsed.error.empty()) return errorReply("400 Bad Request", parsed.error);
    std::string const manifest = name + ".json";
    auto const is_manifest = [](auto const& file) { return isManifestName(file.first); };
    if (std::ranges::count_if(parsed.files, is_manifest) != 1 || !isManifestName(manifest) ||
        !parsed.files.contains(manifest)) {
        return errorReply("400 Bad Request", "the one manifest at the root must be " + manifest);
    }
    try {
        std::filesystem::path const dir = sourceDir(maps_dir, name);
        if (std::optional<std::string> const other = otherManifest(dir, manifest)) {
            return errorReply("400 Bad Request",
                              "the folder already has another manifest: " + *other);
        }
        if (std::optional<std::string_view> const clash = fileAndFolder(parsed.files)) {
            return errorReply("400 Bad Request",
                              "both a file and a folder: " + std::string(*clash));
        }
        for (auto const& [file, content] : parsed.files) {
            replaceFile(dir / pathOfName(file), content);
        }
    } catch (std::system_error const& failure) {
        return errorReply("500 Internal Server Error",
                          std::string("could not write the map source: ") + failure.what());
    }
    return jsonReply("200 OK", "{\"written\":" + std::to_string(parsed.files.size()) + ",\"dir\":" +
                                   jsonString("maps/" + name + std::string(k_source_suffix)) + "}");
}

/// \brief The answer for the embedded file `name`.
EditorReply staticFile(std::string_view method, std::string_view name) {
    auto const* const file = std::ranges::find(k_map_editor_files, name, &EmbeddedFile::name);
    if (file == std::ranges::end(k_map_editor_files)) return notFound();
    if (method != "GET") return methodNotAllowed();
    char const* const type =
        name.ends_with(".js") ? "text/javascript; charset=utf-8" : "text/html; charset=utf-8";
    return {"200 OK", type, std::string(file->content)};
}

/// \brief The last k_tail_lines lines of the file `log`; "" when it cannot be read.
/// \detail Reads at most its last k_tail_bytes. Every '\r' and the blank lines at the end are
///   dropped before the lines are counted.
std::string logTail(std::string const& log) {
    std::ifstream in(log, std::ios::binary);
    in.seekg(0, std::ios::end);
    std::streamoff const size = in.tellg();
    if (!in) return "";
    in.seekg(std::max(std::streamoff{0}, size - k_tail_bytes));
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::erase(text, '\r');
    text.resize(text.find_last_not_of('\n') + 1);
    std::size_t begin = text.size();
    for (std::size_t line = 0; line < k_tail_lines; ++line) {
        std::size_t const newline = begin == 0 ? std::string::npos : text.rfind('\n', begin - 1);
        if (newline == std::string::npos) return text;
        begin = newline;
    }
    return text.substr(begin + 1);
}

}  // namespace

MapEditorSetup defaultMapEditorSetup(std::string const& working_dir,
                                     std::string const& runtime_maps_dir,
                                     std::string const& exe_dir, std::string const& bake_log) {
    std::error_code ignored;
    std::string const checkout_maps = working_dir + "/maps";
    if (std::filesystem::is_regular_file(working_dir + "/MODULE.bazel", ignored) &&
        std::filesystem::is_directory(checkout_maps, ignored)) {
        return {checkout_maps, "", bake_log};
    }
    return {runtime_maps_dir, exe_dir + "/" + std::string(k_map_compile_name), bake_log};
}

BakeCommand bakeCommand(MapEditorSetup const& setup, std::string const& name,
                        std::string const& manifest) {
    if (setup.map_compile.empty()) return {"bazel", {"build", "//maps:" + name}};
    std::string const map_base = setup.maps_dir + "/" + name;
    return {setup.map_compile,
            {map_base + std::string(k_source_suffix) + "/" + manifest,
             map_base + std::string(k_map_file_suffix)}};
}

MapEditorApi::MapEditorApi(MapEditorSetup setup) : m_setup(std::move(setup)) {}

EditorReply MapEditorApi::handle(std::string_view method, std::string_view target,
                                 std::string const& body) {
    std::string_view const path = target.substr(0, target.find('?'));
    if (path == k_editor_prefix) return staticFile(method, "index.html");
    if (path == k_maps_path) {
        return method == "GET" ? listMaps(m_setup.maps_dir) : methodNotAllowed();
    }
    if (path == k_bake_path) return method == "GET" ? bakeStatus() : methodNotAllowed();
    if (path.starts_with(k_map_prefix)) {
        std::string const name(path.substr(k_map_prefix.size()));
        if (!isMapName(name)) return notFound();
        if (method == "GET") return openMap(m_setup.maps_dir, name);
        if (method == "PUT") return saveMap(m_setup.maps_dir, name, body);
        return methodNotAllowed();
    }
    if (path.starts_with(k_bake_prefix)) {
        std::string const name(path.substr(k_bake_prefix.size()));
        if (!isMapName(name)) return notFound();
        return method == "POST" ? startBake(name) : methodNotAllowed();
    }
    return staticFile(method, path.substr(k_editor_prefix.size()));
}

void MapEditorApi::pollBake() {
    if (!m_bake_child || m_bake_child->running()) return;
    m_bake_result = {m_bake_child->exitCode().value_or(-1), logTail(m_setup.bake_log)};
    m_bake_child.reset();
}

EditorReply MapEditorApi::bakeStatus() {
    pollBake();
    std::string const name = ",\"name\":" + jsonString(m_bake_name);
    if (m_bake_child) return jsonReply("200 OK", "{\"state\":\"running\"" + name + "}");
    if (!m_bake_result) return jsonReply("200 OK", "{\"state\":\"idle\"}");
    return jsonReply("200 OK", "{\"state\":\"done\"" + name +
                                   ",\"exitCode\":" + std::to_string(m_bake_result->exit_code) +
                                   ",\"tail\":" + jsonString(m_bake_result->tail) + "}");
}

EditorReply MapEditorApi::startBake(std::string const& name) {
    std::optional<std::string> const manifest = sourceManifest(sourceDir(m_setup.maps_dir, name));
    if (!manifest) return noSuchSource(name);
    pollBake();
    if (m_bake_child) return errorReply("409 Conflict", "bake already running: " + m_bake_name);
    BakeCommand const command = bakeCommand(m_setup, name, *manifest);
    std::optional<platform::LoggedChild> child =
        platform::spawnLogged(command.exe, command.args, m_setup.bake_log);
    if (!child) return errorReply("500 Internal Server Error", "could not start " + command.exe);
    m_bake_name = name;
    m_bake_child = std::move(child);
    m_bake_result.reset();
    return jsonReply("202 Accepted", "{\"name\":" + jsonString(name) + "}");
}

bool isMapEditorTarget(std::string_view target) { return target.starts_with(k_editor_prefix); }

std::size_t mapEditorBodyCap(std::string_view method, std::string_view target, std::size_t other) {
    return method == "PUT" && target.starts_with(k_map_prefix) ? k_max_map_save_bytes : other;
}

}  // namespace unbound
