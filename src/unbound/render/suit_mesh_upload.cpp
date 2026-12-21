/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/suit_mesh_upload.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_tuck.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/arm_mesh.hpp"
#include "src/unbound/render/core_beard.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/flag_mesh.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/seat_carry.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"

namespace unbound::render {

namespace {

constexpr std::size_t k_suit_count = SuitMeshTable::k_suits;

/// \brief The suits in the order the upload lists them.
constexpr std::array<suit::SuitType, 3> k_upload_suits{
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

/// \brief The suits in the order the builder's workers take their faction items: the slowest first.
constexpr std::array<suit::SuitType, 3> k_build_suits{
    suit::SuitType::k_heavy, suit::SuitType::k_light, suit::SuitType::k_medium};

/// \brief The first faction whose `factionStyle(...).mesh` equals faction `f`'s; `f` itself when
///   no earlier faction has it.
[[nodiscard]] std::size_t twinOf(std::size_t f) {
    SuitMeshStyle const style = factionStyle(static_cast<Faction>(f)).mesh;
    std::size_t twin = 0;
    while (factionStyle(static_cast<Faction>(twin)).mesh != style) ++twin;
    return twin;
}

/// \brief The index of the `k_pelvis` part in `suit`'s part order (`suitBody`, which every gender
///   and the core layer share).
[[nodiscard]] std::size_t pelvisIndex(suit::SuitType suit) {
    std::span<BodyPart const> const body = suitBody(suit);
    std::size_t i = 0;
    while (body[i].kind != BodyPartKind::k_pelvis) ++i;
    return i;
}

/// \brief `bakeSeatCarry` of the base, armour and shell of `parts`' `k_pelvis` part.
void bakePelvis(std::array<render3d::SuitPartMeshes, k_body_part_max>& parts, suit::SuitType suit,
                Gender gender) {
    render3d::SuitPartMeshes& pelvis = parts[pelvisIndex(suit)];
    render3d::bakeSeatCarry(pelvis.base, suit, gender);
    render3d::bakeSeatCarry(pelvis.armor, suit, gender);
    render3d::bakeSeatCarry(pelvis.shell, suit, gender);
}

/// \brief One male faction build: the suit's parts and its helmet optics.
struct MaleItem {
    std::array<render3d::SuitPartMeshes, k_body_part_max> parts;
    render3d::EntityMeshData optics;
};

/// \brief One female faction build: the suit's parts, the pack skipped.
using FemaleItem = std::array<render3d::SuitPartMeshes, k_body_part_max>;

/// \brief Everything of one suit the upload holds besides its faction builds.
struct SuitRest {
    std::array<render3d::EntityMeshData, k_hand_part_count> hands;
    render3d::ArmMeshSet arm;
    std::array<render3d::EntityMeshData, k_body_part_max> mannequin;
    std::array<ThrusterClearance, k_thruster_tuck_steps> clearance;
    render3d::EntityMeshData pod;
    std::array<render3d::EntityMeshData, k_body_part_max> female_mannequin;
};

/// \brief Everything the upload holds besides the faction builds, per suit, and the flags.
struct RestItem {
    std::array<SuitRest, k_suit_count> suits;
    std::array<render3d::EntityMeshData, k_faction_count> flags;
};

/// \brief The faction builds per suit and faction; empty for a twin faction.
struct FactionItems {
    std::array<std::array<std::optional<MaleItem>, k_faction_count>, k_suit_count> male;
    std::array<std::array<std::optional<FemaleItem>, k_faction_count>, k_suit_count> female;
};

/// \brief `buildSuitMeshes(suit, style, quality)`, its `k_pelvis` layers baked (`bakePelvis`,
///   `k_male`), and the optics of
///   `buildHelmetStyleMeshes(suit, style.helmet, quality)` for faction `f`'s style; for a
///   `k_twin_domes` helmet also one call of `coreBeardStrands(suit, 0)`, which builds the suit's
///   beard table. Pure.
[[nodiscard]] MaleItem buildMaleItem(suit::SuitType suit, std::size_t f, MeshQuality quality) {
    SuitMeshStyle const style = factionStyle(static_cast<Faction>(f)).mesh;
    MaleItem item{render3d::buildSuitMeshes(suit, style, quality),
                  render3d::buildHelmetStyleMeshes(suit, style.helmet, quality).optics};
    bakePelvis(item.parts, suit, Gender::k_male);
    if (style.helmet == HelmetStyle::k_twin_domes) {
        static_cast<void>(coreBeardStrands(suit, 0.0));
    }
    return item;
}

/// \brief `buildSuitMeshes(suit, k_female, style, quality, SuitPackBuild::k_skipped)` for faction
///   `f`'s style, its `k_pelvis` layers baked (`bakePelvis`, `k_female`). Pure.
[[nodiscard]] FemaleItem buildFemaleItem(suit::SuitType suit, std::size_t f, MeshQuality quality) {
    FemaleItem item = render3d::buildSuitMeshes(suit, Gender::k_female,
                                                factionStyle(static_cast<Faction>(f)).mesh, quality,
                                                render3d::SuitPackBuild::k_skipped);
    bakePelvis(item, suit, Gender::k_female);
    return item;
}

/// \brief Per suit its hand boxes, arm set, male mannequin, clearance tables, thruster orb and
///   female mannequin, each mannequin's `k_pelvis` mesh after `bakeSeatCarry` of its gender; then
///   every faction's flag. Pure.
[[nodiscard]] RestItem buildRestItem(MeshQuality quality) {
    RestItem rest;
    for (suit::SuitType const suit : k_upload_suits) {
        SuitRest& r = rest.suits[static_cast<std::size_t>(suit)];
        for (std::size_t p = 0; p < k_hand_part_count; ++p) {
            r.hands[p] = render3d::buildHandPartMesh(suit, static_cast<HandPart>(p));
        }
        r.arm = render3d::armMeshSet(suit, quality);
        r.mannequin = render3d::buildMannequinMeshes(suit);
        render3d::bakeSeatCarry(r.mannequin[pelvisIndex(suit)], suit, Gender::k_male);
        for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
            r.clearance[n] = buildThrusterClearance(suit, n, k_thruster_flame_length_mm * mm);
        }
        r.pod = render3d::buildThrusterOrb(
            static_cast<float>(suitThrusters(suit).front().radius.numerical_value_in(mm)), quality);
        r.female_mannequin = render3d::buildMannequinMeshes(suit, Gender::k_female);
        render3d::bakeSeatCarry(r.female_mannequin[pelvisIndex(suit)], suit, Gender::k_female);
    }
    for (std::size_t f = 0; f < k_faction_count; ++f) {
        rest.flags[f] = render3d::buildFlagMesh(static_cast<Faction>(f), quality);
    }
    return rest;
}

/// \brief The upload in `buildSuitMeshUpload`'s order from the built parts, moved out of `faction`
///   and `rest`. Without `faction` every faction-build step is skipped, so `base_mesh`,
///   `armor_mesh`, `shell_mesh` and `optics_mesh` keep their defaults.
/// \pre `faction`, when given, holds the item of every suit and every faction that is not a twin.
[[nodiscard]] SuitMeshUpload assembleUpload(FactionItems* faction, RestItem& rest) {
    SuitMeshUpload upload;
    SuitMeshTable& first = upload.tables[0];
    for (suit::SuitType const suit : k_upload_suits) {
        auto const s = static_cast<std::size_t>(suit);
        SuitRest& r = rest.suits[s];
        for (std::size_t f = 0; faction != nullptr && f < k_faction_count; ++f) {
            SuitMeshTable& table = upload.tables[f];
            std::size_t const twin = twinOf(f);
            if (twin != f) {
                table.base_mesh[s] = upload.tables[twin].base_mesh[s];
                table.armor_mesh[s] = upload.tables[twin].armor_mesh[s];
                table.shell_mesh[s] = upload.tables[twin].shell_mesh[s];
                table.optics_mesh[s] = upload.tables[twin].optics_mesh[s];
                continue;
            }
            MaleItem& item = *faction->male[s][f];
            std::array<render3d::SuitPartMeshes, k_body_part_max>& parts = item.parts;
            for (std::size_t i = 0; i < parts.size(); ++i) {
                table.base_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].base));
            }
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (parts[i].armor.vertices.empty()) continue;
                table.armor_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].armor));
            }
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (parts[i].shell.vertices.empty()) continue;
                table.shell_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].shell));
            }
            if (!item.optics.vertices.empty()) {
                table.optics_mesh[s] = upload.meshes.size();
                upload.meshes.push_back(std::move(item.optics));
            }
        }
        for (std::size_t p = 0; p < k_hand_part_count; ++p) {
            first.hand_mesh[s][p] = upload.meshes.size();
            upload.meshes.push_back(std::move(r.hands[p]));
        }
        for (render3d::ArmSegmentMesh& segment : r.arm.segments) {
            first.arm[s].segments.emplace_back(segment.length_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(segment.mesh));
        }
        for (render3d::ArmBallMesh& ball : r.arm.balls) {
            first.arm[s].balls.emplace_back(ball.radius_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(ball.mesh));
        }
        for (render3d::ArmBlockMesh& block : r.arm.blocks) {
            first.arm[s].blocks.emplace_back(block.half_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(block.mesh));
        }
        for (std::size_t i = 0; i < r.mannequin.size(); ++i) {
            first.mannequin_mesh[s][i] = upload.meshes.size();
            upload.meshes.push_back(std::move(r.mannequin[i]));
        }
        first.clearance[s] = r.clearance;
        first.pod_mesh[s] = upload.meshes.size();
        upload.meshes.push_back(std::move(r.pod));
    }
    for (std::size_t f = 0; f < k_faction_count; ++f) {
        SuitMeshTable& table = upload.tables[f];
        table.hand_mesh = first.hand_mesh;
        table.mannequin_mesh = first.mannequin_mesh;
        table.pod_mesh = first.pod_mesh;
        table.clearance = first.clearance;
        table.arm = first.arm;
        table.faction = static_cast<Faction>(f);
    }
    upload.female_tables = upload.tables;
    for (suit::SuitType const suit : k_upload_suits) {
        auto const s = static_cast<std::size_t>(suit);
        for (std::size_t f = 0; faction != nullptr && f < k_faction_count; ++f) {
            std::size_t const twin = twinOf(f);
            SuitMeshTable& table = upload.female_tables[f];
            if (twin != f) {
                table.base_mesh[s] = upload.female_tables[twin].base_mesh[s];
                table.armor_mesh[s] = upload.female_tables[twin].armor_mesh[s];
                table.shell_mesh[s] = upload.female_tables[twin].shell_mesh[s];
                continue;
            }
            std::span<BodyPart const> const body = suitCoreBody(suit);
            FemaleItem& parts = *faction->female[s][f];
            for (std::size_t i = 0; i < body.size() && i < parts.size(); ++i) {
                if (body[i].kind == BodyPartKind::k_backpack) continue;
                table.base_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].base));
                if (!parts[i].armor.vertices.empty()) {
                    table.armor_mesh[s][i] = upload.meshes.size();
                    upload.meshes.push_back(std::move(parts[i].armor));
                }
                if (!parts[i].shell.vertices.empty()) {
                    table.shell_mesh[s][i] = upload.meshes.size();
                    upload.meshes.push_back(std::move(parts[i].shell));
                }
            }
        }
        std::array<render3d::EntityMeshData, k_body_part_max>& mannequin =
            rest.suits[s].female_mannequin;
        for (std::size_t i = 0; i < mannequin.size(); ++i) {
            for (SuitMeshTable& table : upload.female_tables) {
                table.mannequin_mesh[s][i] = upload.meshes.size();
            }
            upload.meshes.push_back(std::move(mannequin[i]));
        }
    }
    for (std::size_t f = 0; f < k_faction_count; ++f) {
        upload.flag_mesh[f] = upload.meshes.size();
        upload.meshes.push_back(std::move(rest.flags[f]));
    }
    return upload;
}

/// \brief One unit of a `SuitMeshBuilder`'s work.
struct BuildItem {
    enum class Kind : std::uint8_t { k_male, k_female, k_rest };
    Kind kind = Kind::k_rest;
    suit::SuitType suit = suit::SuitType::k_light;
    std::size_t faction = 0;
};

/// \brief The builder's items in the order its workers take them: per suit of `k_build_suits` the
///   male build of every faction that is no twin (`Faction` order), then the female ones in the
///   same order, then the rest.
[[nodiscard]] std::vector<BuildItem> buildItems() {
    std::vector<BuildItem> items;
    for (BuildItem::Kind const kind : {BuildItem::Kind::k_male, BuildItem::Kind::k_female}) {
        for (suit::SuitType const suit : k_build_suits) {
            for (std::size_t f = 0; f < k_faction_count; ++f) {
                if (twinOf(f) == f) items.push_back({kind, suit, f});
            }
        }
    }
    items.push_back({BuildItem::Kind::k_rest});
    return items;
}

}  // namespace

SuitMeshUpload buildSuitMeshUpload(MeshQuality quality) {
    FactionItems faction;
    for (suit::SuitType const suit : k_upload_suits) {
        auto const s = static_cast<std::size_t>(suit);
        for (std::size_t f = 0; f < k_faction_count; ++f) {
            if (twinOf(f) == f) faction.male[s][f] = buildMaleItem(suit, f, quality);
        }
    }
    for (suit::SuitType const suit : k_upload_suits) {
        auto const s = static_cast<std::size_t>(suit);
        for (std::size_t f = 0; f < k_faction_count; ++f) {
            if (twinOf(f) == f) faction.female[s][f] = buildFemaleItem(suit, f, quality);
        }
    }
    RestItem rest = buildRestItem(quality);
    return assembleUpload(&faction, rest);
}

SuitMeshUpload buildStartSuitMeshUpload(MeshQuality quality) {
    RestItem rest = buildRestItem(quality);
    return assembleUpload(nullptr, rest);
}

/// \brief The builder's shared state: its items, their results, the progress counters and the
///   assembled upload. `phase` is 0 while building, 1 once assembled, 2 once taken.
struct SuitMeshBuilder::State {
    MeshQuality quality = MeshQuality::k_high;
    std::vector<BuildItem> items;
    FactionItems faction;
    std::optional<RestItem> rest;
    std::atomic<std::size_t> next{0};
    std::atomic<std::size_t> finished{0};
    std::atomic<bool> stop{false};
    std::atomic<int> phase{0};
    SuitMeshUpload upload;
    std::vector<std::jthread> workers;
};

/// \brief One worker: takes the next item until none is left or the builder stops, builds it into
///   its slot, and the worker finishing the last item assembles the upload and publishes it.
void SuitMeshBuilder::runWorker(State& state) {
    while (!state.stop.load(std::memory_order_acquire)) {
        std::size_t const i = state.next.fetch_add(1, std::memory_order_relaxed);
        if (i >= state.items.size()) return;
        BuildItem const& item = state.items[i];
        auto const s = static_cast<std::size_t>(item.suit);
        switch (item.kind) {
            case BuildItem::Kind::k_male:
                state.faction.male[s][item.faction] =
                    buildMaleItem(item.suit, item.faction, state.quality);
                break;
            case BuildItem::Kind::k_female:
                state.faction.female[s][item.faction] =
                    buildFemaleItem(item.suit, item.faction, state.quality);
                break;
            case BuildItem::Kind::k_rest:
                state.rest = buildRestItem(state.quality);
                break;
        }
        if (state.finished.fetch_add(1, std::memory_order_acq_rel) + 1 == state.items.size()) {
            state.upload = assembleUpload(&state.faction, *state.rest);
            state.phase.store(1, std::memory_order_release);
            state.phase.notify_all();
        }
    }
}

SuitMeshBuilder::SuitMeshBuilder(MeshQuality quality, unsigned threads)
    : m_state(std::make_unique<State>()) {
    m_state->quality = quality;
    m_state->items = buildItems();
    m_state->workers.reserve(threads);
    for (unsigned t = 0; t < threads; ++t) {
        m_state->workers.emplace_back([state = m_state.get()] { runWorker(*state); });
    }
}

SuitMeshBuilder::~SuitMeshBuilder() {
    m_state->stop.store(true, std::memory_order_release);
    m_state->workers.clear();
}

bool SuitMeshBuilder::ready() const { return m_state->phase.load(std::memory_order_acquire) == 1; }

void SuitMeshBuilder::wait() const {
    int phase = m_state->phase.load(std::memory_order_acquire);
    while (phase == 0) {
        m_state->phase.wait(0, std::memory_order_acquire);
        phase = m_state->phase.load(std::memory_order_acquire);
    }
}

SuitMeshUpload SuitMeshBuilder::take() {
    SuitMeshUpload upload = std::move(m_state->upload);
    m_state->phase.store(2, std::memory_order_release);
    m_state->phase.notify_all();
    return upload;
}

}  // namespace unbound::render
