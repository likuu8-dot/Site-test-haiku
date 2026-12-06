#include "tractor.h"

#include <algorithm>
#include <cmath>

namespace {

// World height of the model's bottom plane: the tractor sits on the grass layer (world y = 0).
constexpr float kBaseY = 1.0f;
// Keeps the tractor away from the world border (its half-diagonal is about 32 bricks).
constexpr float kMargin = 34.0f;
// Radius used to bound the area that is stamped into the world.
constexpr float kStampRadius = 36.0f;
constexpr float kRearRadius = 12.0f;
constexpr float kFrontRadius = 7.0f;

// Flowers are flat decoration: the tractor drives over them instead of stopping.
bool is_solid(uint8_t m) {
    return m != Empty && m != FlowerPink && m != FlowerYellow && m != FlowerWhite && m != TallGrass;
}

struct Frame {
    Vec3 right;
    Vec3 fwd;
};

Frame frame_of(float yaw) {
    return Frame{Vec3{-std::cos(yaw), 0.0f, std::sin(yaw)}, Vec3{std::sin(yaw), 0.0f, std::cos(yaw)}};
}

// World position of a tractor-local point (lateral, up, forward), relative to the pivot.
Vec3 model_point(const Pose& p, Vec3 local) {
    const Frame f = frame_of(p.yaw);
    return Vec3{p.x, kBaseY, p.z} + f.right * local.x + Vec3{0.0f, local.y, 0.0f} + f.fwd * local.z;
}

// A piece of the vehicle: a voxel grid placed in tractor-local space.
// Its centre sits at offset, and it is turned by spin around the lateral axis.
struct Part {
    const VoxelModel* model;
    Vec3 offset;
    float spin;
};

// Tractor-local point of a model-space point m (continuous coordinates, model centre = nx/2, ny/2, nz/2).
Vec3 to_local(const Part& p, Vec3 m) {
    const Vec3 c{p.model->nx * 0.5f, p.model->ny * 0.5f, p.model->nz * 0.5f};
    const Vec3 d = m - c;
    const float cs = std::cos(p.spin), sn = std::sin(p.spin);
    return p.offset + Vec3{d.x, d.y * cs - d.z * sn, d.y * sn + d.z * cs};
}

// Model voxel covering tractor-local point P (inverse of to_local).
void to_index(const Part& p, Vec3 P, int& ix, int& iy, int& iz) {
    const Vec3 d = P - p.offset;
    const float cs = std::cos(p.spin), sn = std::sin(p.spin);
    const Vec3 r{d.x, d.y * cs + d.z * sn, -d.y * sn + d.z * cs};
    ix = int(std::floor(r.x + p.model->nx * 0.5f));
    iy = int(std::floor(r.y + p.model->ny * 0.5f));
    iz = int(std::floor(r.z + p.model->nz * 0.5f));
}

// All parts of the tractor. Body is not spun. Wheels spin in proportion to the distance rolled.
std::vector<Part> parts_of(const TractorModel& tm, float roll) {
    const float rear_spin = roll / kRearRadius;
    const float front_spin = roll / kFrontRadius;
    return {
        Part{&tm.body, Vec3{0.0f, tm.body.ny * 0.5f, 0.0f}, 0.0f},
        Part{&tm.rear_wheel, Vec3{-13.5f, kRearRadius, -14.0f}, rear_spin},
        Part{&tm.rear_wheel, Vec3{13.5f, kRearRadius, -14.0f}, rear_spin},
        Part{&tm.front_wheel, Vec3{-11.0f, kFrontRadius, 16.0f}, front_spin},
        Part{&tm.front_wheel, Vec3{11.0f, kFrontRadius, 16.0f}, front_spin},
    };
}

// Wheel with its axle along x. Tyre, a yellow rim, five spokes, and a white marker
// on the tyre so the rotation is visible.
VoxelModel make_wheel(int width, float radius) {
    const int size = int(radius * 2.0f);
    VoxelModel w(width, size, size);
    const float c = radius;
    constexpr float kTwoPi = 6.2831853f;
    for (int y = 0; y < size; ++y)
        for (int z = 0; z < size; ++z) {
            const float dy = y + 0.5f - c, dz = z + 0.5f - c;
            const float d = std::sqrt(dy * dy + dz * dz);
            if (d > radius) continue;
            const float angle = std::atan2(dz, dy); // 0 = top of the wheel
            uint8_t mat;
            if (d > radius - 3.0f) {
                const bool marker = std::fabs(angle) < 0.35f;
                mat = marker ? uint8_t(Plank) : uint8_t(Tire);
            } else if (d > 3.0f) {
                // Spokes: five radial bars.
                float a = std::fmod(angle + kTwoPi, kTwoPi / 5.0f);
                a = std::min(a, kTwoPi / 5.0f - a);
                mat = (a * d < 0.9f) ? uint8_t(Metal) : uint8_t(Rim);
            } else {
                mat = Metal; // hub
            }
            w.fill(0, y, z, width - 1, y, z, mat);
        }
    return w;
}

// Body of the tractor, without wheels. Voxels are 2.5 cm.
VoxelModel make_body() {
    // 30 wide (x), 41 high (y), 56 long (z).
    VoxelModel m(30, 41, 56);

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

// Stamps every non-empty voxel of the parts that lies in the area around the pose.
// The inverse mapping goes from each world cell to a model voxel, so rotated parts have no holes.
void stamp_parts(World& world, const std::vector<Part>& parts, const Pose& pose) {
    const Frame f = frame_of(pose.yaw);
    const int x0 = int(std::floor(pose.x - kStampRadius)), x1 = int(std::ceil(pose.x + kStampRadius));
    const int z0 = int(std::floor(pose.z - kStampRadius)), z1 = int(std::ceil(pose.z + kStampRadius));
    for (int wy = 1; wy <= 60; ++wy)
        for (int wz = z0; wz <= z1; ++wz)
            for (int wx = x0; wx <= x1; ++wx) {
                if (!world.inside(wx, wy, wz)) continue;
                const Vec3 rel{float(wx) + 0.5f - pose.x, float(wy) + 0.5f - kBaseY, float(wz) + 0.5f - pose.z};
                const Vec3 local{dot(rel, f.right), rel.y, dot(rel, f.fwd)};
                for (const Part& p : parts) {
                    int ix, iy, iz;
                    to_index(p, local, ix, iy, iz);
                    const uint8_t v = p.model->get(ix, iy, iz);
                    if (v != Empty) {
                        world.set(wx, wy, wz, v);
                        break;
                    }
                }
            }
}

} // namespace

TractorModel make_tractor_model() {
    TractorModel tm;
    tm.body = make_body();
    tm.rear_wheel = make_wheel(3, kRearRadius);
    tm.front_wheel = make_wheel(2, kFrontRadius);
    return tm;
}

void stamp_tractor(World& world, const TractorModel& model, const Tractor& tractor) {
    stamp_parts(world, parts_of(model, tractor.roll), tractor.pose);
}

bool tractor_collides(const World& w, const TractorModel& tm, const Pose& pose) {
    for (const Part& p : parts_of(tm, 0.0f)) {
        const VoxelModel& m = *p.model;
        for (int iy = 0; iy < m.ny; ++iy)
            for (int iz = 0; iz < m.nz; ++iz)
                for (int ix = 0; ix < m.nx; ++ix) {
                    if (m.get(ix, iy, iz) == Empty) continue;
                    const Vec3 q = model_point(pose, to_local(p, Vec3{ix + 0.5f, iy + 0.5f, iz + 0.5f}));
                    if (is_solid(w.get(int(std::floor(q.x)), int(std::floor(q.y)), int(std::floor(q.z)))))
                        return true;
                }
    }
    return false;
}

bool step_tractor(Tractor& t, const World& w, const TractorModel& tm, const TractorControls& c, float dt) {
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
    if (out_of_bounds || tractor_collides(w, tm, next)) {
        t.speed = -v * 0.2f; // bump back a little and stop
        return false;
    }

    t.pose = next;
    t.speed = v;
    t.roll += v * dt;
    return true;
}

std::vector<SpotLight> headlights(const Pose& pose) {
    const Frame f = frame_of(pose.yaw);
    std::vector<SpotLight> lights;
    // Lamp positions in tractor-local space, one brick in front of the headlight voxels.
    for (const float lateral : {-6.0f, 6.0f}) {
        SpotLight l;
        l.position = model_point(pose, Vec3{lateral, 15.0f, 27.0f});
        l.direction = normalize(f.fwd + Vec3{0.0f, -0.12f, 0.0f});
        lights.push_back(l);
    }
    return lights;
}
