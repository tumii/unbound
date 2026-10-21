#include "tools/bench/client_frame_work.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/knowledge.hpp"

namespace unbound::bench {

ClientFrameWork::ClientFrameWork()
    : m_knowledge(profile::ThreadProfileSettings{"knowledge", std::nullopt, 0,
                                                 toNanos(visibility::k_knowledge_period)}) {}

void ClientFrameWork::settle() { m_knowledge.waitIdle(); }

profile::ThreadCapture ClientFrameWork::knowledgeCapture() { return m_knowledge.capture(); }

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
        static_cast<void>(skiLockFaceNear(ego, map, worldSolids(map, world.deployables)));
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

    app::PreviewOverlays const* overlays = nullptr;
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
        overlays = &m_previews.update(frame, FrameScene{}, palette);
    }

    {
        profile::Scope const ballistic_tilt_scope("main.ballistic_tilt");
        if (!m_tilts.current(world.tick)) {
            std::vector<PlayerState> tilt_agents;
            tilt_agents.reserve(world.agents.size());
            tilt_agents.push_back(ego);
            tilt_agents.insert(tilt_agents.end(), others.begin(), others.end());
            static_cast<void>(m_tilts.update(world.tick, tilt_agents, map, constraint));
        }
    }
    return *overlays;
}

}  // namespace unbound::bench
