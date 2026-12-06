#include "tractor.h"

#include <algorithm>
#include <cmath>

namespace {

// World height of the model's bottom plane: model y = 0 sits on the grass layer (world y = 0).
constexpr float kBaseY = 1.0f;
// Keeps the tractor away from the world border (its half-diagonal is about 32 bricks).
constexpr float kMargin = 34.0f;

// Flowers are flat decoration: the tractor drives over them instead of stopping.
bool is_solid(uint8_t m) {
    return m != Empty && m != FlowerPink && m != FlowerYellow && m != FlowerWhite;
}

struct Frame {
    Vec3 right;
    Vec3 fwd;
};

Frame frame_of(float yaw) {
    return Frame{Vec3{-std::cos(yaw), 0.0f, std::sin(yaw)}, Vec3{std::sin(yaw), 0.0f, std::cos(yaw)}};
}

// World position of a model point given in model-local coordinates relative to the pivot.
Vec3 model_point(const Pose& p, float lateral, float up, float forward) {
    const Frame f = frame_of(p.yaw);
    return Vec3{p.x, kBaseY, p.z} + f.right * lateral + Vec3{0.0f, up, 0.0f} + f.fwd * forward;
}

// Wheel with its axis along x. Outer band is tyre, then rim, then a hub.
void wheel(VoxelModel& m, int x0, int x1, float cy, float cz, float radius) {
    for (int y = 0; y < m.ny; ++y)
        for (int z = 0; z < m.nz; ++z) {
            const float dy = y + 0.5f - cy, dz = z + 0.5f - cz;
            const float d = std::sqrt(dy * dy + dz * dz);
            if (d > radius) continue;
            const uint8_t mat = d > radius - 3.0f ? uint8_t(Tire) : d > 3.0f ? uint8_t(Rim) : uint8_t(Metal);
            m.fill(x0, y, z, x1, y, z, mat);
        }
}

} // namespace

VoxelModel make_tractor() {
    // Size in voxels: 30 wide (x), 41 high (y), 56 long (z). Voxel = one 2.5 cm brick.
    VoxelModel m(30, 41, 56);

    // Wheels: big rears, small fronts.
    wheel(m, 0, 2, 12.0f, 14.0f, 12.0f);
    wheel(m, 27, 29, 12.0f, 14.0f, 12.0f);
    wheel(m, 3, 4, 7.0f, 44.0f, 7.0f);
    wheel(m, 25, 26, 7.0f, 44.0f, 7.0f);

    // Chassis, underframe and hitch.
    m.fill(6, 8, 12, 23, 12, 48, TractorRed);
    m.fill(9, 5, 20, 20, 7, 44, Metal);
    m.fill(13, 6, 0, 16, 8, 2, Metal);

    // Engine hood, grille, headlights and a yellow stripe.
    m.fill(8, 13, 36, 21, 20, 52, TractorRed);
    m.fill(9, 13, 52, 20, 17, 53, Metal);
    m.fill(8, 14, 53, 9, 15, 53, Headlight);
    m.fill(20, 14, 53, 21, 15, 53, Headlight);
    m.fill(8, 21, 36, 21, 21, 52, Rim);

    // Cab: hollow shell with windows, seat and steering column.
    m.fill(5, 13, 8, 24, 33, 24, TractorRed);
    m.fill(7, 14, 10, 22, 31, 22, Empty);
    m.fill(4, 34, 7, 25, 35, 25, TractorRed);
    m.fill(8, 20, 24, 21, 30, 24, Glass);
    m.fill(5, 20, 12, 5, 30, 20, Glass);
    m.fill(24, 20, 12, 24, 30, 20, Glass);
    m.fill(12, 14, 12, 17, 17, 15, Tire);
    m.fill(14, 20, 18, 15, 27, 19, Metal);
    m.fill(12, 28, 19, 17, 28, 19, Tire);

    // Exhaust stack.
    m.fill(21, 21, 44, 22, 39, 45, Metal);
    m.fill(21, 40, 44, 22, 40, 45, Tire);

    return m;
}

void stamp_model(World& world, const VoxelModel& m, const Pose& p) {
    const Frame f = frame_of(p.yaw);
    const float radius = std::sqrt(float(m.nx * m.nx + m.nz * m.nz)) * 0.5f + 2.0f;
    const int x0 = int(std::floor(p.x - radius)), x1 = int(std::ceil(p.x + radius));
    const int z0 = int(std::floor(p.z - radius)), z1 = int(std::ceil(p.z + radius));

    // Inverse mapping: for each world cell, find the model voxel under its centre.
    // This avoids holes that a forward mapping leaves when the model is rotated.
    for (int wy = 1; wy <= m.ny; ++wy)
        for (int wz = z0; wz <= z1; ++wz)
            for (int wx = x0; wx <= x1; ++wx) {
                if (!world.inside(wx, wy, wz)) continue;
                const Vec3 rel{float(wx) + 0.5f - p.x, float(wy) + 0.5f - kBaseY, float(wz) + 0.5f - p.z};
                const float lateral = dot(rel, f.right);
                const float forward = dot(rel, f.fwd);
                const int ix = int(std::floor(lateral + m.nx * 0.5f));
                const int iy = int(std::floor(rel.y));
                const int iz = int(std::floor(forward + m.nz * 0.5f));
                const uint8_t v = m.get(ix, iy, iz);
                if (v != Empty) world.set(wx, wy, wz, v);
            }
}

bool model_collides(const World& w, const VoxelModel& m, const Pose& p) {
    for (int iy = 0; iy < m.ny; ++iy)
        for (int iz = 0; iz < m.nz; ++iz)
            for (int ix = 0; ix < m.nx; ++ix) {
                if (m.get(ix, iy, iz) == Empty) continue;
                const Vec3 q = model_point(p, ix + 0.5f - m.nx * 0.5f, iy + 0.5f, iz + 0.5f - m.nz * 0.5f);
                if (is_solid(w.get(int(std::floor(q.x)), int(std::floor(q.y)), int(std::floor(q.z)))))
                    return true;
            }
    return false;
}

bool step_tractor(Tractor& t, const World& w, const VoxelModel& m, const TractorControls& c, float dt) {
    // Speed: throttle accelerates, idle coasts to a stop, brake stops faster.
    auto toward_zero = [](float v, float amount) {
        return v > 0.0f ? std::max(0.0f, v - amount) : std::min(0.0f, v + amount);
    };
    float v = t.speed;
    if (c.throttle > 0.0f) {
        v += 18.0f * dt * c.throttle;
    } else if (c.throttle < 0.0f) {
        // Reverse is slow. Pressing back while still moving forward brakes first.
        v += (v > 0.0f ? -30.0f : -10.0f) * dt * (-c.throttle);
    } else {
        v = toward_zero(v, 5.0f * dt);
    }
    if (c.brake) v = toward_zero(v, 40.0f * dt);
    v = std::clamp(v, -8.0f, 25.0f);

    if (v == 0.0f) {
        t.speed = 0.0f;
        return false;
    }

    // Steering: turning needs movement, and reverses direction when driving backwards.
    const float turn_rate = 1.6f * std::min(1.0f, std::abs(v) / 10.0f);
    const float yaw = t.pose.yaw - c.steer * turn_rate * dt * (v >= 0.0f ? 1.0f : -1.0f);

    Pose next;
    next.yaw = yaw;
    next.x = t.pose.x + std::sin(yaw) * v * dt;
    next.z = t.pose.z + std::cos(yaw) * v * dt;

    const bool out_of_bounds = next.x < kMargin || next.x > w.nx() - kMargin ||
                               next.z < kMargin || next.z > w.nz() - kMargin;
    if (out_of_bounds || model_collides(w, m, next)) {
        t.speed = -v * 0.2f; // bump back a little and stop
        return false;
    }

    t.pose = next;
    t.speed = v;
    return true;
}
