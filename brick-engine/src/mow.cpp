#include "mow.h"

#include <algorithm>
#include <cmath>

#include "object.h"
#include "wheat.h"

namespace {

// The blade covers these angles at rest (atan2 of left, forward), from the heel at the right
// to the tip at the left.
constexpr float kHeelAngle = -0.30f, kTipAngle = 0.24f;

bool meadow_plant(uint8_t m) {
    return m == TallGrass || m == FlowerPink || m == FlowerYellow || m == FlowerWhite;
}

void set_both(MowWorlds& w, int x, int y, int z, uint8_t m) {
    w.base->set(x, y, z, m);
    w.draw->set(x, y, z, m);
    w.wind->bare.set(x, y, z, m);
}

} // namespace

MowResult mow(MowWorlds& w, float px, float pz, float yaw, float turn0, float turn1) {
    MowResult out;
    const float a0 = std::min(turn0, turn1) + kHeelAngle, a1 = std::max(turn0, turn1) + kTipAngle;
    const Frame f(yaw);
    const int r = int(std::ceil(kMowOuter)) + 1;
    for (int z = int(pz) - r; z <= int(pz) + r; ++z)
        for (int x = int(px) - r; x <= int(px) + r; ++x) {
            const Vec3 l = f.to_local(Vec3{float(x) + 0.5f - px, 0.0f, float(z) + 0.5f - pz});
            const float d = std::hypot(l.x, l.z);
            if (d < kMowInner || d > kMowOuter) continue;
            const float a = std::atan2(l.x, l.z);
            if (a < a0 || a > a1) continue;
            const Vec3 at{float(x) + 0.5f, 1.0f, float(z) + 0.5f};

            if (meadow_plant(w.base->get(x, 1, z))) {
                set_both(w, x, 1, z, Stubble);
                for (int y = 2; y < w.base->ny() && w.base->get(x, y, z) == TallGrass; ++y) set_both(w, x, y, z, Empty);
                remove_wind_column(*w.wind, *w.draw, x, z, 2);
                ++out.grass;
                out.cuts.push_back({at, 0});
            }
            if (cut_wheat(x, z)) {
                ++out.wheat;
                out.cuts.push_back({at, 1});
            }
            if (x >= kCornX0 && x < kCornX1 && z >= kCornZ0 && z < kCornZ1 && !w.corn->harvested(x, z)) {
                w.corn->harvest(at.x, at.z, 0.0f, 0.5f, 0.5f);
                ++out.corn;
                out.cuts.push_back({at, 2});
            }
        }
    return out;
}

void lay_swath(MowWorlds& w, float px, float pz, float yaw, float turn) {
    const Frame f(yaw);
    // A row about 30 cm wide along the left end of the stroke.
    for (const float da : {0.12f, 0.2f, 0.28f}) {
        const float a = turn + kTipAngle + da;
        for (float d = kMowInner; d <= kMowOuter; d += 0.7f) {
            const Vec3 p = Vec3{px, 0.0f, pz} + f.to_world(Vec3{std::sin(a) * d, 0.0f, std::cos(a) * d});
            const int x = int(std::floor(p.x)), z = int(std::floor(p.z));
            if (x >= kCornX0 && x < kCornX1 && z >= kCornZ0 && z < kCornZ1) continue;
            const uint8_t m = w.base->get(x, 1, z), g = w.base->get(x, 0, z);
            if (g != Grass && g != Dirt) continue;
            if (m == Stubble || (m == Wheat && wheat_is_cut(x, z))) set_both(w, x, 1, z, Swath);
        }
    }
}
