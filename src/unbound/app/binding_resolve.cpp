#include "src/unbound/app/binding_resolve.hpp"

#include <cstdio>

namespace unbound::app {

SDL_Scancode resolveScancode(std::string const& name) {
    if (name.empty()) return SDL_SCANCODE_UNKNOWN;
    SDL_Scancode const code = SDL_GetScancodeFromName(name.c_str());
    if (code == SDL_SCANCODE_UNKNOWN) {
        std::printf("[config] unknown key name '%s' -- left unbound\n", name.c_str());
    }
    return code;
}

void resolveBinding(unbound::GameConfig::Binding const& binding, SDL_Scancode (&out)[2]) {
    out[0] = resolveScancode(binding.primary);
    out[1] = resolveScancode(binding.secondary);
}

SDL_MouseButtonFlags mouseMaskForName(std::string const& name) {
    if (name == "Mouse Left") return SDL_BUTTON_LMASK;
    if (name == "Mouse Middle") return SDL_BUTTON_MMASK;
    if (name == "Mouse Right") return SDL_BUTTON_RMASK;
    if (name == "Mouse X1") return SDL_BUTTON_X1MASK;
    if (name == "Mouse X2") return SDL_BUTTON_X2MASK;
    return 0;
}

std::uint8_t wheelMaskForName(std::string const& name) {
    if (name == "Mouse Wheel Up") return unbound::k_wheel_up_bit;
    if (name == "Mouse Wheel Down") return unbound::k_wheel_down_bit;
    return 0;
}

void resolveAction(unbound::GameConfig::Binding const& binding,
                   unbound::InputBindings::Action* out) {
    out->keys[0] = SDL_SCANCODE_UNKNOWN;
    out->keys[1] = SDL_SCANCODE_UNKNOWN;
    out->mouse_mask = 0;
    out->wheel_mask = 0;
    int key_slot = 0;
    for (std::string const* name : {&binding.primary, &binding.secondary}) {
        if (name->empty()) continue;
        SDL_MouseButtonFlags const mouse_mask = mouseMaskForName(*name);
        std::uint8_t const wheel_mask = wheelMaskForName(*name);
        if (mouse_mask != 0) {
            out->mouse_mask |= mouse_mask;
        } else if (wheel_mask != 0) {
            out->wheel_mask |= wheel_mask;
        } else {
            out->keys[key_slot++] = resolveScancode(*name);
        }
    }
}

bool matchesBinding(SDL_Scancode pressed, SDL_Scancode const (&slots)[2]) {
    if (pressed == SDL_SCANCODE_UNKNOWN) return false;
    return pressed == slots[0] || pressed == slots[1];
}

bool matchesBinding(std::uint32_t pressed, std::uint32_t const (&slots)[2]) {
    if (pressed == SDL_SCANCODE_UNKNOWN) return false;
    return pressed == slots[0] || pressed == slots[1];
}

}  // namespace unbound::app
