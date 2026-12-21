/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/layer_clip.hpp"

#include <algorithm>
#include <cmath>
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
    std::vector<bool> shaft_before(map.layers.size(), false);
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
        std::size_t const lo = r.base_layer;
        bool const refill = !footprint && r.sign == RegionSign::k_solid &&
                            r.extent == RegionExtent::k_layer_gap && lo < shaft_before.size() &&
                            shaft_before[lo];
        if (shaft && lo < shaft_before.size()) shaft_before[lo] = true;
        if (!footprint && !shaft && !refill) continue;
        std::size_t const hi = lo + 1;
        if (hi >= map.layers.size()) continue;
        std::vector<BoundaryLoopVertex> loop = regionBoundaryLoop(map, r, arc_length_mm);
        if (loop.size() < 4) continue;  // unresolvable span somewhere on the loop
        LayerClip clip = makeClip(r, std::move(loop));
        clip.keep = footprint;
        clip.refill = refill;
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
    bool cut = false;
    for (LayerClip const& clip : clips) {
        if (clip.span || !pointInLoop(clip, x, y)) continue;
        if (clip.keep) {
            kept = true;
        } else {
            cut = !clip.refill;
        }
    }
    return kept && !cut;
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

double cross2d(XY a, XY b, XY p) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); }

double pieceArea2(Piece const& piece) {
    double area2 = 0.0;
    for (std::size_t i = 0; i < piece.size(); ++i) {
        XY const& a = piece[i];
        XY const& b = piece[(i + 1) % piece.size()];
        area2 += a.x * b.y - b.x * a.y;
    }
    return area2;
}

bool segmentCrossesInterior(Piece const& piece, XY a, XY b) {
    double t0 = 0.0;
    double t1 = 1.0;
    std::size_t const n = piece.size();
    for (std::size_t i = 0; i < n; ++i) {
        XY const& u = piece[i];
        XY const& v = piece[(i + 1) % n];
        double const len = std::hypot(v.x - u.x, v.y - u.y);
        if (len < k_clip_eps_mm) continue;
        double const da = cross2d(u, v, a) / len;
        double const db = cross2d(u, v, b) / len;
        if (da < 0.0 && db < 0.0) return false;
        if (da < 0.0) {
            t0 = std::max(t0, da / (da - db));
        } else if (db < 0.0) {
            t1 = std::min(t1, da / (da - db));
        }
    }
    if (!(t1 > t0)) return false;
    if ((t1 - t0) * std::hypot(b.x - a.x, b.y - a.y) <= k_clip_eps_mm) return false;
    double const tm = 0.5 * (t0 + t1);
    XY const m{a.x + (b.x - a.x) * tm, a.y + (b.y - a.y) * tm};
    for (std::size_t i = 0; i < n; ++i) {
        XY const& u = piece[i];
        XY const& v = piece[(i + 1) % n];
        double const len = std::hypot(v.x - u.x, v.y - u.y);
        if (len < k_clip_eps_mm) continue;
        if (cross2d(u, v, m) / len <= k_clip_eps_mm) return false;
    }
    return true;
}

void splitPiece(Piece const& piece, XY a, XY b, std::vector<Piece>* out) {
    double const len = std::hypot(b.x - a.x, b.y - a.y);
    std::size_t const n = piece.size();
    std::vector<double> d(n);
    bool pos = false;
    bool neg = false;
    for (std::size_t i = 0; i < n; ++i) {
        d[i] = cross2d(a, b, piece[i]) / len;
        if (d[i] > k_clip_eps_mm) pos = true;
        if (d[i] < -k_clip_eps_mm) neg = true;
    }
    if (!pos || !neg) {
        out->push_back(piece);
        return;
    }
    Piece left;
    Piece right;
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t const j = (i + 1) % n;
        if (d[i] >= -k_clip_eps_mm) left.push_back(piece[i]);
        if (d[i] <= k_clip_eps_mm) right.push_back(piece[i]);
        if ((d[i] > k_clip_eps_mm && d[j] < -k_clip_eps_mm) ||
            (d[i] < -k_clip_eps_mm && d[j] > k_clip_eps_mm)) {
            double const t = d[i] / (d[i] - d[j]);
            XY const x{piece[i].x + (piece[j].x - piece[i].x) * t,
                       piece[i].y + (piece[j].y - piece[i].y) * t};
            left.push_back(x);
            right.push_back(x);
        }
    }
    if (left.size() >= 3) out->push_back(std::move(left));
    if (right.size() >= 3) out->push_back(std::move(right));
}

XY pieceCenter(Piece const& piece) {
    double cx = 0.0;
    double cy = 0.0;
    for (XY const& p : piece) {
        cx += p.x;
        cy += p.y;
    }
    return XY{cx / static_cast<double>(piece.size()), cy / static_cast<double>(piece.size())};
}

void splitAtHeight(std::array<XY, 3> const& tp, std::array<double, 3> const& tz, double z_mm,
                   std::vector<Piece>* pieces) {
    std::vector<XY> on_level;
    for (std::size_t i = 0; i < 3; ++i) {
        std::size_t const j = (i + 1) % 3;
        double const di = tz[i] - z_mm;
        double const dj = tz[j] - z_mm;
        if (di == 0.0) on_level.push_back(tp[i]);
        if ((di > 0.0 && dj < 0.0) || (di < 0.0 && dj > 0.0)) {
            double const t = di / (di - dj);
            on_level.push_back(
                XY{tp[i].x + (tp[j].x - tp[i].x) * t, tp[i].y + (tp[j].y - tp[i].y) * t});
        }
    }
    for (std::size_t k = 1; k < on_level.size(); ++k) {
        XY const a = on_level[0];
        XY const b = on_level[k];
        if (std::hypot(b.x - a.x, b.y - a.y) < k_clip_eps_mm) continue;
        std::vector<Piece> next;
        next.reserve(pieces->size() + 1);
        for (Piece const& piece : *pieces) splitPiece(piece, a, b, &next);
        *pieces = std::move(next);
        return;
    }
}

}  // namespace unbound::render3d
