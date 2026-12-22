/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/bench/client_frame_work.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/app/ballistic_tilt.hpp"
#include "src/unbound/app/world_overlays.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/knowledge.hpp"

namespace unbound::bench {

namespace {

constexpr std::int64_t k_ns_per_ms = 1'000'000;

/// \brief The debris suits of `world` for `viewer_id` as `ClientFrameWork::run` documents.
std::vector<render::DebrisSuit> debrisSuitsOf(WorldState const& world,
                                              WorldPresentation const* presentation,
                                              std::uint64_t viewer_id,
                                              DebrisBenchOptions const& options) {
    bool const vanished =
        options.vanish_ms.has_value() && toNanos(world.tick) >= *options.vanish_ms * k_ns_per_ms;
    std::vector<render::DebrisSuit> suits;
    suits.reserve(world.agents.size());
    for (PlayerState const& agent : world.agents) {
        if (vanished && agent.spawn.agent_id != viewer_id) continue;
        suits.push_back(render::DebrisSuit{
            .state = agent,
            .presentation = presentation != nullptr
                                ? presentationOf(*presentation, agent.spawn.agent_id)
                                : AgentPresentation{},
            .aim = weaponAimOf(agent),
            .motion = BodyMotion{},
            .body_color = RenderColor{0.8F, 0.8F, 0.8F, 1.0F},
            .armor_color = RenderColor{0.4F, 0.4F, 0.4F, 1.0F},
            .effect_color = RenderColor{0.2F, 0.6F, 1.0F, 1.0F}});
    }
    return suits;
}

}  // namespace

ClientFrameWork::ClientFrameWork(DebrisBenchOptions debris)
    : m_debris_options(debris),
      m_knowledge(profile::ThreadProfileSettings{"knowledge", std::nullopt, 0,
                                                 toNanos(visibility::k_knowledge_period)}),
      m_overlays(profile::ThreadProfileSettings{"overlays", std::nullopt, 0,
                                                profile::k_main_frame_budget_ns}) {}

void ClientFrameWork::startDebrisWorker(GameMap const& map) {
    if (!m_debris_options.enabled || m_debris_worker.has_value()) return;
    m_debris_worker.emplace(map, profile::ThreadProfileSettings{"debris", std::nullopt, 0,
                                                                profile::k_main_frame_budget_ns});
}

void ClientFrameWork::settle() {
    m_knowledge.waitIdle();
    m_overlays.waitIdle();
    if (m_debris_worker.has_value()) m_debris_worker->waitIdle();
}

std::optional<profile::ThreadCapture> ClientFrameWork::debrisCapture() {
    if (!m_debris_options.enabled) return std::nullopt;
    if (!m_debris_worker.has_value())
        return profile::ThreadCapture{
            .thread_name = "debris", .budget_ns = profile::k_main_frame_budget_ns, .frames = {}};
    return m_debris_worker->capture();
}

profile::ThreadCapture ClientFrameWork::knowledgeCapture() { return m_knowledge.capture(); }

profile::ThreadCapture ClientFrameWork::overlaysCapture() { return m_overlays.capture(); }

app::PreviewOverlays const& ClientFrameWork::run(WorldState const& world,
                                                 WorldPresentation const* presentation,
                                                 std::uint64_t viewer_id,
                                                 PlayerControls const& held, GameMap const& map) {
    auto const ego_it = std::ranges::find_if(world.agents, [viewer_id](PlayerState const& agent) {
        return agent.spawn.agent_id == viewer_id;
    });
    PlayerState const& ego = *ego_it;
    std::vector<PlayerState> others;
    others.reserve(world.agents.size());
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id != viewer_id) others.push_back(agent);
    }
    MovementConstraint const constraint = effectiveConstraint(world);

    {
        profile::Scope const ski_lock_face_scope("main.ski_lock_face");
        std::vector<StructurePrimitive> const deployable_solids =
            deployableSolids(world.deployables);
        SolidSet const solids{map, deployable_solids};
        static_cast<void>(skiLockFaceNear(ego, map, solids));
    }

    TeamKnowledge const* knowledge = nullptr;
    {
        profile::Scope const knowledge_scope("main.knowledge");
        std::optional<KnowledgeSide> const side =
            knowledgeSideFor(true, viewer_id, ego.spawn.team_id);
        if (side.has_value()) {
            m_knowledge.collect();
            if (m_knowledge.wants(world.tick, *side)) {
                m_knowledge.submit(
                    world, std::shared_ptr<GameMap const>(std::shared_ptr<GameMap const>{}, &map),
                    *side);
            }
            knowledge = &m_knowledge.knowledgeFor(*side, world.tick);
        }
    }

    FrameScene scene;
    scene.ego = ego;
    scene.ego_has_body = true;
    {
        profile::Scope const previews_scope("main.previews");
        app::PreviewFrame frame;
        frame.tick = world.tick;
        frame.map = &map;
        frame.constraint = constraint;
        frame.ego_has_body = true;
        frame.ego = ego;
        frame.others = &others;
        frame.deployables = &world.deployables;
        frame.flags = &world.flags;
        frame.held = held;
        frame.show_path = false;
        frame.presentation = presentation;
        frame.knowledge = knowledge;
        ColorPalette const palette =
            buildColorPalette(ColorSettings{}, ColorViewer{viewer_id, ego.spawn.team_id});
        app::PreviewOverlays const& frame_part = m_previews.update(frame, FrameScene{}, palette);
        m_overlays.collect();
        if (m_overlays.wants(world.tick)) {
            std::optional<TeamKnowledge> knowledge_copy;
            if (knowledge != nullptr) knowledge_copy = *knowledge;
            m_overlays.submit(
                app::previewWorld(frame),
                std::shared_ptr<GameMap const>(std::shared_ptr<GameMap const>{}, &map), constraint,
                true, viewer_id,
                std::shared_ptr<WorldPresentation const>(std::shared_ptr<WorldPresentation const>{},
                                                         presentation),
                std::move(knowledge_copy), frame_part.lasered_agent);
        }
        m_assembled =
            app::assembleOverlays(frame_part, m_overlays.held(), FrameScene{}, palette, false);
    }

    {
        profile::Scope const ballistic_tilt_scope("main.ballistic_tilt");
        app::WorldOverlayParts const* const parts = m_overlays.held();
        scene.ballistic_tilts = parts != nullptr ? parts->tilts : std::vector<BallisticTilt>{};
        scene.crosshair_launch_elevation_rad =
            app::crosshairLaunchElevation(scene.ballistic_tilts, app::crosshairOwner(scene));
        scene.crosshair_out_of_reach =
            app::crosshairOutOfReach(scene.ballistic_tilts, app::crosshairOwner(scene));
        scene.crosshair_max_range_elevation_rad =
            app::crosshairMaxRangeElevation(scene, m_max_range);
    }

    if (m_debris_options.enabled) {
        profile::Scope const debris_scope("main.debris");
        std::vector<render::DebrisSuit> const suits =
            debrisSuitsOf(world, presentation, viewer_id, m_debris_options);
        startDebrisWorker(map);
        m_debris_pieces = m_debris_worker->update(suits, world.explosions, toNanos(world.tick), 0);
    }
    return m_assembled;
}

}  // namespace unbound::bench
