#include "scythe.h"

#include <algorithm>
#include <cmath>

#include "object.h"
#include "shapes.h"

using namespace shapes;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kScale = 0.25f; // world bricks per model unit (3.125 cm)
constexpr float kM = 32.0f;     // model units per metre

// Rest pose, model units: the end of the snath at the blade (heel) and its top end.
const Vec3 kHeel{-0.40f * kM, 0.06f * kM, 1.30f * kM};
const Vec3 kTop{0.14f * kM, 0.93f * kM, 0.22f * kM};
constexpr float kBladeY = 0.55f;       // underside of the blade: 1.7 cm above the ground
constexpr float kBladeR = 1.60f * kM;  // radius of the blade's back
constexpr float kBladeLen = 0.70f * kM;
constexpr float kBladeW = 0.06f * kM;  // width at the heel
const float kPhiMax = kBladeLen / kBladeR;
const Vec3 kBladeCentre{kHeel.x, kBladeY, kHeel.z - kBladeR};

float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }
float ease(float k) { k = clamp01(k); return k * k * (3.0f - 2.0f * k); }

Vec3 blade_point(float phi, float r) {
    return kBladeCentre + Vec3{std::sin(phi) * r, 0.0f, std::cos(phi) * r};
}

// Width of the blade at a fraction k of its length: wide at the heel, then a long, slow taper
// that turns into a point over the last few centimetres.
float blade_width(float k) {
    const float w = kBladeW * (1.0f - 0.78f * k);
    return k < 0.9f ? w : w * std::max(0.0f, (1.0f - k) / 0.1f);
}

// Rotation of the rest pose for a stroke: first tipped about the left-right axis through the
// top of the snath (lift), then turned about the farmer's vertical axis.
struct PoseXf {
    float ct, st, cb, sb;
    explicit PoseXf(const ScythePose& p)
        : ct(std::cos(p.turn)), st(std::sin(p.turn)), cb(std::cos(p.lift / 40.0f)), sb(std::sin(p.lift / 40.0f)) {}
    Vec3 dir(Vec3 v) const {
        const Vec3 a{v.x, v.y * cb + v.z * sb, -v.y * sb + v.z * cb};
        return {a.x * ct + a.z * st, a.y, -a.x * st + a.z * ct};
    }
    Vec3 point(Vec3 p) const { return dir(p - kTop) + Vec3{kTop.x * ct + kTop.z * st, kTop.y, -kTop.x * st + kTop.z * ct}; }
};

} // namespace

MicroModel make_scythe(ScytheGrips& grips) {
    MicroModel m({-26.0f, 0.0f, -4.0f}, {18.0f, 34.0f, 46.0f});

    // Snath: a gentle bow (a quadratic curve), slightly thicker at the bottom, rounded ends.
    const Vec3 d = normalize(kHeel - kTop); // down the snath
    const Vec3 bow = kTop * 0.5f + kHeel * 0.5f + Vec3{0.0f, 0.9f, 0.0f};
    const auto snath_at = [&](float u) { // u = 0 at the top, 1 at the heel
        const float a = 1.0f - u;
        return kTop * (a * a) + bow * (2.0f * a * u) + kHeel * (u * u);
    };
    const int n = 60;
    for (int i = 0; i < n; ++i) {
        const float u0 = float(i) / float(n), u1 = float(i + 1) / float(n);
        capsule(m, snath_at(u0), snath_at(u1), 0.42f + 0.06f * u0, AshWood);
    }
    const float snath_len = length(kHeel - kTop);

    // Grips: turned ash, 12 cm long, a little thicker at the free end, held by a steel clamp.
    const Vec3 side = normalize(Vec3{-d.z, 0.0f, d.x});           // to the right of the snath
    const Vec3 g = normalize(side + Vec3{0.0f, 0.38f, 0.0f} + d * -0.15f);
    grips.dir = g;
    const float at[2] = {2.4f / snath_len, (2.4f + 21.0f) / snath_len}; // 7.5 cm and 73 cm below the top
    for (int k = 0; k < 2; ++k) {
        const Vec3 base = snath_at(at[k]);
        const Vec3 end = base + g * 4.4f;
        capsule(m, base + g * 0.4f, base + g * 1.1f, 0.42f, AshWood); // neck
        for (int s = 0; s < 8; ++s) {                                  // the body of the grip, swelling
            const float a = float(s) / 8.0f, b = float(s + 1) / 8.0f;
            capsule(m, base + g * (1.1f + 3.1f * a), base + g * (1.1f + 3.1f * b), 0.5f + 0.12f * std::sin(kPi * b * 0.8f), AshWood);
        }
        sphere(m, end - g * 0.2f, 0.52f, AshWood);
        // Clamp: a steel band round the snath with a bolt and a nut.
        const Vec3 c0 = base - d * 0.7f, c1 = base + d * 0.7f;
        capsule(m, c0, c1, 0.62f, Metal);
        capsule(m, base - g * 0.7f, base - g * 1.05f, 0.28f, Metal);
        sphere(m, base - g * 1.15f, 0.3f, Metal);
        (k == 0 ? grips.top : grips.lower) = base + g * 2.6f;
    }

    // Ring clamp at the heel, with two bolts, and the tang running into it along the snath.
    for (int i = 0; i < 3; ++i) {
        const Vec3 a = kHeel - d * (0.3f + 1.1f * float(i)), b = kHeel - d * (1.2f + 1.1f * float(i));
        capsule(m, a, b, 0.66f, Metal);
    }
    for (const float s : {0.9f, 2.6f}) {
        const Vec3 c = kHeel - d * s;
        capsule(m, c, c + side * 0.95f, 0.22f, Metal);
        sphere(m, c + side * 1.0f, 0.3f, Metal);
    }
    // Neck ("beard") of the blade: from the heel of the blade up into the ring.
    const Vec3 heel_blade = blade_point(0.0f, kBladeR - 0.9f) + Vec3{0.0f, 0.15f, 0.0f};
    capsule(m, heel_blade, heel_blade + Vec3{0.0f, 0.5f, 0.0f} + (kHeel - heel_blade) * 0.4f, 0.32f, ScytheSteel);
    capsule(m, heel_blade + Vec3{0.0f, 0.5f, 0.0f} + (kHeel - heel_blade) * 0.4f, kHeel, 0.3f, ScytheSteel);
    capsule(m, kHeel, kHeel - d * 3.2f, 0.26f, ScytheSteel);

    // The blade: a curved plate one micro-voxel (3.9 mm) thick, with the rib along its back
    // and the honed edge along its inner side.
    const Vec3 tip = blade_point(kPhiMax, kBladeR);
    const Vec3 lo{kHeel.x - 2.0f, kBladeY - 0.1f, tip.z - kBladeW - 1.0f};
    const Vec3 hi{tip.x + 1.0f, kBladeY + 0.6f, kHeel.z + 0.6f};
    m.paint(lo, hi, [](Vec3 p) -> uint8_t {
        const float dx = p.x - kBladeCentre.x, dz = p.z - kBladeCentre.z;
        const float r = std::sqrt(dx * dx + dz * dz), phi = std::atan2(dx, dz);
        if (phi < -0.03f || phi > kPhiMax) return kSkip;
        const float k = clamp01(phi / kPhiMax);
        const float w = blade_width(k);
        const float inner = kBladeR - w;
        if (r < inner || r > kBladeR + 0.08f) return kSkip;
        const float h = p.y - kBladeY;
        if (h < 0.0f) return kSkip;
        // The rib: raised along the back, lower towards the tip.
        const float rib = 0.25f + 0.2f * (1.0f - k);
        if (r > kBladeR - 0.32f) return h < rib ? uint8_t(ScytheSteel) : kSkip;
        if (h > 0.125f) return kSkip;
        // A bevel about 1 cm wide, honed bright, along the edge.
        return r < inner + 0.33f ? uint8_t(ScytheEdge) : uint8_t(ScytheSteel);
    });
    m.bake();
    return m;
}

ScythePose scythe_pose(float t) {
    ScythePose p;
    if (t < 0.0f || t >= kSwingTime) return p;
    if (t < 0.30f) {                   // wind up to the right, the blade just off the ground
        const float k = t / 0.30f;
        p.turn = -0.95f * ease(k);
        p.lift = 3.5f * std::sin(kPi * k) + 0.4f * k;
    } else if (t < 0.70f) {            // the cut: right to left, skimming the ground
        const float k = (t - 0.30f) / 0.40f;
        p.turn = -0.95f + 1.95f * ease(k);
        p.lift = 0.4f * (1.0f - k);
        p.cutting = true;
    } else {                           // lift it over the swath and bring it back
        const float k = (t - 0.70f) / 0.40f;
        p.turn = 1.0f * (1.0f - ease(k));
        p.lift = 5.0f * std::sin(kPi * k);
    }
    return p;
}

void blade_line(const ScythePose& pose, Vec3& heel, Vec3& tip) {
    const PoseXf x(pose);
    heel = x.point(blade_point(0.0f, kBladeR - kBladeW * 0.5f));
    tip = x.point(blade_point(kPhiMax * 0.97f, kBladeR - 0.3f));
}

void HeldScythe::set(Vec3 feet, float yaw, const ScythePose& pose, bool visible) {
    parts_.clear();
    feet_ = feet;
    yaw_ = yaw;
    if (!visible) return;
    const Frame f(yaw);
    const PoseXf x(pose);
    const auto wdir = [&](Vec3 v) { return f.to_world(v); };

    // The scythe itself: model space is the farmer's space, moved by the pose.
    const Vec3 t = x.point(Vec3{0.0f, 0.0f, 0.0f});
    parts_.push_back({&scythe_, feet + f.to_world(t * kScale), wdir(x.dir({1.0f, 0.0f, 0.0f})),
                      wdir(x.dir({0.0f, 1.0f, 0.0f})), wdir(x.dir({0.0f, 0.0f, 1.0f}))});

    // Forearms with the hands round the grips, pointing back towards the shoulders, which
    // turn a little with the stroke.
    const float tc = std::cos(pose.turn * 0.35f), ts = std::sin(pose.turn * 0.35f);
    const Vec3 g = x.dir(grips_.dir);
    for (int s = 0; s < 2; ++s) {
        const Vec3 grip = x.point(s == 0 ? grips_.top : grips_.lower);
        const Vec3 sh0{s == 0 ? 6.4f : -6.4f, 46.0f, 1.5f};
        const Vec3 shoulder{sh0.x * tc + sh0.z * ts, sh0.y, -sh0.x * ts + sh0.z * tc};
        const Vec3 az = g;
        const Vec3 u = normalize(shoulder - grip);
        const Vec3 ay = normalize(u - az * dot(u, az));
        const Vec3 ax = cross(ay, az);
        const Vec3 palm{s == 0 ? -0.6f : 0.6f, -10.3f, 0.2f};
        const Vec3 o = grip - (ax * palm.x + ay * palm.y + az * palm.z);
        parts_.push_back({s == 0 ? &body_.forearm_watch : &body_.forearm, feet + f.to_world(o * kScale), wdir(ax),
                          wdir(ay), wdir(az)});
        // The upper arm in its rolled-up sleeve, from the elbow (o) up towards the shoulder.
        const Vec3 uy = normalize(shoulder - o);
        const Vec3 ux = normalize(cross(uy, az));
        const Vec3 uz = cross(ux, uy);
        parts_.push_back({&body_.upper_arm, feet + f.to_world((o + uy * 10.6f) * kScale), wdir(ux), wdir(uy), wdir(uz)});
    }

    // A sphere round everything, for a quick test.
    centre_ = feet + f.to_world(x.point(Vec3{-4.0f, 16.0f, 22.0f}) * kScale);
    radius_ = 40.0f * kScale;
}

Vec3 HeldScythe::to_world(Vec3 local) const {
    return feet_ + Frame(yaw_).to_world(local * kScale);
}

bool HeldScythe::trace(const Ray& ray, float max_t, Hit& hit) const {
    if (parts_.empty()) return false;
    const Vec3 oc = ray.origin - centre_;
    const float b = dot(oc, ray.dir), c = dot(oc, oc) - radius_ * radius_;
    const float disc = b * b - c;
    if (disc < 0.0f) return false;
    const float sq = std::sqrt(disc);
    if (-b + sq < 0.0f || -b - sq > max_t) return false;

    const float inv = 1.0f / kScale;
    float best = max_t * inv;
    bool found = false, crossed = false;
    MicroModel::TraceHit th, best_hit;
    Vec3 best_normal;
    for (const Placed& p : parts_) {
        const Vec3 rel = (ray.origin - p.o) * inv;
        const Vec3 mo{dot(rel, p.ax), dot(rel, p.ay), dot(rel, p.az)};
        const Vec3 md{dot(ray.dir, p.ax), dot(ray.dir, p.ay), dot(ray.dir, p.az)};
        if (p.model->trace(mo, md, best, th, ray.pass) && th.t < best) {
            best = th.t;
            best_hit = th;
            best_normal = p.ax * th.normal.x + p.ay * th.normal.y + p.az * th.normal.z;
            found = true;
        }
        crossed = crossed || th.crossed_glass;
    }
    hit.crossed_glass = crossed;
    if (!found) return false;
    hit.hit = true;
    hit.t = best * kScale;
    hit.material = best_hit.material;
    hit.normal = best_normal;
    hit.x = best_hit.mx;
    hit.y = best_hit.my;
    hit.z = best_hit.mz;
    return true;
}
