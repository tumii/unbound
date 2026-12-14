/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/voice_menu.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <span>

#include "unbound/game/voice_rules.hpp"

namespace unbound::ui {

namespace {

/// \brief What an entry of a page is.
enum class EntryKind : std::uint8_t { k_page, k_say, k_act };

/// \brief One key of a page: a child page, a line leaf or an action leaf; a page or action
///   entry carries its row label, a line leaf none (voiceMenuView labels it from its call).
struct Entry {
    char key = 'A';
    EntryKind kind = EntryKind::k_page;
    std::string label;
    VoiceCall call;
    PollAction action = PollAction::k_vote_yes;
};

/// \brief One page: its label (shown after the path in the title) and its entries.
struct Page {
    std::string label;
    std::vector<Entry> entries;
};

/// \brief A line leaf of a fixed page: its key and line.
struct KeyedLine {
    char key = 'A';
    VoiceLineId line = VoiceLineId::k_shazbot;
};

/// \brief The leaves of the Vicinity, Global and Basics pages.
constexpr std::array<KeyedLine, 15> k_basic_lines{{
    {'Q', VoiceLineId::k_quiet},
    {'W', VoiceLineId::k_wait},
    {'E', VoiceLineId::k_move},
    {'R', VoiceLineId::k_oops},
    {'T', VoiceLineId::k_thanks},
    {'A', VoiceLineId::k_anytime},
    {'S', VoiceLineId::k_shazbot},
    {'D', VoiceLineId::k_dont_know},
    {'F', VoiceLineId::k_woohoo},
    {'G', VoiceLineId::k_hi},
    {'Z', VoiceLineId::k_yes},
    {'X', VoiceLineId::k_no},
    {'C', VoiceLineId::k_sorry},
    {'V', VoiceLineId::k_help},
    {'B', VoiceLineId::k_bye},
}};

/// \brief The leaves of the Flag page.
constexpr std::array<KeyedLine, 6> k_flag_lines{{
    {'D', VoiceLineId::k_defend_our_flag},
    {'F', VoiceLineId::k_have_flag},
    {'G', VoiceLineId::k_give_flag},
    {'R', VoiceLineId::k_retrieve_flag},
    {'S', VoiceLineId::k_flag_secure},
    {'T', VoiceLineId::k_take_flag},
}};

/// \brief The leaves of the Taunt page.
constexpr std::array<KeyedLine, 5> k_taunt_lines{{
    {'A', VoiceLineId::k_too_bad},
    {'B', VoiceLineId::k_best_you_can},
    {'G', VoiceLineId::k_greatest},
    {'T', VoiceLineId::k_graceful},
    {'W', VoiceLineId::k_when_learn},
}};

/// \brief The leaves of the Compliment page.
constexpr std::array<KeyedLine, 5> k_compliment_lines{{
    {'A', VoiceLineId::k_awesome},
    {'G', VoiceLineId::k_good_game},
    {'C', VoiceLineId::k_nice_move},
    {'S', VoiceLineId::k_great_shot},
    {'R', VoiceLineId::k_you_rock},
}};

/// \brief A line whose menu cell shows a short label instead of its full text.
struct ShortLabel {
    VoiceLineId line = VoiceLineId::k_too_bad;
    std::string_view label;
};

/// \brief The lines whose full text does not fit a menu cell, with the label the cell shows.
constexpr std::array<ShortLabel, 7> k_short_labels{{
    {VoiceLineId::k_too_bad, "Too bad!"},
    {VoiceLineId::k_best_you_can, "Is that your best?"},
    {VoiceLineId::k_will_capture, "I'll capture!"},
    {VoiceLineId::k_clear_enemy_stand, "Clear their stand!"},
    {VoiceLineId::k_grab_time_query, "Grab time?"},
    {VoiceLineId::k_enemy_stand_clear, "Enemy stand clear"},
    {VoiceLineId::k_spot_capper, "Spot the capper!"},
}};

/// \brief A direction key of a role page.
struct DirectionKey {
    char key = 'W';
    VoiceDirection direction = VoiceDirection::k_front;
};

/// \brief The six direction keys, in grid order.
constexpr std::array<DirectionKey, 6> k_direction_keys{{
    {'Q', VoiceDirection::k_west},
    {'W', VoiceDirection::k_front},
    {'E', VoiceDirection::k_east},
    {'A', VoiceDirection::k_left},
    {'S', VoiceDirection::k_back},
    {'D', VoiceDirection::k_right},
}};

/// \brief The fixed lines of a role page's R, F and C keys, and its direction and time lines.
struct RoleLines {
    VoiceLineId r = VoiceLineId::k_will_capture;
    VoiceLineId f = VoiceLineId::k_clear_enemy_stand;
    VoiceLineId c = VoiceLineId::k_cover_me;
    std::optional<VoiceLineId> direction_line;
    std::optional<VoiceLineId> time_line;
};

/// \brief The direction of direction key `key`.
/// \pre `key` is one of k_direction_keys.
VoiceDirection directionOf(char key) {
    for (DirectionKey const& entry : k_direction_keys) {
        if (entry.key == key) return entry.direction;
    }
    return VoiceDirection::k_none;
}

/// \brief `word` with its first letter upper case.
std::string capitalized(std::string_view word) {
    std::string out{word};
    if (!out.empty()) out.front() = static_cast<char>(std::toupper(out.front()));
    return out;
}

/// \brief A call of `line` to the team over the radio.
VoiceCall teamRadio(VoiceLineId line) {
    return VoiceCall{line, VoiceAudience::k_team, VoicePlacement::k_radio};
}

/// \brief Adds a page entry `key` labelled `label` to `page`.
void addPage(Page& page, char key, std::string label) {
    page.entries.push_back({key, EntryKind::k_page, std::move(label), {}, {}});
}

/// \brief Adds a line leaf `key` saying `call` to `page`, with no stored label.
/// \pre voiceCallWellFormed(call).
void addSay(Page& page, char key, VoiceCall call) {
    page.entries.push_back({key, EntryKind::k_say, {}, call, {}});
}

/// \brief Adds an action leaf `key` labelled `label` to `page`.
void addAct(Page& page, char key, std::string label, PollAction action) {
    page.entries.push_back({key, EntryKind::k_act, std::move(label), {}, action});
}

/// \brief Adds each of `lines` to `page` with `audience` and `placement`.
void addLines(Page& page, std::span<KeyedLine const> lines, VoiceAudience audience,
              VoicePlacement placement) {
    for (KeyedLine const& keyed : lines) addSay(page, keyed.key, {keyed.line, audience, placement});
}

/// \brief Adds the digit row: '0'..'9' saying `base` with time_step 0..k_voice_time_steps.
void addDigits(Page& page, VoiceCall base) {
    for (std::uint8_t step = 0; step <= k_voice_time_steps; ++step) {
        VoiceCall call = base;
        call.time_step = step;
        addSay(page, static_cast<char>('0' + step), call);
    }
}

/// \brief The role page of `role` before the role rule: the capper's direction pages, or the
///   other roles' direction and digit leaves, then R, F and C; no entries for k_flex.
Page rolePage(PlayerRole role) {
    Page page{std::string{playerRoleName(role)}, {}};
    RoleLines lines;
    switch (role) {
        case PlayerRole::k_capper:
            lines = {VoiceLineId::k_will_capture, VoiceLineId::k_clear_enemy_stand,
                     VoiceLineId::k_cover_me, std::nullopt, VoiceLineId::k_grab_time};
            for (DirectionKey const& to : k_direction_keys) {
                addPage(page, to.key, "To " + std::string{voiceDirectionWord(to.direction)});
            }
            break;
        case PlayerRole::k_offense:
            lines = {VoiceLineId::k_will_attack, VoiceLineId::k_grab_time_query,
                     VoiceLineId::k_enemy_stand_clear, VoiceLineId::k_attack_via, std::nullopt};
            break;
        case PlayerRole::k_defense:
            lines = {VoiceLineId::k_will_defend, VoiceLineId::k_spot_capper,
                     VoiceLineId::k_our_stand_clear, VoiceLineId::k_roaming,
                     VoiceLineId::k_capper_incoming};
            break;
        case PlayerRole::k_on_flag:
            lines = {VoiceLineId::k_will_stay_on_flag, VoiceLineId::k_spot_capper,
                     VoiceLineId::k_our_stand_clear, VoiceLineId::k_incoming_from,
                     VoiceLineId::k_capper_incoming};
            break;
        case PlayerRole::k_flex:
            return page;
    }
    if (lines.direction_line.has_value()) {
        for (DirectionKey const& dir : k_direction_keys) {
            VoiceCall call = teamRadio(*lines.direction_line);
            call.direction = dir.direction;
            addSay(page, dir.key, call);
        }
    }
    if (lines.time_line.has_value()) addDigits(page, teamRadio(*lines.time_line));
    addSay(page, 'R', teamRadio(lines.r));
    addSay(page, 'F', teamRadio(lines.f));
    addSay(page, 'C', teamRadio(lines.c));
    return page;
}

/// \brief The root page under `available`.
Page rootPage(VoiceMenuAvailability const& available) {
    Page page{"Voice", {}};
    if (available.ready) {
        addAct(page, 'W', available.own_ready ? "Unready" : "Ready", PollAction::k_toggle_ready);
    }
    if (available.role.has_value()) {
        addPage(page, 'R', std::string{playerRoleName(*available.role)});
    }
    addPage(page, 'T', "Taunt");
    addPage(page, 'F', "Flag");
    addPage(page, 'G', "Global");
    addPage(page, 'C', "Compliment");
    addPage(page, 'V', "Vicinity");
    addPage(page, 'B', "Basics");
    if (available.vote) {
        addAct(page, 'Y', "Vote yes", PollAction::k_vote_yes);
        addAct(page, 'N', "Vote no", PollAction::k_vote_no);
    }
    return page;
}

/// \brief The page at `path` before pruning: its label and every entry its kind of page holds,
///   whether or not voiceCallAllowed admits a leaf or a page entry's sub-tree holds any leaf.
/// \pre `path` is "V", or a path to a page entry of the unpruned page at `path` minus its last
///   key (so a path below "VR" has `available.role` set).
Page rawPage(std::string_view path, VoiceMenuAvailability const& available) {
    if (path.size() == 1) return rootPage(available);
    Page page;
    switch (path[1]) {
        case 'V':
            page.label = "Vicinity";
            addLines(page, k_basic_lines, VoiceAudience::k_nearby, VoicePlacement::k_positional);
            break;
        case 'G':
            page.label = "Global";
            addLines(page, k_basic_lines, VoiceAudience::k_all, VoicePlacement::k_radio);
            break;
        case 'B':
            page.label = "Basics";
            addLines(page, k_basic_lines, VoiceAudience::k_team, VoicePlacement::k_radio);
            break;
        case 'F':
            page.label = "Flag";
            addLines(page, k_flag_lines, VoiceAudience::k_team, VoicePlacement::k_radio);
            break;
        case 'T':
            page.label = "Taunt";
            addLines(page, k_taunt_lines, VoiceAudience::k_all, VoicePlacement::k_radio);
            break;
        case 'C':
            page.label = "Compliment";
            addLines(page, k_compliment_lines, VoiceAudience::k_all, VoicePlacement::k_radio);
            break;
        default:
            if (path.size() == 2) {
                page = rolePage(*available.role);
            } else {
                VoiceDirection const to = directionOf(path[2]);
                std::string const to_word{voiceDirectionWord(to)};
                if (path.size() == 3) {
                    page.label = "To " + to_word;
                    for (DirectionKey const& from : k_direction_keys) {
                        if (from.direction == to) continue;
                        addPage(page, from.key,
                                "From " + std::string{voiceDirectionWord(from.direction)});
                    }
                    VoiceCall exit = teamRadio(VoiceLineId::k_grab_exit);
                    exit.direction = to;
                    addDigits(page, exit);
                } else {
                    VoiceDirection const from = directionOf(path[3]);
                    page.label = capitalized(voiceDirectionWord(from)) + " to " + to_word;
                    VoiceCall route = teamRadio(VoiceLineId::k_grab_route);
                    route.direction = to;
                    route.direction2 = from;
                    addDigits(page, route);
                }
            }
            break;
    }
    return page;
}

/// \brief One pruned page of the menu tree with the sub-tree of each of its page entries.
struct Node {
    char key = 'V';
    Page page;
    std::vector<Node> children;
};

/// \brief The pruned sub-tree at `path` under `available`, each of its pages built once.
/// \pre As rawPage.
/// \detail Builds the raw page, then each page entry's sub-tree by recursion; then drops the
///   line leaves voiceCallAllowed refuses for `available.role` and the page entries whose
///   sub-tree has no entries. `children` holds one Node per kept page entry, keyed by its key.
Node buildTree(std::string const& path, VoiceMenuAvailability const& available) {
    Node node{path.back(), rawPage(path, available), {}};
    for (Entry const& entry : node.page.entries) {
        if (entry.kind != EntryKind::k_page) continue;
        Node child = buildTree(path + entry.key, available);
        if (!child.page.entries.empty()) node.children.push_back(std::move(child));
    }
    std::erase_if(node.page.entries, [&](Entry const& entry) {
        if (entry.kind == EntryKind::k_say) return !voiceCallAllowed(entry.call, available.role);
        if (entry.kind == EntryKind::k_page) {
            return std::ranges::find(node.children, entry.key, &Node::key) == node.children.end();
        }
        return false;
    });
    return node;
}

/// \brief The entry of `page` for `key`; nullptr when it has none.
Entry const* entryFor(Page const& page, char key) {
    auto const it =
        std::ranges::find_if(page.entries, [key](Entry const& entry) { return entry.key == key; });
    return it == page.entries.end() ? nullptr : &*it;
}

/// \brief The child of `node` for page entry `key`.
/// \pre `node.page` has a page entry for `key`.
Node const& childFor(Node const& node, char key) {
    return *std::ranges::find(node.children, key, &Node::key);
}

/// \brief The page `path` opens under `available`; nullopt when voiceMenuOpen is false.
/// \detail Builds the tree from the root once and walks it down `path`.
std::optional<Page> pageAt(std::string_view path, VoiceMenuAvailability const& available) {
    if (path.empty() || path.front() != k_voice_menu_root.front()) return std::nullopt;
    Node const root = buildTree(std::string{k_voice_menu_root}, available);
    Node const* node = &root;
    for (std::size_t i = 1; i < path.size(); ++i) {
        Entry const* entry = entryFor(node->page, path[i]);
        if (entry == nullptr || entry->kind != EntryKind::k_page) return std::nullopt;
        node = &childFor(*node, path[i]);
    }
    return node->page;
}

/// \brief The path below the open page `path` (holding `node`) to the leaf saying `call`.
std::optional<std::string> searchFrom(std::string const& path, Node const& node,
                                      VoiceCall const& call) {
    for (Entry const& entry : node.page.entries) {
        std::string const next = path + entry.key;
        if (entry.kind == EntryKind::k_say && entry.call == call) return next;
        if (entry.kind != EntryKind::k_page) continue;
        if (std::optional<std::string> found = searchFrom(next, childFor(node, entry.key), call)) {
            return found;
        }
    }
    return std::nullopt;
}

/// \brief The view order of row key `key`: grid letters by index, then Y, N, the digits.
std::size_t rowRank(char key) {
    if (std::optional<std::size_t> const index = voiceGridIndex(key)) return *index;
    if (key == 'Y') return k_voice_grid_size;
    if (key == 'N') return k_voice_grid_size + 1;
    return k_voice_grid_size + 2;
}

}  // namespace

VoiceMenuAvailability voiceMenuAvailability(PollState const& state) {
    VoiceMenuAvailability available;
    available.vote = state.vote.has_value();
    available.ready = state.ready.has_value() && state.ready->own_counts;
    available.own_ready = state.ready.has_value() && state.ready->own_ready;
    return available;
}

bool voiceMenuOpen(std::string_view path, VoiceMenuAvailability const& available) {
    return pageAt(path, available).has_value();
}

VoiceMenuStep stepVoiceMenu(std::string_view path, char key,
                            VoiceMenuAvailability const& available) {
    std::optional<Page> const page = pageAt(path, available);
    if (!page.has_value()) return VoiceMenuMiss{};
    Entry const* entry = entryFor(*page, key);
    if (entry == nullptr) return VoiceMenuMiss{};
    switch (entry->kind) {
        case EntryKind::k_page:
            return VoiceMenuDescend{std::string{path} + key};
        case EntryKind::k_say:
            return VoiceMenuSay{entry->call};
        case EntryKind::k_act:
            return VoiceMenuAct{entry->action};
    }
    return VoiceMenuMiss{};
}

std::optional<std::string> voiceMenuPath(VoiceCall call) {
    if (!voiceCallWellFormed(call)) return std::nullopt;
    std::array<std::optional<PlayerRole>, 5> const roles{
        std::nullopt, PlayerRole::k_capper, PlayerRole::k_offense, PlayerRole::k_defense,
        PlayerRole::k_on_flag};
    for (std::optional<PlayerRole> const& role : roles) {
        VoiceMenuAvailability available;
        available.role = role;
        std::string const root{k_voice_menu_root};
        if (std::optional<std::string> found = searchFrom(root, buildTree(root, available), call)) {
            return found;
        }
    }
    return std::nullopt;
}

std::string voiceChatText(VoiceCall call) {
    std::string const text = voiceCallText(call);
    std::optional<std::string> const path = voiceMenuPath(call);
    if (!path.has_value()) return text;
    return "[" + *path + "] " + text;
}

std::string voiceMenuLabel(VoiceCall call) {
    auto const it = std::ranges::find(k_short_labels, call.line, &ShortLabel::line);
    if (it != k_short_labels.end()) return std::string{it->label};
    return voiceCallText(call);
}

VoiceMenuView voiceMenuView(std::string_view path, VoiceMenuAvailability const& available,
                            std::array<std::string, k_voice_grid_size> const& grid_keys) {
    VoiceMenuView view;
    std::optional<Page> const page = pageAt(path, available);
    if (!page.has_value()) return view;
    view.title = std::string{path} + " " + page->label;
    std::vector<Entry> entries = page->entries;
    std::ranges::stable_sort(entries, {}, [](Entry const& entry) { return rowRank(entry.key); });
    std::string const bracket = " [1-" + std::to_string(k_voice_time_steps) + ": " +
                                std::to_string(k_voice_time_step_s) + "-" +
                                std::to_string(k_voice_time_steps * k_voice_time_step_s) + " s]";
    for (Entry const& entry : entries) {
        if (entry.key >= '1' && entry.key <= '9') continue;
        if (entry.key == '0') {
            view.rows.push_back({'0', "0-9", voiceMenuLabel(entry.call) + bracket});
            continue;
        }
        std::string key{entry.key};
        if (std::optional<std::size_t> const index = voiceGridIndex(entry.key)) {
            key = grid_keys[*index].empty() ? std::string{"-"} : grid_keys[*index];
        }
        std::string label =
            entry.kind == EntryKind::k_say ? voiceMenuLabel(entry.call) : entry.label;
        view.rows.push_back({entry.key, std::move(key), std::move(label)});
    }
    return view;
}

}  // namespace unbound::ui
