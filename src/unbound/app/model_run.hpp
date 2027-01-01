/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/serve/model_shot_spec.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/state/agent_presentation.hpp"

// The live world behind the model viewer: one suit on the viewer stage whose description may change
// with every frame.
namespace unbound::app {

/// \brief The most time one ModelRun::update steps its world, ns.
inline constexpr std::int64_t k_model_run_max_step_ns = 100'000'000;

/// \brief One suit on the viewer's stage that lives on while its description changes: what the live
///   model viewer shows. No renderer and no clock of its own.
/// \detail The suit stands where buildModelShotWorld puts it for as long as it is updated, and
///   keeps a flag it carries.
class ModelRun {
   public:
    /// \brief A run that shows nothing until its first update.
    ModelRun();

    /// \brief Makes `spec` the shown one and lets `elapsed_ns` pass.
    /// \detail The first call, and every call whose suit, loadout tokens, team or flag differ from
    ///   the last accepted spec's, starts a new world: buildModelShotWorld with an agent id no
    ///   earlier world of this run had, stepped `settle_ms`; `elapsed_ns` is then not used. Any
    ///   other call steps the present world by the whole ticks that `elapsed_ns`, held within 0 and
    ///   k_model_run_max_step_ns, and the remainder of earlier calls come to. Each tick holds the
    ///   spec's look and asks for its in-hand slot (`ModelInHand::k_default`: defaultSpawnSlot of
    ///   the loadout) while another one is current, so a changed `in_hand` plays the game's slot
    ///   switch. The other keys change no world. A new world starts without a remainder.
    /// \return Empty when `spec` is shown. modelShotSpecError's text when that is not empty;
    ///   nothing has changed then, and the spec before stays the last accepted one and the shown
    ///   one. "camera_at and look_at coincide" when modelShotCameraIfDefined has no camera; the
    ///   world has moved on then and `spec` is the last accepted one.
    [[nodiscard]] std::string update(ModelShotSpec const& spec, std::int64_t elapsed_ns);

    /// \brief modelShotScene of the shown spec at the run's present time (the world's tick plus the
    ///   remainder not yet stepped).
    /// \pre At least one update returned an empty string, and no update after the last such one
    ///   returned "camera_at and look_at coincide". A spec refused with modelShotSpecError's text
    ///   does not matter: the scene is then still the one of the spec before.
    [[nodiscard]] FrameScene scene(ColorPalette const& palette) const;

    /// \brief The present world.
    /// \pre At least one update returned an empty string.
    [[nodiscard]] WorldState const& world() const;

   private:
    /// \brief Steps the world by `ticks` physics ticks under the last accepted spec.
    void stepTicks(std::int64_t ticks);

    GameMap m_map;
    /// The last accepted spec; empty before the first one.
    std::optional<ModelShotSpec> m_spec;
    std::uint64_t m_last_agent_id = 0;
    WorldState m_world;
    WorldPresentation m_presentation;
    /// Time passed since the world's tick, below one tick.
    std::int64_t m_remainder_ns = 0;
    std::optional<CameraPose> m_camera;
};

}  // namespace unbound::app
