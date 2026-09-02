#include "src/unbound/config/game_config_fields.hpp"

#include "src/unbound/world/game_mode.hpp"

namespace unbound {

std::vector<FieldDescriptor> const& fieldDescriptors() {
    static std::vector<FieldDescriptor> const k_table = {
        {"window_width", ConfigSection::k_graphics,
         IntField{&GameConfig::window_width, 320, 16384}},
        {"window_height", ConfigSection::k_graphics,
         IntField{&GameConfig::window_height, 240, 16384}},
        {"max_render_fps", ConfigSection::k_graphics,
         DoubleField{&GameConfig::max_render_fps, 30.0, 240.0}},
        {"master_volume_percent", ConfigSection::k_graphics,
         IntField{&GameConfig::master_volume_percent, 0, 100}},
        {"render_mode", ConfigSection::k_graphics,
         EnumField{&GameConfig::render_mode, {"2d", "3d"}}},
        {"view_mode", ConfigSection::k_graphics,
         EnumField{&GameConfig::view_mode, {"side", "third", "first"}}},

        {"player_name", ConfigSection::k_player, StringField{&GameConfig::player_name}},
        {"player_color", ConfigSection::k_player,
         ColorField{&GameConfig::player_color_r, &GameConfig::player_color_g,
                    &GameConfig::player_color_b}},
        {"effect_color", ConfigSection::k_player,
         ColorField{&GameConfig::effect_color_r, &GameConfig::effect_color_g,
                    &GameConfig::effect_color_b}},
        {"player_uid", ConfigSection::k_player, StringField{&GameConfig::player_uid}},

        {"map_path", ConfigSection::k_server, StringField{&GameConfig::map_path}},
        {"net_port", ConfigSection::k_server, IntField{&GameConfig::net_port, 1, 65535}},
        {"server_name", ConfigSection::k_server, StringField{&GameConfig::server_name}},
        {"max_players", ConfigSection::k_server, IntField{&GameConfig::max_players, 1, 64}},
        {"server_clamp", ConfigSection::k_server,
         EnumField{&GameConfig::server_clamp, {"none", "y0"}}},
        {"respawn_delay_s", ConfigSection::k_server,
         DoubleField{&GameConfig::respawn_delay_s, 0.0, 10.0}},
        {"game_mode", ConfigSection::k_server,
         EnumField{&GameConfig::game_mode,
                   {"roam", "duel", "shootout", "arena", "tdm", "ctf", "control", "roughball"}}},
        {"team_count", ConfigSection::k_server, IntField{&GameConfig::team_count, 0, k_max_teams}},
        {"score_limit", ConfigSection::k_server, IntField{&GameConfig::score_limit, 0, 1'000'000}},
        {"time_limit_s", ConfigSection::k_server,
         IntField{&GameConfig::time_limit_s, 0, 24 * 60 * 60}},
        {"warmup_s", ConfigSection::k_server, IntField{&GameConfig::warmup_s, 0, 3600}},
        {"intermission_s", ConfigSection::k_server, IntField{&GameConfig::intermission_s, 0, 3600}},
        {"friendly_fire", ConfigSection::k_server, IntField{&GameConfig::friendly_fire, 0, 1}},
        {"bots", ConfigSection::k_server, IntField{&GameConfig::bots, 0, 32}},
        {"bot_team", ConfigSection::k_server,
         IntField{&GameConfig::bot_team, 0, static_cast<int>(k_max_teams)}},

        {"mouse_dpi", ConfigSection::k_input, IntField{&GameConfig::mouse_dpi, 100, 32000}},
        {"mouse_cm_per_360", ConfigSection::k_input,
         DoubleField{&GameConfig::mouse_cm_per_360, 1.0, 200.0}},

        {"bind_move_left", ConfigSection::k_input, BindingField{&GameConfig::bind_move_left}},
        {"bind_move_right", ConfigSection::k_input, BindingField{&GameConfig::bind_move_right}},
        {"bind_move_forward", ConfigSection::k_input, BindingField{&GameConfig::bind_move_forward}},
        {"bind_move_back", ConfigSection::k_input, BindingField{&GameConfig::bind_move_back}},
        {"bind_jump", ConfigSection::k_input, BindingField{&GameConfig::bind_jump}},
        {"bind_ski", ConfigSection::k_input, BindingField{&GameConfig::bind_ski}},
        {"bind_jet", ConfigSection::k_input, BindingField{&GameConfig::bind_jet}},
        {"bind_toggle_view", ConfigSection::k_input, BindingField{&GameConfig::bind_toggle_view}},
        {"bind_toggle_slice_view", ConfigSection::k_input,
         BindingField{&GameConfig::bind_toggle_slice_view}},
        {"bind_weapon_1", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_1}},
        {"bind_weapon_2", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_2}},
        {"bind_weapon_3", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_3}},
        {"bind_weapon_4", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_4}},
        {"bind_weapon_5", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_5}},
        {"bind_weapon_next", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_next}},
        {"bind_weapon_prev", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_prev}},
        {"bind_weapon_last", ConfigSection::k_input, BindingField{&GameConfig::bind_weapon_last}},
        {"bind_open_menu", ConfigSection::k_input, BindingField{&GameConfig::bind_open_menu}},
        {"bind_respawn", ConfigSection::k_input, BindingField{&GameConfig::bind_respawn}},
        {"bind_map", ConfigSection::k_input, BindingField{&GameConfig::bind_map}},
        {"bind_chat", ConfigSection::k_input, BindingField{&GameConfig::bind_chat}},
        {"bind_chat_team", ConfigSection::k_input, BindingField{&GameConfig::bind_chat_team}},
        {"bind_screenshot", ConfigSection::k_input, BindingField{&GameConfig::bind_screenshot}},

        {"screenshot_dir", ConfigSection::k_graphics, StringField{&GameConfig::screenshot_dir}},
    };
    return k_table;
}

}  // namespace unbound
