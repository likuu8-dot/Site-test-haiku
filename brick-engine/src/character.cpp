#include "character.h"

#include <algorithm>
#include <cmath>

#include "object.h"
#include "shapes.h"

using namespace shapes;

namespace {

constexpr float kPi = 3.14159265f;
// Model units are 3.125 cm (32 per metre), a quarter of a world brick.
constexpr float kScale = 0.25f;
constexpr float kBaseY = 1.0f; // world height of the ground

// Body measures, model units.
constexpr float kThigh = 13.4f, kShin = 13.4f, kAnkle = 2.6f;
constexpr float kHipY = kThigh + kShin + kAnkle; // 29.4 = 0.92 m
constexpr float kHipX = 3.0f;
constexpr float kShoulderX = 6.4f, kShoulderY = 17.6f; // above the hip joints: 1.47 m
constexpr float kNeckY = 21.5f;
constexpr float kUpperArm = 10.6f;
constexpr float kRadius = 2.0f; // bricks: how close the body may come to a wall (25 cm)

float lerp(float a, float b, float t) { return a + (b - a) * t; }
float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }
float sq(float v) { return v * v; }

bool in_ellipsoid(Vec3 p, Vec3 c, Vec3 r) {
    return sq((p.x - c.x) / r.x) + sq((p.y - c.y) / r.y) + sq((p.z - c.z) / r.z) <= 1.0f;
}

// ---- Torso -------------------------------------------------------------------------------------

// Cross-section of the trunk at height y (above the hip joints): half width, half depth and
// how far the middle is moved forward.
struct Section {
    float hw, hd, zc;
};
Section section(float y) {
    static const float table[][4] = {
        {-3.5f, 5.0f, 3.3f, -0.3f},  // crotch
        {0.0f, 5.7f, 3.75f, -0.35f}, // hips and seat
        {3.0f, 5.35f, 3.5f, -0.1f},
        {5.0f, 5.0f, 3.3f, 0.05f},   // waist, belt
        {9.0f, 5.1f, 3.45f, 0.2f},
        {13.0f, 5.4f, 3.8f, 0.35f},  // chest
        {16.5f, 5.8f, 3.5f, 0.0f},   // shoulders
        {17.8f, 5.6f, 3.1f, -0.15f},
        {19.0f, 3.7f, 2.5f, -0.3f},  // slope of the shoulders
        {19.6f, 2.4f, 2.2f, -0.35f}, // base of the neck
    };
    constexpr int n = sizeof(table) / sizeof(table[0]);
    if (y <= table[0][0]) return {table[0][1], table[0][2], table[0][3]};
    for (int i = 1; i < n; ++i)
        if (y <= table[i][0]) {
            const float t = (y - table[i - 1][0]) / (table[i][0] - table[i - 1][0]);
            return {lerp(table[i - 1][1], table[i][1], t), lerp(table[i - 1][2], table[i][2], t),
                    lerp(table[i - 1][3], table[i][3], t)};
        }
    return {table[n - 1][1], table[n - 1][2], table[n - 1][3]};
}

// <= 1 inside the trunk grown by `grow`.
float trunk(Vec3 p, float grow) {
    const Section s = section(p.y);
    const float u = std::fabs(p.x) / (s.hw + grow), v = std::fabs(p.z - s.zc) / (s.hd + grow);
    return std::pow(u, 2.4f) + std::pow(v, 2.4f);
}

MicroModel make_torso() {
    MicroModel m({-7.5f, -4.0f, -5.5f}, {7.5f, 22.6f, 5.5f});
    m.paint({-7.0f, -3.5f, -5.0f}, {7.0f, 19.6f, 5.0f}, [](Vec3 p) -> uint8_t {
        const Section s = section(p.y);
        const bool front = p.z > s.zc;
        const float ax = std::fabs(p.x);
        // Where things stand proud of the cloth: belt, its loops, shirt pockets and their flaps.
        float grow = 0.0f;
        const bool belt = p.y >= 4.4f && p.y < 5.7f;
        const bool loop = p.y >= 4.1f && p.y < 6.0f && (std::fabs(ax - 2.6f) < 0.3f || std::fabs(ax - 5.0f) < 0.3f) && front;
        const bool pocket = p.y > 6.0f && front && ax > 1.3f && ax < 4.3f && p.y >= 12.0f && p.y <= 15.4f;
        const bool flap = pocket && p.y >= 14.4f;
        const bool placket = p.y > 5.7f && front && ax < 0.6f;
        if (belt) grow = 0.15f;
        if (loop) grow = 0.28f;
        if (p.y >= 5.7f && p.y < 7.0f) grow = 0.2f; // the shirt blouses over the belt
        if (pocket) grow = 0.12f;
        if (flap) grow = 0.22f;
        if (placket) grow = std::max(grow, 0.1f);
        if (trunk(p, grow) > 1.0f) return kSkip;

        if (loop) return Denim;
        if (belt) return Leather;
        if (p.y < 4.4f) {
            // Jeans: the fly with its stitching, front pocket openings, rivets, back pockets,
            // side seams.
            if (front) {
                if (std::fabs(ax - 2.45f) < 0.25f && std::fabs(p.y - 4.15f) < 0.25f) return Metal; // rivets
                if (ax < 0.08f && p.y > -3.0f) return Stitch;
                if (p.x > 0.55f && p.x < 0.72f && p.y > -1.6f) return Stitch;
                if (p.x > 0.0f && p.x < 0.72f && std::fabs(p.y + 1.7f) < 0.09f) return Stitch;
                const float edge = (ax - 2.4f) / 2.5f - (4.4f - p.y) / 2.8f;
                if (ax > 2.4f && p.y > 1.6f && std::fabs(edge) < 0.04f) return Stitch;
            } else {
                const bool in_x = ax > 1.2f && ax < 4.4f, in_y = p.y > -1.6f && p.y < 2.6f;
                if (in_x && in_y && (std::fabs(ax - 1.3f) < 0.09f || std::fabs(ax - 4.3f) < 0.09f ||
                                     std::fabs(p.y - 2.5f) < 0.09f || std::fabs(p.y + 1.5f) < 0.09f))
                    return Stitch;
                if (ax < 0.08f) return Stitch;
            }
            if (std::fabs(p.z - s.zc) < 0.1f) return Stitch; // side seams
            return Denim;
        }
        // Shirt.
        if (placket && std::fabs(ax - 0.55f) < 0.06f) return Stitch;
        if (pocket) {
            if (flap && std::fabs(p.y - 14.4f) < 0.08f) return Stitch;
            if (std::fabs(ax - 1.35f) < 0.08f || std::fabs(ax - 4.25f) < 0.08f || std::fabs(p.y - 12.05f) < 0.08f)
                return Stitch;
        }
        return Shirt;
    });
    // Belt buckle.
    {
        const Section s = section(5.0f);
        const float zf = s.zc + s.hd;
        m.paint({-1.1f, 4.2f, zf - 0.4f}, {1.1f, 5.9f, zf + 0.6f}, [=](Vec3 p) -> uint8_t {
            if (p.z > zf + 0.45f) return kSkip;
            const bool frame = std::fabs(p.x) > 0.75f || p.y < 4.5f || p.y > 5.55f;
            if (frame) return Metal;
            if (std::fabs(p.y - 5.05f) < 0.1f && p.x > -0.75f && p.x < 0.3f) return Metal; // the prong
            return p.z < zf + 0.2f ? uint8_t(Leather) : kSkip;
        });
    }
    // Shirt buttons down the front and on the pocket flaps.
    for (int k = 0; k < 5; ++k) {
        const float y = 7.4f + 2.4f * float(k);
        const Section s = section(y);
        sphere(m, {0.0f, y, s.zc + s.hd + 0.12f}, 0.28f, Ceramic);
    }
    for (const float x : {-2.8f, 2.8f}) {
        const Section s = section(14.7f);
        const float z = s.zc + s.hd * std::pow(1.0f - std::pow(2.8f / (s.hw + 0.22f), 2.4f), 1.0f / 2.4f);
        sphere(m, {x, 14.7f, z + 0.25f}, 0.24f, Ceramic);
    }
    // Neck, with the Adam's apple, and the collar round it, open at the front.
    m.paint({-2.2f, 17.5f, -2.7f}, {2.2f, 22.6f, 2.0f}, [](Vec3 p) -> uint8_t {
        const float r = std::sqrt(sq(p.x) + sq((p.z + 0.4f) * 1.05f));
        return r <= 1.85f ? uint8_t(Skin) : kSkip;
    });
    sphere(m, {0.0f, 20.0f, 1.25f}, 0.4f, Skin);
    m.paint({-3.2f, 18.0f, -3.4f}, {3.2f, 20.8f, 3.0f}, [](Vec3 p) -> uint8_t {
        const float r = std::sqrt(sq(p.x) + sq(p.z + 0.35f));
        const float top = 20.3f - (p.z > 0.0f ? p.z * 0.45f : 0.0f); // lower towards the front
        if (p.y > top || r < 1.95f || r > 2.6f) return kSkip;
        if (p.z > 0.9f && std::fabs(p.x) < 0.25f + (p.y - 18.0f) * 0.35f) return kSkip; // open neck
        return Shirt;
    });
    // Collar points lying on the chest.
    for (const float side : {-1.0f, 1.0f})
        m.paint({-2.4f, 16.6f, 0.5f}, {2.4f, 19.0f, 3.4f}, [=](Vec3 p) -> uint8_t {
            if (p.x * side < 0.15f) return kSkip;
            const float x = p.x * side;
            const Section s = section(p.y);
            const float zs = s.zc + s.hd * 0.86f + 0.2f;
            if (std::fabs(p.z - zs - 0.25f * (p.y - 16.6f)) > 0.18f) return kSkip;
            // A triangle: from the neck down to a point.
            const float t = (p.y - 16.7f) / 2.2f;
            return x < 0.4f + 1.9f * t && x > 0.4f + 1.9f * t - 1.5f * (1.0f - t * 0.3f) ? uint8_t(Shirt) : kSkip;
        });
    m.bake();
    return m;
}

// ---- Head --------------------------------------------------------------------------------------

const Vec3 kCranium{0.0f, 3.7f, -0.2f}, kCraniumR{2.45f, 2.95f, 3.05f};
const Vec3 kJaw{0.0f, 1.4f, 0.5f}, kJawR{2.05f, 2.35f, 2.35f};

bool in_face(Vec3 p, float grow) {
    const Vec3 g{grow, grow, grow};
    return in_ellipsoid(p, kCranium, kCraniumR + g) || in_ellipsoid(p, kJaw, kJawR + g) ||
           in_ellipsoid(p, {0.0f, 0.05f, 1.55f}, Vec3{0.95f, 0.8f, 0.95f} + g);
}

// Underside of the cap: a little higher at the back.
float cap_edge(Vec3 p) { return 4.75f + 0.1f * p.z; }

MicroModel make_head() {
    MicroModel m({-3.4f, -2.0f, -3.8f}, {3.4f, 7.6f, 5.8f});
    // Skin, the beard, the hair and the cap, by layers round the head.
    m.paint({-3.0f, -1.4f, -3.6f}, {3.0f, 7.4f, 3.4f}, [](Vec3 p) -> uint8_t {
        const float ax = std::fabs(p.x);
        // Cap: a shell of six panels over the crown.
        if (p.y > cap_edge(p) && in_face(p, 0.45f)) {
            if (in_face(p, 0.2f)) return Empty;
            const float a = std::atan2(p.x, p.z + 0.2f);
            const float k = std::fabs(std::remainder(a, kPi / 3.0f));
            if (k * std::sqrt(sq(p.x) + sq(p.z)) < 0.06f && p.y > cap_edge(p) + 0.3f) return Stitch;
            if (std::fabs(p.y - cap_edge(p) - 0.3f) < 0.06f) return Stitch; // seam above the band
            return Canvas;
        }
        // Hair: short at the sides and the back, under the cap.
        const bool forehead = p.z > 1.4f && p.y < 5.4f;
        if (!forehead && in_face(p, 0.2f) && !in_face(p, 0.0f) && (p.y > 3.3f || (p.z < -0.6f && p.y > 1.6f)))
            return ax > 2.2f && p.z > 0.6f && p.y < 3.4f ? kSkip : uint8_t(Hair);
        // Short beard and moustache over the jaw.
        const bool mouth = ax < 0.95f && std::fabs(p.y - 1.55f) < 0.42f && p.z > 1.9f;
        const bool moustache = ax < 1.0f && p.y > 1.85f && p.y < 2.3f && p.z > 1.9f;
        if (in_face(p, 0.17f) && !in_face(p, 0.0f) && !mouth) {
            const bool jaw = p.y < 2.2f && p.z > -0.7f && p.y > -1.3f;
            const bool sideburn = ax > 1.9f && p.y < 3.6f && p.z > -0.6f && p.z < 0.9f;
            if (moustache || (jaw && (ax > 1.05f || p.y < 1.1f)) || sideburn) return Hair;
        }
        return in_face(p, 0.0f) ? uint8_t(Skin) : kSkip;
    });
    // Nose: the bridge, the tip and the wings, with nostrils.
    capsule(m, {0.0f, 4.0f, 2.55f}, {0.0f, 2.75f, 3.3f}, 0.4f, Skin);
    m.paint({-0.9f, 2.0f, 2.4f}, {0.9f, 3.2f, 3.7f}, [](Vec3 p) -> uint8_t {
        if (in_ellipsoid(p, {0.28f, 2.32f, 3.15f}, {0.15f, 0.12f, 0.2f}) ||
            in_ellipsoid(p, {-0.28f, 2.32f, 3.15f}, {0.15f, 0.12f, 0.2f}))
            return Empty;
        return in_ellipsoid(p, {0.0f, 2.6f, 3.05f}, {0.72f, 0.45f, 0.5f}) ? uint8_t(Skin) : kSkip;
    });
    // Lips and the line between them.
    m.paint({-1.0f, 1.1f, 2.0f}, {1.0f, 2.1f, 3.1f}, [](Vec3 p) -> uint8_t {
        if (!in_ellipsoid(p, {0.0f, 1.58f, 2.35f}, {0.82f, 0.34f, 0.5f})) return kSkip;
        if (std::fabs(p.y - 1.6f) < 0.07f) return Hair;
        return Lips;
    });
    // Eyes: sockets, eyeballs with iris and pupil, upper lids, eyebrows.
    for (const float s : {-1.0f, 1.0f}) {
        const Vec3 e{s * 0.98f, 3.85f, 2.0f};
        m.paint({e.x - 0.8f, e.y - 0.55f, e.z - 0.6f}, {e.x + 0.8f, e.y + 0.55f, e.z + 0.9f}, [=](Vec3 p) -> uint8_t {
            const Vec3 d = p - e;
            const float r = length(d);
            if (r <= 0.48f) {
                const float off = std::sqrt(sq(d.x) + sq(d.y));
                if (d.z > 0.0f && off < 0.12f) return BlackTrim;
                if (d.z > 0.0f && off < 0.25f) return Iris;
                return EyeWhite;
            }
            return in_ellipsoid(p, e + Vec3{0.0f, 0.0f, 0.25f}, {0.72f, 0.42f, 0.55f}) ? uint8_t(Empty) : kSkip;
        });
        m.paint({e.x - 0.8f, e.y, e.z - 0.3f}, {e.x + 0.8f, e.y + 0.5f, e.z + 0.8f}, [=](Vec3 p) -> uint8_t {
            const Vec3 d = p - e;
            return length(d) <= 0.6f && length(d) > 0.46f && d.y > 0.1f ? uint8_t(Skin) : kSkip;
        });
        m.paint({s * 1.05f - 0.75f, 4.3f, 1.8f}, {s * 1.05f + 0.75f, 4.85f, 2.9f}, [=](Vec3 p) -> uint8_t {
            const float x = (p.x - s * 1.05f) * s;  // + towards the temple
            const float yc = 4.55f + 0.08f * x - 0.06f * x * x;
            if (std::fabs(p.y - yc) > 0.17f || std::fabs(x) > 0.72f) return kSkip;
            return in_face(p, 0.12f) && !in_face(p, -0.05f) ? uint8_t(Hair) : kSkip;
        });
    }
    // Ears with their hollow.
    for (const float s : {-1.0f, 1.0f})
        m.paint({s * 2.45f - 0.5f, 2.3f, -0.8f}, {s * 2.45f + 0.5f, 4.5f, 0.6f}, [=](Vec3 p) -> uint8_t {
            if (in_ellipsoid(p, {s * 2.68f, 3.4f, -0.05f}, {0.22f, 0.65f, 0.38f})) return Empty;
            return in_ellipsoid(p, {s * 2.45f, 3.4f, -0.1f}, {0.36f, 0.95f, 0.6f}) ? uint8_t(Skin) : kSkip;
        });
    // Peak of the cap, slightly curved, and the button on top.
    m.paint({-2.7f, 4.4f, 1.4f}, {2.7f, 5.4f, 5.7f}, [](Vec3 p) -> uint8_t {
        if (p.z < 1.6f || sq(p.x / 2.6f) + sq((p.z - 1.6f) / 3.9f) > 1.0f) return kSkip;
        const float yb = cap_edge(Vec3{p.x, 0.0f, 2.0f}) + 0.05f - 0.07f * (p.z - 2.0f) - 0.07f * p.x * p.x;
        if (std::fabs(p.y - yb) > 0.13f) return kSkip;
        const float e = sq(p.x / 2.6f) + sq((p.z - 1.6f) / 3.9f);
        return e > 0.8f && e < 0.84f ? uint8_t(Stitch) : uint8_t(Canvas);
    });
    sphere(m, {0.0f, kCranium.y + kCraniumR.y + 0.42f, kCranium.z}, 0.3f, Canvas);
    m.bake();
    return m;
}

// ---- Limbs -------------------------------------------------------------------------------------

// A limb hanging along -y from y0 to y1 (y1 < y0), its radius going from r0 to r1.
float taper(float y, float y0, float r0, float y1, float r1) { return lerp(r0, r1, clamp01((y0 - y) / (y0 - y1))); }

MicroModel make_upper_arm() {
    MicroModel m({-2.4f, -11.8f, -2.4f}, {2.4f, 2.2f, 2.4f});
    m.paint(m.lo(), m.hi(), [](Vec3 p) -> uint8_t {
        if (in_ellipsoid(p, {0.1f, -1.3f, 0.0f}, {1.85f, 1.8f, 1.95f})) return Shirt; // shoulder
        const float r = std::sqrt(sq(p.x) + sq(p.z));
        if (p.y > 0.0f || p.y < -10.0f) {
            // the elbow, bare below the rolled sleeve
            return p.y < -10.0f && p.y > -11.4f && r <= 1.2f ? uint8_t(Skin) : kSkip;
        }
        if (p.y < -8.4f) {
            // the rolled-up sleeve
            if (r > 1.78f) return kSkip;
            return std::fabs(p.y + 9.2f) < 0.08f ? uint8_t(Stitch) : uint8_t(Shirt);
        }
        return r <= taper(p.y, 0.0f, 1.85f, -8.4f, 1.5f) ? uint8_t(Shirt) : kSkip;
    });
    m.bake();
    return m;
}

MicroModel make_forearm(bool watch) {
    MicroModel m({-2.0f, -15.2f, -1.9f}, {2.0f, 0.6f, 2.8f});
    // Forearm, a little flattened towards the wrist.
    m.paint({-1.4f, -9.0f, -1.4f}, {1.4f, 0.6f, 1.4f}, [](Vec3 p) -> uint8_t {
        const float t = clamp01(-p.y / 8.6f);
        const float rx = lerp(1.35f, 0.78f, t), rz = lerp(1.35f, 1.02f, t);
        return sq(p.x / rx) + sq(p.z / rz) <= 1.0f ? uint8_t(Skin) : kSkip;
    });
    // Hand: palm, thumb, four fingers curled a little towards the body (-x), knuckles.
    rounded_box(m, {-0.5f, -11.9f, -1.15f}, {0.42f, -8.6f, 1.4f}, 0.4f, Skin);
    capsule(m, {-0.3f, -9.2f, 1.1f}, {-0.55f, -10.5f, 1.95f}, 0.36f, Skin);
    capsule(m, {-0.55f, -10.5f, 1.95f}, {-0.75f, -11.4f, 2.0f}, 0.3f, Skin);
    const float fz[4] = {1.05f, 0.38f, -0.3f, -0.92f}, fl[4] = {2.3f, 2.6f, 2.45f, 1.95f};
    for (int i = 0; i < 4; ++i) {
        const Vec3 a{0.0f, -11.6f, fz[i]};
        const Vec3 b = a + Vec3{-0.2f, -0.55f * fl[i], 0.0f};
        const Vec3 c = a + Vec3{-0.6f, -fl[i], 0.0f};
        capsule(m, a, b, 0.29f, Skin);
        capsule(m, b, c, 0.26f, Skin);
        sphere(m, a + Vec3{0.15f, 0.0f, 0.0f}, 0.31f, Skin);
    }
    if (watch) {
        // Leather strap round the wrist, the case and a dark dial on the outer side.
        m.paint({-1.2f, -8.3f, -1.4f}, {1.2f, -7.5f, 1.4f}, [](Vec3 p) -> uint8_t {
            const float t = clamp01(-p.y / 8.6f);
            const float rx = lerp(1.25f, 0.72f, t) + 0.14f, rz = lerp(1.25f, 0.98f, t) + 0.14f;
            return sq(p.x / rx) + sq(p.z / rz) <= 1.0f ? uint8_t(Leather) : kSkip;
        });
        m.paint({0.6f, -8.6f, -0.6f}, {1.35f, -7.2f, 0.6f}, [](Vec3 p) -> uint8_t {
            const float r = std::sqrt(sq(p.y + 7.9f) + sq(p.z));
            if (r > 0.58f || p.x > 1.25f) return kSkip;
            if (r > 0.44f || p.x < 1.05f) return Metal;
            if (std::fabs(p.z) < 0.05f && p.y > -7.9f) return Metal; // hands of the watch
            if (std::fabs(p.y + 7.9f) < 0.05f && p.z > 0.0f) return Metal;
            return BlackTrim;
        });
    }
    m.bake();
    return m;
}

MicroModel make_thigh() {
    MicroModel m({-3.2f, -14.4f, -3.2f}, {3.2f, 1.6f, 3.2f});
    m.paint(m.lo(), m.hi(), [](Vec3 p) -> uint8_t {
        if (p.y > 1.2f) return kSkip;
        const float r = taper(p.y, 0.5f, 2.75f, -13.4f, 1.95f);
        const float x = p.x - 0.15f * clamp01(-p.y / 13.4f); // the knee sits a little inside the hip
        const float d = std::sqrt(sq(x) + sq(p.z * 1.05f));
        if (p.y < -13.4f) return length(p - Vec3{0.0f, -13.4f, 0.1f}) <= 1.95f ? uint8_t(Denim) : kSkip;
        if (d > r) return kSkip;
        if (std::fabs(p.z) < 0.1f && std::fabs(x) > r * 0.9f) return Stitch; // inseam and outseam
        return Denim;
    });
    m.bake();
    return m;
}

MicroModel make_shin() {
    MicroModel m({-2.4f, -13.8f, -2.4f}, {2.4f, 2.0f, 2.4f});
    m.paint(m.lo(), m.hi(), [](Vec3 p) -> uint8_t {
        const float d = std::sqrt(sq(p.x) + sq(p.z));
        if (p.y > 0.0f) return length(p - Vec3{0.0f, 0.0f, 0.1f}) <= 1.95f ? uint8_t(Denim) : kSkip;
        if (p.y > -9.4f) {
            if (d > taper(p.y, 0.0f, 1.95f, -9.4f, 1.7f)) return kSkip;
            return std::fabs(p.z) < 0.1f && std::fabs(p.x) > 1.5f ? uint8_t(Stitch) : uint8_t(Denim);
        }
        if (p.y > -10.8f) { // the hem stacked on the boot
            if (d > 1.92f) return kSkip;
            return std::fabs(p.y + 10.6f) < 0.08f ? uint8_t(Stitch) : uint8_t(Denim);
        }
        // Boot shaft with a pull loop at the back.
        if (d <= 1.72f) return std::fabs(p.y + 12.0f) < 0.07f ? uint8_t(Stitch) : uint8_t(Leather);
        return kSkip;
    });
    m.bake();
    return m;
}

MicroModel make_boot() {
    MicroModel m({-2.1f, -2.8f, -2.7f}, {2.1f, 1.0f, 7.2f});
    m.paint(m.lo(), m.hi(), [](Vec3 p) -> uint8_t {
        // Ankle part of the shaft.
        const float d = std::sqrt(sq(p.x) + sq(p.z));
        if (p.y > -1.2f && p.y <= 0.8f && d <= 1.72f) return Leather;
        // Outline of the foot, seen from above: heel at z -2.3, toe at 6.6, widest at the ball.
        const float z0 = -2.3f, z1 = 6.6f;
        if (p.z < z0 - 0.15f || p.z > z1 + 0.15f) return kSkip;
        const float t = (p.z - z0) / (z1 - z0);
        float hw = t < 0.65f ? lerp(1.4f, 1.78f, t / 0.65f) : 1.78f * std::sqrt(std::max(0.0f, 1.0f - sq((t - 0.65f) / 0.37f)));
        const float xc = 0.25f * t; // the toes point a little outwards
        // Sole and heel: rubber, a little wider, with a tread.
        if (p.y < -2.0f) {
            if (std::fabs(p.x - xc) > hw + 0.15f) return kSkip;
            if (p.y < -2.45f && t > 0.25f && t < 0.33f) return kSkip;        // gap in front of the heel
            if (p.y < -2.48f && std::fmod(p.z + 10.0f, 0.75f) < 0.22f) return kSkip; // tread
            return Tire;
        }
        if (std::fabs(p.x - xc) > hw) return kSkip;
        // Upper: rises from the toe to the ankle, rounded across.
        const float top = t < 0.3f ? 0.6f : lerp(0.6f, -1.15f, clamp01((t - 0.3f) / 0.55f));
        const float u = (p.x - xc) / hw;
        const float yt = top - 0.5f * u * u * (top + 2.0f);
        if (p.y > yt) return kSkip;
        if (p.y < -1.9f) return Stitch;                                    // welt
        if (std::fabs(t - 0.74f) < 0.012f) return Stitch;                  // toe cap seam
        // Laces on top of the instep, crossing between eyelets.
        if (t > 0.27f && t < 0.62f && p.y > yt - 0.25f) {
            const float ax = std::fabs(p.x - xc);
            if (std::fabs(ax - 0.55f) < 0.12f && std::fmod(p.z + 10.0f, 0.7f) < 0.2f) return Metal;
            if (ax < 0.5f && std::fabs(std::fmod(p.z + ax * 0.9f + 10.0f, 0.7f) - 0.35f) < 0.1f) return Stitch;
            if (ax < 0.5f) return BlackTrim; // the tongue in the gap
        }
        return Leather;
    });
    m.bake();
    return m;
}

// ---- Posing ------------------------------------------------------------------------------------

// Rigid placement: part space to character space.
struct Xf {
    Vec3 ax{1.0f, 0.0f, 0.0f}, ay{0.0f, 1.0f, 0.0f}, az{0.0f, 0.0f, 1.0f}, o{};
    Vec3 dir(Vec3 v) const { return ax * v.x + ay * v.y + az * v.z; }
    Vec3 point(Vec3 v) const { return o + dir(v); }
    Xf operator*(const Xf& b) const {
        Xf r;
        r.ax = dir(b.ax);
        r.ay = dir(b.ay);
        r.az = dir(b.az);
        r.o = point(b.o);
        return r;
    }
};
Xf move(Vec3 t) {
    Xf x;
    x.o = t;
    return x;
}
// Turns about the x axis so that something hanging down swings forward by a.
Xf swing(float a) {
    Xf x;
    x.ay = {0.0f, std::cos(a), -std::sin(a)};
    x.az = {0.0f, std::sin(a), std::cos(a)};
    return x;
}
// Turns about the z axis so that something hanging down moves out to +x by b.
Xf splay(float b) {
    Xf x;
    x.ax = {std::cos(b), std::sin(b), 0.0f};
    x.ay = {-std::sin(b), std::cos(b), 0.0f};
    return x;
}
Xf mirror() {
    Xf x;
    x.ax = {-1.0f, 0.0f, 0.0f};
    return x;
}

bool is_solid(uint8_t m) {
    return m != Empty && m != FlowerPink && m != FlowerYellow && m != FlowerWhite && m != TallGrass && m != Corn &&
           m != Wheat;
}

} // namespace

CharacterModel make_character_model() {
    CharacterModel c;
    c.torso = make_torso();
    c.head = make_head();
    c.upper_arm = make_upper_arm();
    c.forearm_watch = make_forearm(true);
    c.forearm = make_forearm(false);
    c.thigh = make_thigh();
    c.shin = make_shin();
    c.boot = make_boot();
    return c;
}

void CharacterObject::set(const Walker& w) {
    w_ = w;
    parts_.clear();
    if (!w.visible) return;

    // Gait: how far into a walk (0 standing .. 1 walking at 1.4 m/s) and into a run.
    const float v = std::fabs(w.speed);
    const float walk = clamp01(v / 11.2f), run = clamp01((v - 11.2f) / 15.0f);
    const float ph[2] = {w.phase, w.phase + kPi}; // left, right
    float thigh[2], knee[2], shoulder[2], elbow[2];
    for (int s = 0; s < 2; ++s) {
        thigh[s] = walk * (0.42f + 0.2f * run) * std::sin(ph[s]);
        // The knee bends most early in the swing, when the leg comes forward.
        knee[s] = walk * (0.08f + 0.25f * run + (0.85f + 0.6f * run) * sq(std::max(0.0f, std::cos(ph[s] + 0.5f))));
        shoulder[s] = -walk * (0.32f + 0.35f * run) * std::sin(ph[s]);
        elbow[s] = 0.12f + walk * (0.12f + 1.1f * run) + 0.25f * std::max(0.0f, shoulder[s]);
    }
    // The hips drop to keep the lower foot on the ground.
    float reach = 0.0f;
    for (int s = 0; s < 2; ++s) reach = std::max(reach, kThigh * std::cos(thigh[s]) + kShin * std::cos(thigh[s] - knee[s]));
    const float lean = 0.03f + 0.12f * run;
    const float sway = walk * 0.04f * std::sin(w.phase);

    const Xf hips = move({0.0f, kAnkle + reach, 0.0f});
    const Xf chest = hips * splay(sway * 0.5f) * swing(-lean);
    parts_.push_back({&model_.torso, chest.o, chest.ax, chest.ay, chest.az});
    const Xf head = chest * move({0.0f, kNeckY, 0.0f}) * swing(lean * 0.8f);
    parts_.push_back({&model_.head, head.o, head.ax, head.ay, head.az});
    for (int s = 0; s < 2; ++s) {
        const Xf side = s == 0 ? Xf{} : mirror();
        const Xf leg = hips * side * move({kHipX, 0.0f, 0.0f}) * swing(thigh[s]);
        const Xf shin = leg * move({0.0f, -kThigh, 0.0f}) * swing(-knee[s]);
        const Xf foot = shin * move({0.0f, -kShin, 0.0f}) * swing(knee[s] - thigh[s]);
        const Xf arm = chest * side * move({kShoulderX, kShoulderY, 0.0f}) * swing(shoulder[s]) * splay(0.07f);
        const Xf fore = arm * move({0.0f, -kUpperArm, 0.0f}) * swing(elbow[s]);
        const MicroModel* forearm = s == 0 ? &model_.forearm_watch : &model_.forearm;
        for (const auto& [model, x] : {std::pair{&model_.thigh, leg}, std::pair{&model_.shin, shin},
                                       std::pair{&model_.boot, foot}, std::pair{&model_.upper_arm, arm},
                                       std::pair{forearm, fore}})
            parts_.push_back({model, x.o, x.ax, x.ay, x.az});
    }
}

bool CharacterObject::trace(const Ray& ray, float max_t, Hit& hit) const {
    if (parts_.empty()) return false;
    const Frame f(w_.yaw);
    const Vec3 origin{w_.x, kBaseY, w_.z};
    const Vec3 centre = origin + Vec3{0.0f, 30.0f * kScale, 0.0f};
    const float radius = 34.0f * kScale;
    const Vec3 oc = ray.origin - centre;
    const float b = dot(oc, ray.dir), cc = dot(oc, oc) - radius * radius;
    const float disc = b * b - cc;
    if (disc < 0.0f) return false;
    const float sq_disc = std::sqrt(disc);
    if (-b + sq_disc < 0.0f || -b - sq_disc > max_t) return false;

    const float inv = 1.0f / kScale;
    const Vec3 lo = f.to_local(ray.origin - origin) * inv;
    const Vec3 ld = f.to_local(ray.dir);
    float best = max_t * inv;
    bool found = false, crossed = false;
    MicroModel::TraceHit th, best_hit;
    Vec3 best_normal;
    for (const Placed& p : parts_) {
        const Vec3 rel = lo - p.o;
        const Vec3 mo{dot(rel, p.ax), dot(rel, p.ay), dot(rel, p.az)};
        const Vec3 md{dot(ld, p.ax), dot(ld, p.ay), dot(ld, p.az)};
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
    hit.normal = f.to_world(best_normal);
    hit.x = best_hit.mx;
    hit.y = best_hit.my;
    hit.z = best_hit.mz;
    return true;
}

bool walker_blocked(const World& world, const std::vector<Obstacle>& obstacles, float x, float z) {
    if (x < 4.0f || z < 4.0f || x > float(world.nx()) - 4.0f || z > float(world.nz()) - 4.0f) return true;
    if (world.get(int(std::floor(x)), 0, int(std::floor(z))) == Water) return true; // not into the pond
    for (const Obstacle& o : obstacles)
        if (sq(x - o.x) + sq(z - o.z) < sq(o.r + kRadius)) return true;
    for (int i = 0; i <= 8; ++i) {
        const float a = float(i) * kPi / 4.0f, r = i == 8 ? 0.0f : kRadius;
        const int px = int(std::floor(x + r * std::cos(a))), pz = int(std::floor(z + r * std::sin(a)));
        for (int y = 1; y <= 14; y += 2)
            if (is_solid(world.get(px, y, pz))) return true;
    }
    return false;
}

bool step_walker(Walker& w, const World& world, const std::vector<Obstacle>& obstacles, const WalkControls& c,
                 float dt) {
    bool changed = false;
    if (c.turn != 0.0f) {
        w.yaw -= c.turn * 2.6f * dt;
        changed = true;
    }
    // 1.4 m/s walking, 3.3 m/s running, 0.7 m/s backwards.
    const float target = c.forward > 0.0f ? c.forward * (c.run ? 26.0f : 11.2f) : c.forward * 5.6f;
    const float accel = 45.0f * dt;
    const float speed = w.speed + std::clamp(target - w.speed, -accel, accel);
    if (speed == 0.0f && w.speed == 0.0f) return changed;
    w.speed = speed;
    const float dx = std::sin(w.yaw) * speed * dt, dz = std::cos(w.yaw) * speed * dt;
    // Slide along walls: try the whole step, then each direction alone.
    if (!walker_blocked(world, obstacles, w.x + dx, w.z + dz)) {
        w.x += dx;
        w.z += dz;
    } else if (std::fabs(dx) > 0.3f * std::fabs(speed * dt) && !walker_blocked(world, obstacles, w.x + dx, w.z)) {
        w.x += dx;
        w.speed *= 0.97f;
    } else if (std::fabs(dz) > 0.3f * std::fabs(speed * dt) && !walker_blocked(world, obstacles, w.x, w.z + dz)) {
        w.z += dz;
        w.speed *= 0.97f;
    } else {
        w.speed = 0.0f;
    }
    // About 0.9 strides a second when walking, 2 when running.
    w.phase = std::remainder(w.phase + w.speed * dt * 0.5f, 2.0f * kPi);
    return true;
}
