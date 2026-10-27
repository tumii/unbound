#include "src/unbound/input/keymap.hpp"

#include <cmath>
#include <optional>

#include "unbound/common/angle.hpp"
#include "unbound/game/loadout.hpp"

namespace unbound {

namespace {

double axisValue(bool positive, bool negative) {
    if (positive && !negative) return 1.0;
    if (negative && !positive) return -1.0;
    return 0.0;
}

bool risingEdge(bool level, bool prev_level) { return level && !prev_level; }

// The next/previous OCCUPIED slot, cyclically, skipping empty ones -- returns `current`
// unchanged if no other slot is occupied.
std::uint8_t nextOccupiedSlot(std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
                              std::uint8_t current, int direction) {
    int const n = static_cast<int>(k_inventory_slot_count);
    for (int step = 1; step < n; ++step) {
        int const next = ((static_cast<int>(current) + direction * step) % n + n) % n;
        if (weapons[static_cast<std::size_t>(next)] != weapon::WeaponType::k_none) {
            return static_cast<std::uint8_t>(next);
        }
    }
    return current;
}

}  // namespace

PlayerInputState KeyMapper::map(ActionLevels const& levels, EgoContext const& ego,
                                KeymapSettings const& settings, TickPoint now,
                                Vec3d const& aim_world_target, MouseLookAngles const& view) {
    auto const at = [&](InputAction action) { return levels[static_cast<std::size_t>(action)]; };

    bool const can_jump = ego.has_body && (ego.grounded || ego.attached);
    bool const up = at(InputAction::k_up) || at(InputAction::k_up_jump) ||
                    (at(InputAction::k_up_jump_jet) && !can_jump);
    bool const down = at(InputAction::k_down) || at(InputAction::k_ski_down);
    bool const jump = at(InputAction::k_jump) || at(InputAction::k_up_jump) ||
                      (at(InputAction::k_up_jump_jet) && can_jump);
    bool const ski = at(InputAction::k_ski) || at(InputAction::k_ski_down);
    bool const jet = at(InputAction::k_jet) || (at(InputAction::k_up_jump_jet) && !can_jump);
    bool const attach_key = at(InputAction::k_attach);

    PlayerInputState out;
    out.controls.move_left = at(InputAction::k_move_left);
    out.controls.move_right = at(InputAction::k_move_right);
    out.controls.move_forward = at(InputAction::k_move_forward);
    out.controls.move_back = at(InputAction::k_move_back);

    out.controls.jet_held = jet;
    std::int8_t thrust_z = 0;
    if (up) thrust_z += 1;
    if (down && settings.jet_down_enabled) thrust_z -= 1;
    out.controls.thrust_z = thrust_z;

    out.intents.jump_pressed = risingEdge(jump, m_prev_jump);
    out.controls.ski_held = ski;

    double const dir_x = axisValue(out.controls.move_right, out.controls.move_left);
    double const dir_f = axisValue(out.controls.move_forward, out.controls.move_back);
    double const cos_yaw = std::cos(view.yaw_radians);
    double const sin_yaw = std::sin(view.yaw_radians);
    double const move_world_x = cos_yaw * dir_f + sin_yaw * dir_x;
    double const move_world_y = sin_yaw * dir_f - cos_yaw * dir_x;
    bool const facing_engage =
        settings.attach_with_direction && ego.facing_face_normal.has_value() &&
        (-(ego.facing_face_normal->x) * move_world_x - (ego.facing_face_normal->y) * move_world_y >
         0.0);
    bool const engage = attach_key || (settings.attach_with_ski && ski) || facing_engage;
    std::optional<FaceDir> const face = horizontalFaceDir(ego);
    bool const lock_lost = !ego.attached && m_prev_attached;
    bool const jump_off = out.intents.jump_pressed && ego.attached;
    if (settings.attach_mode == AttachMode::k_side) {
        out.controls.attach_held =
            sideLatch(levels, face, ski, cos_yaw, sin_yaw, lock_lost, jump_off);
    } else {
        bool const engage_rose = risingEdge(engage, m_prev_engage);
        liftRearmBlock(face, engage_rose);
        if (settings.attach_mode == AttachMode::k_toggle) {
            if (engage_rose) m_attach_toggled = !m_attach_toggled;
            if (ego.has_body && lock_lost) m_attach_toggled = false;
        }
        if (lock_lost || jump_off) {
            setRearmBlock(face);
            m_attach_toggled = false;
        }
        bool const level = settings.attach_mode == AttachMode::k_hold ? engage : m_attach_toggled;
        out.controls.attach_held = level && !m_rearm_block;
    }
    if (face.has_value()) m_last_face = face;

    bool const jet_rising = risingEdge(jet, m_prev_jet);
    out.intents.dash_pressed = false;
    if (jet_rising) {
        if (m_last_jet_rise.has_value() &&
            now - *m_last_jet_rise <= settings.dash_double_tap_window) {
            out.intents.dash_pressed = true;
        }
        m_last_jet_rise = now;
    }
    if (out.intents.dash_pressed && !settings.dash_while_carrying &&
        ego.arm_item == ArmItem::k_flag) {
        out.intents.dash_pressed = false;
    }

    out.controls.fire_held = at(InputAction::k_fire);
    out.intents.fire_pressed = risingEdge(out.controls.fire_held, m_prev_fire);
    out.intents.melee_pressed = risingEdge(at(InputAction::k_melee_attack), m_prev_melee);
    out.intents.reload_pressed = risingEdge(at(InputAction::k_reload), m_prev_reload);
    bool const arm_is_weapon =
        ego.arm_item == ArmItem::k_weapon &&
        ego.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] != weapon::WeaponType::k_none;
    out.intents.throw_held = at(InputAction::k_throw) && !arm_is_weapon;

    if (m_seen_ego_slot && ego.current_slot != m_prev_ego_slot) {
        m_last_slot = m_prev_ego_slot;
    }
    m_prev_ego_slot = ego.current_slot;
    m_seen_ego_slot = true;

    bool weapon_event = false;
    std::uint8_t desired_slot = ego.current_slot;
    for (std::uint8_t n = 1; n <= 4; ++n) {
        InputAction const action = static_cast<InputAction>(
            static_cast<std::size_t>(InputAction::k_weapon_slot_1) + (n - 1));
        if (!risingEdge(levels[static_cast<std::size_t>(action)],
                        m_prev_levels[static_cast<std::size_t>(action)])) {
            continue;
        }
        if (std::optional<std::uint8_t> const slot = nthWeaponSlot(ego.weapons, n)) {
            desired_slot = *slot;
            weapon_event = true;
        }
    }
    if (risingEdge(at(InputAction::k_weapon_slot_melee),
                   m_prev_levels[static_cast<std::size_t>(InputAction::k_weapon_slot_melee)])) {
        desired_slot = 0;
        weapon_event = true;
    }
    if (arm_is_weapon &&
        (risingEdge(at(InputAction::k_throw),
                    m_prev_levels[static_cast<std::size_t>(InputAction::k_throw)]) ||
         risingEdge(at(InputAction::k_weapon_slot_arm),
                    m_prev_levels[static_cast<std::size_t>(InputAction::k_weapon_slot_arm)]))) {
        desired_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
        weapon_event = true;
    }
    if (risingEdge(at(InputAction::k_weapon_next),
                   m_prev_levels[static_cast<std::size_t>(InputAction::k_weapon_next)])) {
        desired_slot = nextOccupiedSlot(ego.weapons, ego.current_slot, +1);
        weapon_event = true;
    }
    if (risingEdge(at(InputAction::k_weapon_prev),
                   m_prev_levels[static_cast<std::size_t>(InputAction::k_weapon_prev)])) {
        desired_slot = nextOccupiedSlot(ego.weapons, ego.current_slot, -1);
        weapon_event = true;
    }
    if (risingEdge(at(InputAction::k_weapon_last),
                   m_prev_levels[static_cast<std::size_t>(InputAction::k_weapon_last)])) {
        desired_slot = m_last_slot;
        weapon_event = true;
    }
    out.intents.select_slot =
        weapon_event ? std::optional<std::uint8_t>(desired_slot) : std::nullopt;

    out.controls.tick = now;
    out.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(aim_world_target.x)),
                               exactLengthFromMm(std::llround(aim_world_target.y)),
                               exactLengthFromMm(std::llround(aim_world_target.z))};
    out.controls.view_yaw = yawToQuantum(view.yaw_radians);
    out.controls.view_pitch = pitchToQuantum(view.pitch_radians);

    m_prev_levels = levels;
    m_prev_jump = jump;
    m_prev_jet = jet;
    m_prev_fire = out.controls.fire_held;
    m_prev_melee = at(InputAction::k_melee_attack);
    m_prev_reload = at(InputAction::k_reload);
    m_prev_engage = engage;
    m_prev_attached = ego.attached;

    return out;
}

std::optional<KeyMapper::FaceDir> KeyMapper::horizontalFaceDir(EgoContext const& ego) {
    if (!ego.facing_face_normal.has_value()) return std::nullopt;
    double const horizontal = std::hypot(ego.facing_face_normal->x, ego.facing_face_normal->y);
    if (horizontal <= 0.0) return std::nullopt;
    return FaceDir{ego.facing_face_normal->x / horizontal, ego.facing_face_normal->y / horizontal};
}

// ISSUE 26-10-27-08 Attach flow leftovers: test strength, toggle guard, attach-key re-arm
void KeyMapper::setRearmBlock(std::optional<FaceDir> const& face) {
    m_rearm_block = true;
    m_rearm_face = face.has_value() ? face : m_last_face;
}

void KeyMapper::liftRearmBlock(std::optional<FaceDir> const& face, bool engage_rose) {
    if (!m_rearm_block) return;
    bool const face_changed =
        !face.has_value() || !m_rearm_face.has_value() ||
        face->x * m_rearm_face->x + face->y * m_rearm_face->y < k_side_attach_min_cos;
    if (face_changed || engage_rose) m_rearm_block = false;
}

bool KeyMapper::sideLatch(ActionLevels const& levels, std::optional<FaceDir> const& face, bool ski,
                          double cos_yaw, double sin_yaw, bool lock_lost, bool jump_off) {
    auto const at = [&](InputAction action) { return levels[static_cast<std::size_t>(action)]; };
    auto const rose = [&](InputAction action) {
        auto const index = static_cast<std::size_t>(action);
        return risingEdge(levels[index], m_prev_levels[index]);
    };
    bool const prev_ski = m_prev_levels[static_cast<std::size_t>(InputAction::k_ski)] ||
                          m_prev_levels[static_cast<std::size_t>(InputAction::k_ski_down)];
    bool toward = false;
    bool toward_rose = false;
    bool away_held = false;
    bool away_rose = false;
    bool forward_ok = false;
    if (face.has_value()) {
        double const right_toward_normal = sin_yaw * face->x - cos_yaw * face->y;
        auto const judge = [&](InputAction key, double toward_normal) {
            if (!at(key)) return;
            if (-toward_normal >= k_side_attach_min_cos) {
                toward = true;
                if (rose(key)) toward_rose = true;
            }
            if (toward_normal >= k_side_attach_min_cos) {
                away_held = true;
                if (rose(key)) away_rose = true;
            }
        };
        judge(InputAction::k_move_right, right_toward_normal);
        judge(InputAction::k_move_left, -right_toward_normal);
        forward_ok = at(InputAction::k_move_forward) &&
                     cos_yaw * face->x + sin_yaw * face->y < k_side_attach_min_cos;
    }
    bool const engage_rose =
        risingEdge(ski, prev_ski) || rose(InputAction::k_move_forward) || toward_rose;
    liftRearmBlock(face, engage_rose);
    if (ski && face.has_value() && (toward || forward_ok) && !away_held && !m_rearm_block) {
        m_side_latched = true;
    }
    if (!ski || away_rose || lock_lost || jump_off) m_side_latched = false;
    if (away_rose || lock_lost || jump_off) setRearmBlock(face);
    return m_side_latched;
}

void KeyMapper::reset() {
    m_prev_levels.fill(true);
    m_prev_jump = true;
    m_prev_jet = true;
    m_prev_fire = true;
    m_prev_melee = true;
    m_prev_reload = true;
    m_prev_engage = true;
    m_prev_attached = false;
    m_attach_toggled = false;
    m_side_latched = false;
    m_rearm_block = false;
    m_rearm_face.reset();
    m_last_face.reset();
    m_seen_ego_slot = false;
    m_prev_ego_slot = 0;
    m_last_slot = 0;
    m_last_jet_rise.reset();
}

}  // namespace unbound
