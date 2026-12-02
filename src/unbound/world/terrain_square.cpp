/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/terrain_square.hpp"

#include <cmath>

namespace unbound {

bool terrainSquareSplit45(double z_bl, double z_br, double z_tl, double z_tr) {
    double const dev45 = std::abs(z_bl - z_tr);
    double const dev135 = std::abs(z_br - z_tl);
    return dev45 < dev135;
}

TerrainSquareWeights terrainSquareWeights(bool split45, double xp, double yp) {
    TerrainSquareWeights w;
    if (split45) {
        // Diagonal bl -> tr splits the square into (bl, br, tr) [xp > yp]
        // and (bl, tl, tr) [xp <= yp].
        if (xp > yp) {
            w.bl = 1.0 - xp;
            w.br = xp - yp;
            w.tr = yp;
        } else {
            w.bl = 1.0 - yp;
            w.tl = yp - xp;
            w.tr = xp;
        }
    } else {
        // Diagonal br -> tl splits the square into (bl, br, tl) [xp + yp < 1]
        // and (br, tr, tl) [xp + yp >= 1].
        if (1.0 - xp > yp) {
            w.bl = 1.0 - xp - yp;
            w.br = xp;
            w.tl = yp;
        } else {
            w.br = 1.0 - yp;
            w.tl = 1.0 - xp;
            w.tr = xp + yp - 1.0;
        }
    }
    return w;
}

double terrainSquareBlend(TerrainSquareWeights const& weights, double bl, double br, double tl,
                          double tr) {
    double out = 0.0;
    if (weights.bl != 0.0) out += weights.bl * bl;
    if (weights.br != 0.0) out += weights.br * br;
    if (weights.tl != 0.0) out += weights.tl * tl;
    if (weights.tr != 0.0) out += weights.tr * tr;
    return out;
}

}  // namespace unbound
