#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <chrono>
#include <cstdio>
#include <thread>

#include "src/fpsz/input/input_sampler.hpp"
#include "src/fpsz/physics/physics_world.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/render/renderer.hpp"
#include "src/fpsz/sync/snapshot_buffer.hpp"

namespace {

constexpr int kWindowWidth = 1280;
constexpr int kWindowHeight = 720;
constexpr std::int64_t kTickNs = 10'000'000;  // 100 Hz

void RunPhysicsThread(std::stop_token stop_token,
                       fpsz::SnapshotBuffer<fpsz::PlayerInputState>* input_buffer,
                       fpsz::SnapshotBuffer<fpsz::PlayerState>* state_buffer) {
    fpsz::PlayerState state;
    state.position = fpsz::Vec2i{0, 0};
    state_buffer->publish(state);

    auto next_tick = std::chrono::steady_clock::now();
    while (!stop_token.stop_requested()) {
        const fpsz::PlayerInputState input = input_buffer->read();
        state = fpsz::step(state, input);
        state_buffer->publish(state);

        next_tick += std::chrono::nanoseconds(kTickNs);
        std::this_thread::sleep_until(next_tick);
    }
}

}  // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("fpsz poc", kWindowWidth, kWindowHeight, 0, &window,
                                      &renderer)) {
        std::printf("SDL_CreateWindowAndRenderer failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    const fpsz::Camera camera = fpsz::MakeDefaultCamera(kWindowWidth, kWindowHeight);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    fpsz::SnapshotBuffer<fpsz::PlayerInputState> input_buffer;
    fpsz::SnapshotBuffer<fpsz::PlayerState> state_buffer;
    std::jthread physics_thread(RunPhysicsThread, &input_buffer, &state_buffer);

    int frame_count = 0;
    double fps = 0.0;
    auto fps_window_start = std::chrono::steady_clock::now();
    const auto start_time = std::chrono::steady_clock::now();

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE) {
                running = false;
            }
        }

        const std::int64_t now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                                         std::chrono::steady_clock::now() - start_time)
                                         .count();
        const fpsz::PlayerInputState input = fpsz::SampleInput(now_ns);
        input_buffer.publish(input);

        const fpsz::PlayerState snapshot = state_buffer.read();

        ++frame_count;
        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - fps_window_start).count();
        if (elapsed >= 1.0) {
            fps = frame_count / elapsed;
            frame_count = 0;
            fps_window_start = now;
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        ImGui::Begin("Player Debug", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Text("controls: A/D move, Ctrl jump, Space ski, W jet");
        ImGui::Text("render fps: %.1f (physics fixed at 100 Hz)", fps);
        ImGui::Text("position: x=%lld mm  z=%lld mm",
                    static_cast<long long>(snapshot.position.x),
                    static_cast<long long>(snapshot.position.z));
        ImGui::Text("velocity: x=%lld mm/s  z=%lld mm/s",
                    static_cast<long long>(snapshot.velocity.x),
                    static_cast<long long>(snapshot.velocity.z));
        ImGui::Text("energy: %.1f%%", snapshot.energy_milli / 1000.0);
        ImGui::Text("grounded=%d jetting=%d", snapshot.grounded, snapshot.jetting);
        ImGui::End();

        ImGui::Render();

        SDL_SetRenderDrawColor(renderer, 20, 20, 30, 255);
        SDL_RenderClear(renderer);
        fpsz::DrawGround(renderer, camera, kWindowWidth, kWindowHeight);
        fpsz::DrawPlayer(renderer, camera, snapshot);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        SDL_RenderPresent(renderer);
    }

    physics_thread.request_stop();
    physics_thread.join();

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
