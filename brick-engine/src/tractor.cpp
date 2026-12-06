#include "tractor.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

// Sizes in bricks (2.5 cm), from the real tractor (wheelbase 2.90 m, height 3.2 m,
// rear tyres 2.05 m, front tyres 1.60 m, rear tyres 65 cm wide) at about 1:3.5.
constexpr float kBaseY = 1.0f;        // world height of the ground the tyres stand on
constexpr float kMargin = 36.0f;      // keeps the tractor away from the world border
constexpr float kRearR = 11.75f, kFrontR = 9.1f;   // tyre radius
constexpr float kRearW = 7.4f, kFrontW = 6.2f;     // tyre width
constexpr float kRearRim = 5.6f, kFrontRim = 4.35f; // rim radius
constexpr float kRearZ = -16.5f, kFrontZ = 16.5f;  // axles: wheelbase 33 bricks
constexpr float kRearX = 11.3f, kFrontX = 11.0f;   // wheel centres from the middle
constexpr float kBoundRadius = 36.0f;              // sphere around the whole tractor
constexpr float kPi = 3.14159265f;
constexpr uint8_t kSkip = MicroModel::kSkip;

bool is_solid(uint8_t m) {
    return m != Empty && m != FlowerPink && m != FlowerYellow && m != FlowerWhite && m != TallGrass;
}

struct Frame {
    Vec3 right, fwd;
};

Frame frame_of(float yaw) {
    return Frame{Vec3{-std::cos(yaw), 0.0f, std::sin(yaw)}, Vec3{std::sin(yaw), 0.0f, std::cos(yaw)}};
}

Vec3 world_point(const Pose& p, Vec3 local) {
    const Frame f = frame_of(p.yaw);
    return Vec3{p.x, kBaseY, p.z} + f.right * local.x + Vec3{0.0f, local.y, 0.0f} + f.fwd * local.z;
}

// ---- Shapes --------------------------------------------------------------------------

// Inside a box with all edges rounded by r.
bool in_rounded_box(Vec3 p, Vec3 a, Vec3 b, float r) {
    const Vec3 c = (a + b) * 0.5f, h = (b - a) * 0.5f;
    const float qx = std::fabs(p.x - c.x) - (h.x - r), qy = std::fabs(p.y - c.y) - (h.y - r),
                qz = std::fabs(p.z - c.z) - (h.z - r);
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f), oz = std::max(qz, 0.0f);
    return std::sqrt(ox * ox + oy * oy + oz * oz) + std::min(std::max(qx, std::max(qy, qz)), 0.0f) <= r;
}

void box(MicroModel& m, Vec3 a, Vec3 b, uint8_t mat) {
    m.paint(a, b, [=](Vec3 p) {
        return (p.x >= a.x && p.x <= b.x && p.y >= a.y && p.y <= b.y && p.z >= a.z && p.z <= b.z) ? mat : kSkip;
    });
}

void rounded_box(MicroModel& m, Vec3 a, Vec3 b, float r, uint8_t mat) {
    m.paint(a, b, [=](Vec3 p) { return in_rounded_box(p, a, b, r) ? mat : kSkip; });
}

void cylinder_x(MicroModel& m, float y, float z, float r, float x0, float x1, uint8_t mat) {
    m.paint({x0, y - r, z - r}, {x1, y + r, z + r}, [=](Vec3 p) {
        const float dy = p.y - y, dz = p.z - z;
        return (p.x >= x0 && p.x <= x1 && dy * dy + dz * dz <= r * r) ? mat : kSkip;
    });
}

void cylinder_y(MicroModel& m, float x, float z, float r, float y0, float y1, uint8_t mat) {
    m.paint({x - r, y0, z - r}, {x + r, y1, z + r}, [=](Vec3 p) {
        const float dx = p.x - x, dz = p.z - z;
        return (p.y >= y0 && p.y <= y1 && dx * dx + dz * dz <= r * r) ? mat : kSkip;
    });
}

void cylinder_z(MicroModel& m, float x, float y, float r, float z0, float z1, uint8_t mat) {
    m.paint({x - r, y - r, z0}, {x + r, y + r, z1}, [=](Vec3 p) {
        const float dx = p.x - x, dy = p.y - y;
        return (p.z >= z0 && p.z <= z1 && dx * dx + dy * dy <= r * r) ? mat : kSkip;
    });
}

// A rod with round ends from a to b.
void capsule(MicroModel& m, Vec3 a, Vec3 b, float r, uint8_t mat) {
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
void both_sides(const std::function<void(float)>& f) {
    f(1.0f);
    f(-1.0f);
}

float fract(float v) { return v - std::floor(v); }

// ---- Body ----------------------------------------------------------------------------

// The bonnet is narrow and drops a little towards the front, with a rounded nose.
float bonnet_top(float z) {
    float top = 23.4f - 3.6f * (z + 2.0f) / 28.5f;
    if (z > 24.5f) top -= (z - 24.5f) * (z - 24.5f) * 0.5f;
    return top;
}

// Half width of the bonnet at height y: a little wider at the bottom, rounded on top.
// Negative if the point is above the bonnet.
float bonnet_half_width(float y, float top) {
    constexpr float kBottom = 11.0f, kRound = 1.4f;
    float h = 3.4f + 1.0f * (1.0f - std::clamp((y - kBottom) / (top - kBottom), 0.0f, 1.0f));
    if (y > top - kRound) {
        const float dy = y - (top - kRound);
        if (dy > kRound) return -1.0f;
        h = h - kRound + std::sqrt(kRound * kRound - dy * dy);
    }
    return h;
}

// Cab: almost all glass, with rounded vertical corners.
constexpr float kCabX = 9.3f, kCabZ0 = -22.5f, kCabZ1 = -0.8f, kCabY0 = 16.8f, kCabY1 = 34.3f;
constexpr float kCabRound = 1.4f;

// Inside the cab outline; corner tells how close the point is to a vertical corner.
bool in_cab(Vec3 p, bool& corner) {
    if (p.y < kCabY0 || p.y > kCabY1) return false;
    const float zc = (kCabZ0 + kCabZ1) * 0.5f, hz = (kCabZ1 - kCabZ0) * 0.5f;
    const float dx = std::fabs(p.x) - (kCabX - kCabRound), dz = std::fabs(p.z - zc) - (hz - kCabRound);
    if (dx > kCabRound || dz > kCabRound) return false;
    const float ox = std::max(dx, 0.0f), oz = std::max(dz, 0.0f);
    if (ox * ox + oz * oz > kCabRound * kCabRound) return false;
    // The rear corners sit on the rear mudguards, above the tyres.
    const float ry = p.y - kRearR, rz = p.z - kRearZ;
    if (std::fabs(p.x) > 7.0f && ry * ry + rz * rz < (kRearR + 1.7f) * (kRearR + 1.7f)) return false;
    corner = dx > -0.25f && dz > -0.25f;
    return true;
}

MicroModel make_body() {
    MicroModel m({-16.5f, 0.0f, -32.5f}, {16.5f, 39.5f, 32.5f});

    // Frame, engine and gearbox (dark grey).
    box(m, {-4.0f, 6.5f, -10.0f}, {4.0f, 13.0f, 25.0f}, Chassis);
    rounded_box(m, {-6.5f, 7.0f, -24.0f}, {6.5f, 17.0f, -9.0f}, 1.0f, Chassis);
    cylinder_x(m, kRearR, kRearZ, 2.2f, -8.2f, 8.2f, Chassis);                 // rear axle housings
    box(m, {-7.8f, 7.8f, 15.2f}, {7.8f, 10.4f, 17.8f}, Chassis);                 // front axle
    box(m, {-3.0f, 7.0f, 14.0f}, {3.0f, 11.0f, 19.0f}, Chassis);                 // axle pivot

    // Front linkage with a ballast weight below the grille.
    box(m, {-4.5f, 6.5f, 24.5f}, {4.5f, 12.0f, 27.5f}, Chassis);
    rounded_box(m, {-6.5f, 5.5f, 27.0f}, {6.5f, 12.5f, 31.0f}, 0.6f, Chassis);

    // Bonnet (green).
    m.paint({-4.6f, 10.9f, -2.0f}, {4.6f, 23.6f, 27.0f}, [](Vec3 p) {
        const float top = bonnet_top(p.z);
        if (p.y < 11.0f || p.y > top || p.z > 26.5f) return kSkip;
        return std::fabs(p.x) <= bonnet_half_width(p.y, top) ? uint8_t(TractorPaint) : kSkip;
    });
    // Cooling vents along the sides of the bonnet.
    m.paint({-4.6f, 12.5f, 6.0f}, {4.6f, 17.0f, 22.0f}, [](Vec3 p) {
        const float h = bonnet_half_width(p.y, bonnet_top(p.z));
        if (std::fabs(p.x) > h || std::fabs(p.x) < h - 0.35f) return kSkip;
        return fract(p.z) < 0.5f ? uint8_t(BlackTrim) : kSkip;
    });
    // Grille with slats, and the headlights in the upper corners of the nose.
    m.paint({-2.3f, 11.5f, 25.6f}, {2.3f, 17.0f, 26.7f}, [](Vec3 p) {
        return (int(std::floor(p.y * 4.0f)) % 2 == 0) ? uint8_t(Chassis) : uint8_t(BlackTrim);
    });
    both_sides([&](float s) {
        box(m, {s > 0 ? 2.4f : -3.6f, 15.4f, 25.3f}, {s > 0 ? 3.6f : -2.4f, 17.2f, 26.5f}, Headlight);
    });

    // Cab floor, then the glass cab with black corner posts and frame.
    box(m, {-8.5f, 15.0f, kCabZ0}, {8.5f, kCabY0, kCabZ1}, Chassis);
    m.paint({-kCabX, kCabY0, kCabZ0}, {kCabX, kCabY1, kCabZ1}, [](Vec3 p) {
        bool corner = false;
        if (!in_cab(p, corner)) return kSkip;
        if (corner || p.y < kCabY0 + 0.8f || p.y > kCabY1 - 0.7f) return uint8_t(BlackTrim);
        return uint8_t(Glass);
    });

    // Roof: green, with a black edge underneath and four work lights at the front.
    const Vec3 roof_lo{-10.2f, kCabY1, -23.4f}, roof_hi{10.2f, 36.6f, 0.4f};
    m.paint(roof_lo, roof_hi, [=](Vec3 p) {
        if (!in_rounded_box(p, roof_lo, roof_hi, 0.8f)) return kSkip;
        return p.y < kCabY1 + 0.45f ? uint8_t(BlackTrim) : uint8_t(TractorPaint);
    });
    for (const float xc : {-7.0f, -2.5f, 2.5f, 7.0f})
        box(m, {xc - 0.7f, 34.85f, 0.0f}, {xc + 0.7f, 35.5f, 0.55f}, Headlight);

    // Rear mudguards: wide arcs over the rear tyres, with an inner wall, tail lights at
    // the back and amber indicators at the front.
    m.paint({-15.8f, kRearR, kRearZ - kRearR - 1.8f}, {15.8f, 2.0f * kRearR + 1.8f, kRearZ + kRearR + 1.8f}, [](Vec3 p) {
        const float ax = std::fabs(p.x);
        if (ax < 7.0f || ax > 15.6f) return kSkip;
        const float dy = p.y - kRearR, dz = p.z - kRearZ;
        const float r = std::sqrt(dy * dy + dz * dz), a = std::atan2(dz, dy); // a = 0 on top, > 0 forward
        if (a < -1.25f || a > 0.5f || dy < 0.0f) return kSkip;
        const bool shell = r >= kRearR + 1.0f && r <= kRearR + 1.6f;
        const bool inner_wall = ax <= 7.6f && r <= kRearR + 1.6f && r >= kRearR * 0.45f;
        if (!shell && !inner_wall) return kSkip;
        if (shell && a < -1.13f && ax > 12.3f) return uint8_t(Rim); // tail light
        if (shell && a > 0.4f && ax > 13.3f) return uint8_t(Hay);   // indicator
        return uint8_t(TractorPaint);
    });

    // Front mudguards on brackets from the axle.
    m.paint({-14.5f, kFrontR, kFrontZ - kFrontR - 1.2f}, {14.5f, 2.0f * kFrontR + 1.2f, kFrontZ + kFrontR + 1.2f}, [](Vec3 p) {
        const float ax = std::fabs(p.x);
        if (ax < 7.6f || ax > 14.4f) return kSkip;
        const float dy = p.y - kFrontR, dz = p.z - kFrontZ;
        const float r = std::sqrt(dy * dy + dz * dz), a = std::atan2(dz, dy);
        return (std::fabs(a) <= 0.85f && r >= kFrontR + 0.6f && r <= kFrontR + 1.1f) ? uint8_t(TractorPaint) : kSkip;
    });
    both_sides([&](float s) {
        box(m, {s > 0 ? 6.9f : -7.5f, kFrontR, kFrontZ - 0.6f}, {s > 0 ? 7.5f : -6.9f, 2.0f * kFrontR + 1.0f, kFrontZ + 0.6f}, Chassis);
    });

    // Mirrors on long arms from the front corner posts.
    both_sides([&](float s) {
        capsule(m, {s * 9.2f, 31.0f, -1.2f}, {s * 12.6f, 30.6f, -0.8f}, 0.25f, BlackTrim);
        rounded_box(m, {s > 0 ? 12.1f : -13.1f, 26.8f, -1.6f}, {s > 0 ? 13.1f : -12.1f, 31.2f, -0.3f}, 0.3f, BlackTrim);
    });

    // Exhaust: an upright pipe beside the right front post, ending above the roof.
    cylinder_y(m, 10.2f, -3.0f, 0.7f, 17.0f, 37.6f, Chassis);
    cylinder_y(m, 10.2f, -3.0f, 0.75f, 37.6f, 38.4f, Metal);

    // Left: steps up to the door, and the fuel tank. Right: a tank for the exhaust fluid.
    for (const float y : {5.5f, 9.0f, 12.5f})
        box(m, {-11.4f, y, -4.0f}, {-9.0f, y + 0.6f, -0.2f}, BlackTrim);
    box(m, {-11.4f, 5.5f, -4.0f}, {-11.0f, 16.0f, -3.5f}, BlackTrim);
    box(m, {-11.4f, 5.5f, -0.7f}, {-11.0f, 16.0f, -0.2f}, BlackTrim);
    rounded_box(m, {-8.8f, 7.5f, 0.5f}, {-5.0f, 14.5f, 6.5f}, 0.6f, Chassis);
    rounded_box(m, {5.0f, 8.0f, -3.0f}, {8.8f, 13.5f, 5.5f}, 0.6f, Chassis);

    // Rear three-point linkage, lift arms and PTO shaft.
    both_sides([&](float s) {
        capsule(m, {s * 4.5f, 8.5f, -23.0f}, {s * 4.5f, 6.5f, -31.0f}, 0.55f, Chassis);
        capsule(m, {s * 3.5f, 17.0f, -21.0f}, {s * 3.5f, 16.0f, -27.0f}, 0.5f, Chassis);
        capsule(m, {s * 3.5f, 16.0f, -27.0f}, {s * 4.5f, 7.5f, -27.5f}, 0.35f, Chassis);
    });
    capsule(m, {0.0f, 16.0f, -24.0f}, {0.0f, 15.0f, -30.5f}, 0.5f, Chassis);
    cylinder_z(m, 0.0f, 9.5f, 0.6f, -26.5f, -24.0f, Metal);

    m.bake();
    return m;
}

// ---- Wheels --------------------------------------------------------------------------

// Wheel centred on its hub, axle along x, outer side towards +x. Tyre with chevron lugs,
// red rim with a dished centre disc and round holes, dark hub with wheel nuts.
MicroModel make_wheel(float R, float W, float rim_r, float pitch, int holes) {
    const float hw = W * 0.5f;
    MicroModel m({-hw - 0.2f, -R - 0.2f, -R - 0.2f}, {hw + 0.2f, R + 0.2f, R + 0.2f});
    const float hub_r = 0.34f * rim_r;
    m.paint(m.lo(), m.hi(), [=](Vec3 p) {
        const float ax = std::fabs(p.x), u = ax / hw;
        if (u > 1.0f) return kSkip;
        const float r = std::sqrt(p.y * p.y + p.z * p.z);
        const float u6 = u * u * u * u * u * u;

        // Tyre: rounded carcass, lugs on the tread that meet in a V.
        const float carcass = (R - 0.75f) - 1.3f * u6;
        if (r >= rim_r - 0.15f && r <= carcass) return uint8_t(Tire);
        if (r > carcass && r <= R - 0.5f * u6 && u <= 0.97f && ax > 0.25f) {
            const float theta = std::atan2(p.z, p.y);
            const float s = theta * R / pitch + (p.x > 0.0f ? 0.5f : 0.0f) + ax * 0.38f;
            return fract(s) < 0.42f ? uint8_t(Tire) : kSkip;
        }
        if (r > rim_r) return kSkip;

        // Rim: barrel and flange, a disc set outwards with holes, then the hub.
        if (r >= rim_r - 0.45f && ax <= hw - 0.35f) return uint8_t(Rim);
        if (r >= rim_r - 0.8f && ax >= hw - 0.9f && ax <= hw - 0.35f) return uint8_t(Rim);
        if (r <= hub_r) {
            if (p.x >= -2.2f && p.x <= 0.55f * hw) return uint8_t(Chassis);
            if (p.x > 0.55f * hw && p.x <= 0.55f * hw + 0.6f) {
                if (r <= 0.38f * hub_r) return uint8_t(Metal); // hub cap
                const float a = std::atan2(p.z, p.y);
                const float k = std::round(a / (2.0f * kPi / 10.0f)) * (2.0f * kPi / 10.0f);
                const float bx = std::cos(k) * 0.72f * hub_r, bz = std::sin(k) * 0.72f * hub_r;
                const float dy = p.y - bx, dz = p.z - bz;
                return dy * dy + dz * dz <= 0.08f ? uint8_t(Metal) : kSkip; // wheel nuts
            }
            return kSkip;
        }
        if (p.x >= 0.12f * hw && p.x <= 0.32f * hw) {
            const float ring = 0.5f * (hub_r + rim_r), hole = 0.2f * (rim_r - hub_r);
            const float a = std::atan2(p.z, p.y);
            const float k = std::round(a / (2.0f * kPi / float(holes))) * (2.0f * kPi / float(holes));
            const float dy = p.y - std::cos(k) * ring, dz = p.z - std::sin(k) * ring;
            return dy * dy + dz * dz <= hole * hole ? kSkip : uint8_t(Rim);
        }
        return kSkip;
    });
    m.bake();
    return m;
}

// ---- Placing the parts ---------------------------------------------------------------

struct Placement {
    const MicroModel* model;
    Vec3 offset;   // tractor-local position of the model origin
    float spin;    // rotation around the axle (x)
    bool mirror;   // left wheels: the model's outer side faces -x
};

std::vector<Placement> placements(const TractorModel& tm, float roll) {
    const float rs = roll / kRearR, fs = roll / kFrontR;
    return {
        {&tm.body, {0.0f, 0.0f, 0.0f}, 0.0f, false},
        {&tm.rear_wheel, {kRearX, kRearR, kRearZ}, rs, false},
        {&tm.rear_wheel, {-kRearX, kRearR, kRearZ}, rs, true},
        {&tm.front_wheel, {kFrontX, kFrontR, kFrontZ}, fs, false},
        {&tm.front_wheel, {-kFrontX, kFrontR, kFrontZ}, fs, true},
    };
}

// Tractor-local vector to model space and back (rotation around x, then the mirror).
Vec3 to_model(const Placement& p, Vec3 v, float cs, float sn) {
    if (p.mirror) v.x = -v.x;
    return {v.x, v.y * cs + v.z * sn, -v.y * sn + v.z * cs};
}
Vec3 from_model(const Placement& p, Vec3 v, float cs, float sn) {
    Vec3 r{v.x, v.y * cs - v.z * sn, v.y * sn + v.z * cs};
    if (p.mirror) r.x = -r.x;
    return r;
}

} // namespace

TractorModel make_tractor_model() {
    TractorModel tm;
    tm.body = make_body();
    tm.rear_wheel = make_wheel(kRearR, kRearW, kRearRim, 2.3f, 8);
    tm.front_wheel = make_wheel(kFrontR, kFrontW, kFrontRim, 1.9f, 6);
    for (const Placement& p : placements(tm, 0.0f))
        for (const Vec3 c : p.model->occupied_brick_centres())
            tm.collision_points.push_back(p.offset + from_model(p, c, 1.0f, 0.0f));
    return tm;
}

bool TractorObject::trace(const Ray& ray, float max_t, Hit& hit) const {
    // Quick test against a sphere around the whole tractor.
    const Vec3 centre{pose_.x, kBaseY + 19.0f, pose_.z};
    const Vec3 oc = ray.origin - centre;
    const float b = dot(oc, ray.dir), c = dot(oc, oc) - kBoundRadius * kBoundRadius;
    const float disc = b * b - c;
    if (disc < 0.0f) return false;
    const float sq = std::sqrt(disc);
    if (-b + sq < 0.0f || -b - sq > max_t) return false;

    // Ray in tractor-local space. All transforms keep lengths, so t stays the same.
    const Frame f = frame_of(pose_.yaw);
    const Vec3 rel = ray.origin - Vec3{pose_.x, kBaseY, pose_.z};
    const Vec3 lo{dot(rel, f.right), rel.y, dot(rel, f.fwd)};
    const Vec3 ld{dot(ray.dir, f.right), ray.dir.y, dot(ray.dir, f.fwd)};

    bool found = false;
    float best = max_t;
    MicroModel::TraceHit th, best_hit;
    Vec3 best_normal;
    for (const Placement& p : placements(model_, roll_)) {
        const float cs = std::cos(p.spin), sn = std::sin(p.spin);
        const Vec3 mo = to_model(p, lo - p.offset, cs, sn);
        const Vec3 md = to_model(p, ld, cs, sn);
        if (p.model->trace(mo, md, best, th) && th.t < best) {
            best = th.t;
            best_hit = th;
            best_normal = from_model(p, th.normal, cs, sn);
            found = true;
        }
    }
    if (!found) return false;

    hit = Hit{};
    hit.hit = true;
    hit.t = best;
    hit.material = best_hit.material;
    hit.normal = f.right * best_normal.x + Vec3{0.0f, best_normal.y, 0.0f} + f.fwd * best_normal.z;
    hit.x = best_hit.mx; // model micro-voxel: keeps colour jitter fixed to the tractor
    hit.y = best_hit.my;
    hit.z = best_hit.mz;
    return true;
}

bool tractor_collides(const World& w, const TractorModel& tm, const Pose& pose) {
    for (const Vec3& c : tm.collision_points) {
        const Vec3 q = world_point(pose, c);
        if (is_solid(w.get(int(std::floor(q.x)), int(std::floor(q.y)), int(std::floor(q.z))))) return true;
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

    const bool out_of_bounds = next.x < kMargin || next.x > float(w.nx()) - kMargin ||
                               next.z < kMargin || next.z > float(w.nz()) - kMargin;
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
    // A little in front of the headlight voxels in the nose of the bonnet.
    for (const float lateral : {-3.0f, 3.0f}) {
        SpotLight l;
        l.position = world_point(pose, Vec3{lateral, 16.3f, 27.3f});
        l.direction = normalize(f.fwd + Vec3{0.0f, -0.12f, 0.0f});
        lights.push_back(l);
    }
    return lights;
}
