#include "src/unbound/render/layer_clip.hpp"

#include <algorithm>
#include <utility>

#include "src/unbound/world/layer_pair.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {

namespace {

/// \brief A clip of `r` with closed `loop` and the loop's plan bounds.
/// \pre `loop` is not empty.
LayerClip makeClip(Region const& r, std::vector<BoundaryLoopVertex> loop) {
    LayerClip clip{&r, std::move(loop)};
    clip.min_x = clip.max_x = clip.loop.front().x_mm.numerical_value_in(mm);
    clip.min_y = clip.max_y = clip.loop.front().y_mm.numerical_value_in(mm);
    for (BoundaryLoopVertex const& v : clip.loop) {
        clip.min_x = std::min(clip.min_x, v.x_mm.numerical_value_in(mm));
        clip.max_x = std::max(clip.max_x, v.x_mm.numerical_value_in(mm));
        clip.min_y = std::min(clip.min_y, v.y_mm.numerical_value_in(mm));
        clip.max_y = std::max(clip.max_y, v.y_mm.numerical_value_in(mm));
    }
    return clip;
}

}  // namespace

std::vector<std::vector<LayerClip>> buildLayerClips(GameMap const& map, double arc_length_mm) {
    std::vector<std::vector<LayerClip>> clips(map.layers.size());
    std::vector<LayerClip> span_clips;
    for (Region const& r : map.regions) {
        if (r.sign == RegionSign::k_void && r.extent == RegionExtent::k_z_span) {
            std::vector<BoundaryLoopVertex> loop = regionBoundaryLoop(map, r, arc_length_mm);
            if (loop.size() < 4) continue;
            LayerClip clip = makeClip(r, std::move(loop));
            clip.span = true;
            span_clips.push_back(std::move(clip));
            continue;
        }
        bool const footprint = isBoundedPairFootprint(map, r);
        bool const shaft = r.sign == RegionSign::k_void && r.extent == RegionExtent::k_layer_gap;
        if (!footprint && !shaft) continue;
        std::size_t const lo = r.base_layer;
        std::size_t const hi = lo + 1;
        if (hi >= map.layers.size()) continue;
        std::vector<BoundaryLoopVertex> loop = regionBoundaryLoop(map, r, arc_length_mm);
        if (loop.size() < 4) continue;  // unresolvable span somewhere on the loop
        LayerClip clip = makeClip(r, std::move(loop));
        clip.keep = footprint;
        clips[lo].push_back(clip);
        clips[hi].push_back(clip);
    }
    for (std::vector<LayerClip>& layer : clips) {
        layer.insert(layer.end(), span_clips.begin(), span_clips.end());
    }
    return clips;
}

XY loopXY(LayerClip const& clip, std::size_t i) {
    return XY{clip.loop[i].x_mm.numerical_value_in(mm), clip.loop[i].y_mm.numerical_value_in(mm)};
}

bool pointInLoop(LayerClip const& clip, double x, double y) {
    if (x < clip.min_x || x > clip.max_x || y < clip.min_y || y > clip.max_y) return false;
    bool inside = false;
    for (std::size_t i = 0; i + 1 < clip.loop.size(); ++i) {
        XY const a = loopXY(clip, i);
        XY const b = loopXY(clip, i + 1);
        if ((a.y > y) != (b.y > y) && x < a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y)) {
            inside = !inside;
        }
    }
    return inside;
}

bool drawnAt(std::vector<LayerClip> const& clips, bool bounded, double x, double y) {
    bool kept = !bounded;
    for (LayerClip const& clip : clips) {
        if (clip.span || !pointInLoop(clip, x, y)) continue;
        if (!clip.keep) return false;
        kept = true;
    }
    return kept;
}

bool drawnAtHeight(std::vector<LayerClip> const& clips, bool bounded, double x, double y,
                   double z_mm) {
    if (!drawnAt(clips, bounded, x, y)) return false;
    for (LayerClip const& clip : clips) {
        if (!clip.span) continue;
        double const zlo = std::min(clip.region->z_min_mm, clip.region->z_max_mm);
        double const zhi = std::max(clip.region->z_min_mm, clip.region->z_max_mm);
        if (z_mm > zlo && z_mm < zhi && pointInLoop(clip, x, y)) return false;
    }
    return true;
}

}  // namespace unbound::render3d
