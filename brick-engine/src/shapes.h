#pragma once

// Shapes for building MicroModels: each one paints a material inside a simple solid.
// All sizes are in bricks (2.5 cm), in the model's own space.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

#include "micromodel.h"
#include "vec3.h"

namespace shapes {

inline constexpr uint8_t kSkip = MicroModel::kSkip;

inline float fract(float v) { return v - std::floor(v); }

// Inside a box with all edges rounded by r.
inline bool in_rounded_box(Vec3 p, Vec3 a, Vec3 b, float r) {
    const Vec3 c = (a + b) * 0.5f, h = (b - a) * 0.5f;
    const float qx = std::fabs(p.x - c.x) - (h.x - r), qy = std::fabs(p.y - c.y) - (h.y - r),
                qz = std::fabs(p.z - c.z) - (h.z - r);
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f), oz = std::max(qz, 0.0f);
    return std::sqrt(ox * ox + oy * oy + oz * oz) + std::min(std::max(qx, std::max(qy, qz)), 0.0f) <= r;
}

inline bool in_box(Vec3 p, Vec3 a, Vec3 b) {
    return p.x >= a.x && p.x <= b.x && p.y >= a.y && p.y <= b.y && p.z >= a.z && p.z <= b.z;
}

inline void box(MicroModel& m, Vec3 a, Vec3 b, uint8_t mat) {
    m.paint(a, b, [=](Vec3 p) { return in_box(p, a, b) ? mat : kSkip; });
}

inline void rounded_box(MicroModel& m, Vec3 a, Vec3 b, float r, uint8_t mat) {
    m.paint(a, b, [=](Vec3 p) { return in_rounded_box(p, a, b, r) ? mat : kSkip; });
}

inline void cylinder_x(MicroModel& m, float y, float z, float r, float x0, float x1, uint8_t mat) {
    m.paint({x0, y - r, z - r}, {x1, y + r, z + r}, [=](Vec3 p) {
        const float dy = p.y - y, dz = p.z - z;
        return (p.x >= x0 && p.x <= x1 && dy * dy + dz * dz <= r * r) ? mat : kSkip;
    });
}

inline void cylinder_y(MicroModel& m, float x, float z, float r, float y0, float y1, uint8_t mat) {
    m.paint({x - r, y0, z - r}, {x + r, y1, z + r}, [=](Vec3 p) {
        const float dx = p.x - x, dz = p.z - z;
        return (p.y >= y0 && p.y <= y1 && dx * dx + dz * dz <= r * r) ? mat : kSkip;
    });
}

inline void cylinder_z(MicroModel& m, float x, float y, float r, float z0, float z1, uint8_t mat) {
    m.paint({x - r, y - r, z0}, {x + r, y + r, z1}, [=](Vec3 p) {
        const float dx = p.x - x, dy = p.y - y;
        return (p.z >= z0 && p.z <= z1 && dx * dx + dy * dy <= r * r) ? mat : kSkip;
    });
}

inline void sphere(MicroModel& m, Vec3 c, float r, uint8_t mat) {
    m.paint(c - Vec3{r, r, r}, c + Vec3{r, r, r}, [=](Vec3 p) {
        const Vec3 d = p - c;
        return dot(d, d) <= r * r ? mat : kSkip;
    });
}

// A rod with round ends from a to b.
inline void capsule(MicroModel& m, Vec3 a, Vec3 b, float r, uint8_t mat) {
    const Vec3 lo{std::min(a.x, b.x) - r, std::min(a.y, b.y) - r, std::min(a.z, b.z) - r};
    const Vec3 hi{std::max(a.x, b.x) + r, std::max(a.y, b.y) + r, std::max(a.z, b.z) + r};
    m.paint(lo, hi, [=](Vec3 p) {
        const Vec3 ab = b - a, ap = p - a;
        const float t = std::clamp(dot(ap, ab) / dot(ab, ab), 0.0f, 1.0f);
        const Vec3 d = ap - ab * t;
        return dot(d, d) <= r * r ? mat : kSkip;
    });
}

// Runs f for the right side (s = 1) and the left side (s = -1).
inline void both_sides(const std::function<void(float)>& f) {
    f(1.0f);
    f(-1.0f);
}

} // namespace shapes
