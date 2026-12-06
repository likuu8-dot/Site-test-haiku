#include "crops.h"

#include <algorithm>
#include <cmath>

#include "shapes.h"

using namespace shapes;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kScale = 0.25f; // world bricks per model unit (3.125 cm)

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u + 12345u) {}
    float next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(s & 0xffffffu) / 16777216.0f;
    }
    float range(float a, float b) { return a + (b - a) * next(); }
};

float clamp01(float v) { return std::min(1.0f, std::max(0.0f, v)); }
float lerp(float a, float b, float t) { return a + (b - a) * t; }
float sq(float v) { return v * v; }
float tri(float v) { return 1.0f - std::fabs(2.0f * (v - std::floor(v)) - 1.0f); } // 0 .. 1 .. 0
Vec3 vmin(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
Vec3 vmax(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
const Vec3 kUp{0.0f, 1.0f, 0.0f};

// Two unit vectors at right angles to d.
void basis(Vec3 d, Vec3& e1, Vec3& e2) {
    e1 = normalize(cross(d, std::fabs(d.y) < 0.9f ? kUp : Vec3{1.0f, 0.0f, 0.0f}));
    e2 = cross(d, e1);
}

// Turns v about the vertical axis.
Vec3 turn(Vec3 v, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {v.x * c + v.z * s, v.y, -v.x * s + v.z * c};
}

// ---- Shapes ------------------------------------------------------------------------------------

// A round rod from a to b, its radius going from ra to rb; `ridges` > 0 gives it that many
// shallow ridges along its length (pumpkin vines and stems).
void tube(MicroModel& m, Vec3 a, Vec3 b, float ra, float rb, uint8_t mat, int ridges = 0) {
    const float r = std::max(ra, rb) * 1.1f;
    const Vec3 ab = b - a;
    const float len2 = std::max(1e-6f, dot(ab, ab));
    Vec3 e1, e2;
    basis(normalize(ab), e1, e2);
    m.paint(vmin(a, b) - Vec3{r, r, r}, vmax(a, b) + Vec3{r, r, r}, [=](Vec3 p) -> uint8_t {
        const float t = clamp01(dot(p - a, ab) / len2);
        const Vec3 q = p - (a + ab * t);
        float rr = lerp(ra, rb, t);
        if (ridges > 0) {
            const float phi = std::atan2(dot(q, e2), dot(q, e1));
            rr *= 0.9f + 0.1f * std::fabs(std::cos(float(ridges) * phi * 0.5f));
        }
        return dot(q, q) <= rr * rr ? mat : kSkip;
    });
}

// Rods along a polyline, the radius going from r0 at the first point to r1 at the last.
void strand(MicroModel& m, const std::vector<Vec3>& pts, float r0, float r1, uint8_t mat, int ridges = 0) {
    const float n = float(pts.size() - 1);
    for (size_t i = 0; i + 1 < pts.size(); ++i)
        tube(m, pts[i], pts[i + 1], lerp(r0, r1, float(i) / n), lerp(r0, r1, float(i + 1) / n), mat, ridges);
}

std::vector<Vec3> bezier(Vec3 a, Vec3 b, Vec3 c, int n) {
    std::vector<Vec3> out;
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / float(n);
        out.push_back(a * sq(1.0f - t) + b * (2.0f * t * (1.0f - t)) + c * (t * t));
    }
    return out;
}

enum class LeafKind { Palmate, Pointed, Leaflet };

// A leaf blade starting at o, its midrib along u, facing n. Palmate: a pumpkin leaf with five
// broad lobes, a heart-shaped base and a toothed edge, veins fanning out from the petiole and
// silvery blotches along them. Pointed: a cucumber leaf with sharper lobes. Leaflet: one of the
// three oval, toothed leaflets of a strawberry leaf, folded along its midrib.
void leaf(MicroModel& m, Vec3 o, Vec3 u, Vec3 n, float L, LeafKind kind, float cup, float droop, uint8_t blade,
          uint8_t vein) {
    u = normalize(u);
    n = normalize(n - u * dot(n, u));
    const Vec3 v = cross(n, u);
    Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const float su : {-0.7f * L, 1.1f * L})
        for (const float sv : {-0.95f * L, 0.95f * L})
            for (const float sw : {-0.45f * L, 0.45f * L}) {
                const Vec3 p = o + u * su + v * sv + n * sw;
                lo = vmin(lo, p);
                hi = vmax(hi, p);
            }
    const float th = 0.12f; // half thickness: just enough for a sheet with no holes at any angle
    m.paint(lo, hi, [=](Vec3 p) -> uint8_t {
        const Vec3 d = p - o;
        const float lu = dot(d, u), lv = dot(d, v), lw = dot(d, n);
        float w0 = cup * lv * lv / L - droop * lu * lu / L;
        if (kind == LeafKind::Leaflet) w0 += 0.25f * std::fabs(lv);
        if (kind == LeafKind::Palmate) w0 += 0.035f * L * std::sin(lu * 1.3f) * std::sin(lv * 1.1f);
        if (std::fabs(lw - w0) > th) return kSkip;

        if (kind == LeafKind::Leaflet) {
            if (lu < 0.0f) return kSkip;
            const float a = 0.5f * L, b = 0.37f * L;
            const float x = (lu - a) / a, y = lv / b;
            const float phi = std::atan2(y, x);
            const float teeth = lu > 0.3f * L ? 0.1f * tri(phi * 2.6f) : 0.0f;
            const float wedge = lu < 0.3f * L ? 0.75f + 0.25f * lu / (0.3f * L) : 1.0f; // narrow base
            if (x * x + sq(y / wedge) > sq(1.0f - teeth)) return kSkip;
            if (std::fabs(lv) < 0.07f) return vein;
            const float side = lu - 0.75f * std::fabs(lv);
            if (side - std::floor(side / (0.17f * L)) * 0.17f * L < 0.07f && lu < 0.92f * L) return vein;
            return blade;
        }

        const float r = std::sqrt(lu * lu + lv * lv);
        const float at = std::fabs(std::atan2(lv, lu)); // 0 along the midrib
        if (at > 2.5f) return kSkip;                     // the sinus at the base
        const bool palm = kind == LeafKind::Palmate;
        const float lobe[3] = {0.0f, 0.85f, 1.7f};
        const float len[3] = {1.0f, palm ? 0.88f : 0.85f, palm ? 0.64f : 0.62f};
        const float width = palm ? 0.55f : 0.5f;
        float R = (palm ? 0.62f : 0.7f) * L * std::cos(at * (palm ? 0.6f : 0.5f));
        for (int k = 0; k < 3; ++k) {
            const float dd = (at - lobe[k]) / width;
            if (std::fabs(dd) < 1.0f)
                R = std::max(R, len[k] * L * (palm ? std::sqrt(1.0f - dd * dd) : 1.0f - std::fabs(dd)));
        }
        R *= 1.0f - 0.06f * tri(at * R / (palm ? 0.8f : 0.6f)); // toothed edge
        if (r > R) return kSkip;
        for (int k = 0; k < 3; ++k) {
            const float off = std::fabs(at - lobe[k]) * r;
            if (off < 0.12f && r < len[k] * L * 0.94f) return vein;
            // silvery blotches between the main veins near the middle of pumpkin leaves
            if (palm && off < 0.7f && r > 1.0f && r < 0.45f * L && tri(r * 0.7f + off * 0.9f) > 0.9f) return vein;
        }
        return blade;
    });
}

// A coiled tendril: a short stalk from `from` towards `dir`, then a tightening spring.
void tendril(MicroModel& m, Vec3 from, Vec3 dir, float stalk, float coil_r, float turns) {
    dir = normalize(dir);
    const Vec3 start = from + dir * stalk;
    tube(m, from, start, 0.1f, 0.09f, PlantStem);
    Vec3 e1, e2;
    basis(dir, e1, e2);
    Vec3 prev = start;
    const int n = int(turns * 12.0f);
    for (int i = 1; i <= n; ++i) {
        const float t = float(i) / float(n);
        const float a = t * turns * 2.0f * kPi;
        const float rr = coil_r * (1.0f - 0.5f * t);
        const Vec3 c = start + dir * (t * turns * 0.32f) + (e1 * (std::cos(a) - 1.0f) + e2 * std::sin(a)) * rr;
        tube(m, prev, c, 0.09f, 0.09f, PlantStem);
        prev = c;
    }
}

// ---- Pumpkin -----------------------------------------------------------------------------------

// A pumpkin on the ground: an oblate, ribbed fruit with dimples at both ends, a woody
// five-sided stem that flares where it meets the fruit, and the short green stalk to the vine
// node at the model origin. The fruit lies to +x of the node.
MicroModel make_pumpkin(float R, float H, int ribs, Rng& rng) {
    const Vec3 c{R + 1.0f, H * 0.95f, 0.0f};
    MicroModel m({-1.5f, 0.0f, -R - 1.5f}, {2.0f * R + 2.5f, 2.0f * H + 3.5f, R + 1.5f});
    const float phase = rng.range(0.0f, 6.0f), lean = rng.range(-0.08f, 0.08f);
    m.paint(c - Vec3{R + 0.3f, H, R + 0.3f}, c + Vec3{R + 0.3f, H + 0.3f, R + 0.3f}, [=](Vec3 p) -> uint8_t {
        Vec3 d = p - c;
        d.x -= d.y * lean;
        const float rr = std::sqrt(d.x * d.x + d.z * d.z);
        const float phi = std::atan2(d.z, d.x) + phase;
        const float s = std::fabs(std::sin(float(ribs) * phi * 0.5f));
        const float Re = R * (0.9f + 0.1f * std::sqrt(s));
        const float He = H * (1.0f - 0.3f * std::exp(-sq(rr / (0.3f * R))));
        const float q = sq(rr / Re) + sq(d.y / He);
        if (q > 1.0f) return kSkip;
        if (d.y > 0.0f && rr < 0.35f * R && q > 0.9f && s < 0.2f) return PumpkinStem; // rib ends meet at the stem
        return PumpkinRind;
    });
    const Vec3 s0 = c + Vec3{0.0f, H * 0.7f - 0.4f, 0.0f};
    tube(m, s0, s0 + Vec3{0.0f, 0.8f, 0.0f}, 1.0f, 0.62f, PumpkinStem, 5);
    const float bend = rng.range(0.5f, 1.0f);
    strand(m, bezier(s0 + Vec3{0.0f, 0.7f, 0.0f}, s0 + Vec3{-0.2f, 2.0f, 0.1f}, s0 + Vec3{-bend, 2.4f, 0.3f}, 4),
           0.62f, 0.5f, PumpkinStem, 5);
    // The stalk down to the vine.
    strand(m, bezier(s0 + Vec3{-bend, 2.3f, 0.3f}, Vec3{0.6f, 3.0f, 0.2f}, Vec3{0.0f, 0.45f, 0.0f}, 6), 0.38f, 0.42f,
           PlantStem, 5);
    m.bake();
    return m;
}

// A vine node with a leaf: the hollow, ridged petiole stands up from the vine and holds the
// blade nearly level, 30-45 cm above the soil.
MicroModel make_pumpkin_leaf(Rng& rng) {
    const float h = rng.range(9.0f, 14.0f), L = rng.range(8.5f, 11.0f), a = rng.range(-0.4f, 0.4f);
    MicroModel m({-L - 1.0f, 0.0f, -L * 0.8f - 1.0f}, {L + 1.0f, h + L * 0.5f + 1.0f, L * 1.4f + 3.0f});
    const Vec3 top{0.0f, h, 1.2f};
    strand(m, bezier(Vec3{0.0f, 0.45f, 0.0f}, Vec3{0.0f, h * 0.6f, -0.6f}, top, 8), 0.36f, 0.28f, PlantStem, 5);
    const Vec3 u = normalize(Vec3{std::sin(a), -rng.range(0.15f, 0.45f), std::cos(a)});
    const Vec3 n = normalize(kUp + Vec3{rng.range(-0.2f, 0.2f), 0.0f, rng.range(-0.1f, 0.3f)});
    leaf(m, top, u, n, L, LeafKind::Palmate, 0.05f, 0.04f, PlantLeaf, LeafVein);
    m.bake();
    return m;
}

// A piece of vine 25 cm long lying on the soil along +z, with the swollen node at its end.
MicroModel make_vine(Rng& rng) {
    MicroModel m({-1.0f, 0.0f, -0.8f}, {1.0f, 1.6f, 8.8f});
    const float w = rng.range(-0.3f, 0.3f);
    strand(m, {{0.0f, 0.45f, 0.0f}, {w, 0.7f, 2.7f}, {-w, 0.6f, 5.3f}, {0.0f, 0.45f, 8.0f}}, 0.45f, 0.45f, PlantStem, 5);
    sphere(m, {0.0f, 0.5f, 8.0f}, 0.62f, PlantStem);
    m.bake();
    return m;
}

MicroModel make_tendril_piece(Rng& rng) {
    MicroModel m({-3.0f, 0.0f, -1.0f}, {3.0f, 4.0f, 5.0f});
    tendril(m, {0.0f, 0.5f, 0.0f}, Vec3{rng.range(-0.4f, 0.4f), 0.8f, 1.0f}, 1.6f, 0.35f, 3.5f);
    m.bake();
    return m;
}

// A big yellow pumpkin flower: a bell opening into five pointed lobes, on a tall stalk.
MicroModel make_pumpkin_flower(Rng& rng) {
    MicroModel m({-3.0f, 0.0f, -2.0f}, {3.0f, 9.5f, 5.0f});
    const Vec3 base{0.0f, rng.range(3.0f, 4.5f), 0.7f};
    strand(m, bezier(Vec3{0.0f, 0.45f, 0.0f}, Vec3{0.0f, base.y * 0.7f, 0.0f}, base, 5), 0.2f, 0.17f, PlantStem);
    const Vec3 a = normalize(Vec3{rng.range(-0.3f, 0.3f), 1.0f, 0.5f});
    const float len = 3.6f;
    Vec3 e1, e2;
    basis(a, e1, e2);
    m.paint(base - Vec3{2.6f, 0.5f, 2.6f}, base + Vec3{2.6f, 4.2f, 3.0f}, [=](Vec3 p) -> uint8_t {
        const Vec3 d = p - base;
        const float along = dot(d, a), t = along / len;
        if (t < 0.0f || t > 1.0f) return kSkip;
        const Vec3 q = d - a * along;
        const float rr = length(q);
        if (t < 0.45f && rr < 0.28f) return PumpkinRind; // stigma inside
        const float shell = 0.45f + 1.25f * std::pow(t, 1.6f);
        if (std::fabs(rr - shell) > 0.13f) return kSkip;
        const float phi = std::atan2(dot(q, e2), dot(q, e1));
        if (t > 0.72f + 0.28f * (1.0f - std::fabs(std::cos(2.5f * phi)))) return kSkip; // pointed lobes
        return t < 0.12f ? uint8_t(PlantStem) : uint8_t(FlowerYellow);
    });
    m.bake();
    return m;
}

// ---- Strawberry --------------------------------------------------------------------------------

// A berry hanging from its calyx at `top` towards `dir`: a rounded cone with seeds set in a
// staggered pattern over the surface, and the star of green sepals turned back over it.
void berry(MicroModel& m, Vec3 top, Vec3 dir, float len, float R, bool ripe) {
    dir = normalize(dir);
    Vec3 e1, e2;
    basis(dir, e1, e2);
    const Vec3 end = top + dir * len;
    m.paint(vmin(top, end) - Vec3{R, R, R}, vmax(top, end) + Vec3{R, R, R}, [=](Vec3 p) -> uint8_t {
        const Vec3 d = p - top;
        const float along = dot(d, dir), s = along / len;
        if (s < 0.0f || s > 1.0f) return kSkip;
        const Vec3 q = d - dir * along;
        const float rr = length(q);
        const float prof = s < 0.3f ? std::sqrt(std::sin(0.5f * kPi * s / 0.3f)) : std::pow(1.0f - (s - 0.3f) / 0.7f, 0.7f);
        const float radius = R * prof;
        if (rr > radius) return kSkip;
        if (rr > radius - 0.14f && s > 0.08f) {
            const float phi = std::atan2(dot(q, e2), dot(q, e1));
            const float u = s * len / 0.27f;
            const float v = phi * std::max(radius, 0.2f) / 0.27f + 0.5f * std::floor(u);
            if (u - std::floor(u) < 0.38f && v - std::floor(v) < 0.38f) return ripe ? uint8_t(Achene) : uint8_t(PlantStem);
        }
        return ripe ? uint8_t(Strawberry) : uint8_t(StrawberryPale);
    });
    // Calyx: ten sepals, flat, turned back towards the stalk.
    m.paint(top - Vec3{1.0f, 1.0f, 1.0f}, top + Vec3{1.0f, 1.0f, 1.0f}, [=](Vec3 p) -> uint8_t {
        const Vec3 d = p - top;
        const float h = -dot(d, dir);
        const Vec3 q = d + dir * h;
        const float rr = length(q);
        if (std::fabs(h - (0.12f * rr - 0.05f)) > 0.08f) return kSkip;
        const float phi = std::atan2(dot(q, e2), dot(q, e1));
        return rr < 0.25f + 0.55f * std::pow(std::fabs(std::cos(5.0f * phi)), 3.0f) ? uint8_t(StrawberryLeaf) : kSkip;
    });
}

// A five-petalled flower with a yellow centre, facing n.
void small_flower(MicroModel& m, Vec3 c, Vec3 n, float petal, uint8_t petal_mat, bool pointed) {
    n = normalize(n);
    Vec3 e1, e2;
    basis(n, e1, e2);
    const float R = petal * 2.2f;
    m.paint(c - Vec3{R, R, R}, c + Vec3{R, R, R}, [=](Vec3 p) -> uint8_t {
        const Vec3 d = p - c;
        const float h = dot(d, n);
        const Vec3 q = d - n * h;
        const float rr = length(q);
        if (rr < petal * 0.5f) return std::fabs(h - 0.05f) < 0.14f ? uint8_t(FlowerYellow) : kSkip;
        if (std::fabs(h - 0.08f * rr) > 0.08f) return kSkip;
        const float phi = std::atan2(dot(q, e2), dot(q, e1));
        const float k = std::round(phi / (2.0f * kPi / 5.0f)) * (2.0f * kPi / 5.0f);
        // distance from the petal's own axis
        const Vec3 axis = e1 * std::cos(k) + e2 * std::sin(k);
        const float along = dot(q, axis), across = std::fabs(dot(q, cross(n, axis)));
        if (along < 0.0f || along > R) return kSkip;
        const float w = pointed ? petal * 0.8f * (1.0f - along / R) + 0.05f
                                : petal * std::sqrt(std::max(0.0f, 1.0f - sq((along - R * 0.55f) / (R * 0.5f))));
        return across <= w ? petal_mat : kSkip;
    });
}

// One strawberry leaf: a hairy petiole from the crown, three leaflets at its tip.
void strawberry_leaf(MicroModel& m, Vec3 crown, Vec3 out, float lp, float L, Rng& rng) {
    const Vec3 tip = crown + out * (lp * 0.45f) + kUp * (lp * 0.85f);
    strand(m, bezier(crown, crown + out * (lp * 0.12f) + kUp * (lp * 0.6f), tip, 6), 0.13f, 0.1f, PlantStem);
    const Vec3 main = normalize(out + kUp * rng.range(0.1f, 0.4f));
    for (const float j : {-1.0f, 0.0f, 1.0f}) {
        Vec3 u = turn(main, j * rng.range(0.85f, 1.05f));
        u = normalize(u - kUp * (0.2f + 0.15f * std::fabs(j)));
        const Vec3 n = kUp + out * 0.25f;
        leaf(m, tip + u * 0.12f, u, n, L * (j == 0.0f ? 1.0f : 0.9f), LeafKind::Leaflet, 0.0f, 0.06f,
             StrawberryLeaf, PlantStem);
    }
}

MicroModel make_strawberry(Rng& rng, bool runner) {
    MicroModel m({-12.0f, 0.0f, -12.0f}, {12.0f, 8.0f, 12.0f});
    const Vec3 crown{0.0f, 0.6f, 0.0f};
    tube(m, {0.0f, 0.0f, 0.0f}, crown + Vec3{0.0f, 0.3f, 0.0f}, 0.55f, 0.45f, PumpkinStem);
    const int leaves = 11 + int(rng.next() * 6.0f);
    for (int k = 0; k < leaves; ++k) {
        const float az = float(k) * 2.4f + rng.range(-0.3f, 0.3f);
        const Vec3 out{std::cos(az), 0.0f, std::sin(az)};
        strawberry_leaf(m, crown, out, rng.range(4.2f, 6.4f), rng.range(2.0f, 2.5f), rng);
    }
    // Trusses arching out and down to the straw, with berries, an unripe one and a flower.
    const int trusses = 2 + int(rng.next() * 2.0f);
    for (int t = 0; t < trusses; ++t) {
        const float az = rng.range(0.0f, 2.0f * kPi);
        const Vec3 out{std::cos(az), 0.0f, std::sin(az)};
        const Vec3 fork = crown + out * 4.2f + kUp * 1.4f;
        strand(m, bezier(crown, crown + out * 1.6f + kUp * 3.2f, fork, 6), 0.11f, 0.09f, PlantStem);
        const int n = 3 + int(rng.next() * 3.0f);
        for (int i = 0; i < n; ++i) {
            const Vec3 side = turn(out, rng.range(-0.9f, 0.9f));
            const float type = rng.next();
            const Vec3 end = fork + side * rng.range(0.8f, 1.8f) + kUp * rng.range(-0.7f, 0.0f);
            tube(m, fork, end, 0.08f, 0.08f, PlantStem);
            if (type < 0.15f) {
                small_flower(m, end, side + kUp * 0.8f, 0.24f, FlowerWhite, false);
            } else {
                const bool ripe = type > 0.35f;
                const float len = ripe ? rng.range(1.0f, 1.3f) : rng.range(0.6f, 0.9f);
                const Vec3 dir = normalize(Vec3{0.0f, -1.0f, 0.0f} + side * rng.range(0.2f, 0.6f));
                berry(m, end, dir, len, len * rng.range(0.4f, 0.48f), ripe);
            }
        }
    }
    // A runner along the straw with a young plant at its end.
    if (runner) {
        const float az = rng.range(0.0f, 2.0f * kPi);
        const Vec3 out{std::cos(az), 0.0f, std::sin(az)};
        const Vec3 end = Vec3{0.0f, 0.2f, 0.0f} + out * rng.range(7.0f, 9.5f);
        strand(m, bezier(crown, crown + out * 3.0f + kUp * 0.6f, end, 8), 0.08f, 0.08f, Strawberry);
        for (int k = 0; k < 3; ++k)
            strawberry_leaf(m, end, turn(out, float(k) * 2.1f), 1.8f, 1.0f, rng);
    }
    m.bake();
    return m;
}

// ---- Cucumber ----------------------------------------------------------------------------------

// A cucumber hanging from `top`: long, a little curved, blunt at the ends, narrower at the
// stalk; pale stripes from the blossom end and small warts with pale tips.
void cucumber(MicroModel& m, Vec3 top, float len, float r, Vec3 bend, bool young) {
    const float reach = r + length(bend) + 0.3f;
    const auto axis = [=](float s) { return top + Vec3{0.0f, -len * s, 0.0f} + bend * std::sin(kPi * s); };
    m.paint(top - Vec3{reach, len + 0.2f, reach}, top + Vec3{reach, 0.2f, reach}, [=](Vec3 p) -> uint8_t {
        const float s = (top.y - p.y) / len;
        if (s < 0.0f || s > 1.0f) return kSkip;
        Vec3 d = p - axis(s);
        d.y = 0.0f;
        const float rr = length(d);
        float prof = std::sqrt(std::max(0.0f, 1.0f - std::pow(std::fabs(2.0f * s - 1.0f), 5.0f)));
        if (s < 0.15f) prof *= 0.6f + 0.4f * s / 0.15f;
        float radius = r * prof;
        const float phi = std::atan2(d.z, d.x);
        const float u = s * len / 0.55f;
        const float v = phi * r / 0.55f + 0.5f * std::floor(u);
        const bool wart = sq(u - std::floor(u) - 0.5f) + sq(v - std::floor(v) - 0.5f) < 0.05f;
        if (wart) radius += young ? 0.06f : 0.09f;
        if (rr > radius) return kSkip;
        if (wart && rr > radius - 0.1f) return CucumberPale;
        if (s > 0.35f && std::fabs(std::sin(phi * 5.0f)) > 0.93f - 0.4f * (s - 0.35f)) return CucumberPale;
        return Cucumber;
    });
    if (young) small_flower(m, top - Vec3{0.0f, len + 0.1f, 0.0f} + bend * 0.0f, Vec3{0.0f, -1.0f, 0.2f}, 0.3f, FlowerYellow, true);
}

// One cucumber plant climbing the net (the plane x = 0): the stem weaves through the mesh, with
// a leaf at every node on alternate sides, tendrils gripping the net, flowers and fruit.
MicroModel make_cucumber(Rng& rng) {
    const float H = rng.range(40.0f, 54.0f);
    MicroModel m({-12.0f, 0.0f, -12.0f}, {12.0f, H + 8.0f, 12.0f});
    const float ph = rng.range(0.0f, 6.0f), ph2 = rng.range(0.0f, 6.0f), drift = rng.range(-0.06f, 0.06f);
    const auto stem = [=](float y) {
        return Vec3{0.45f * std::sin(y * 0.45f + ph), y, 2.0f * std::sin(y * 0.11f + ph2) + drift * y};
    };
    std::vector<Vec3> pts;
    for (float y = 0.0f; y <= H; y += 1.0f) pts.push_back(stem(y));
    strand(m, pts, 0.2f, 0.13f, PlantStem, 5);
    int fruit = 0;
    float side = rng.next() < 0.5f ? -1.0f : 1.0f;
    for (float y = 2.0f; y < H - 1.0f; y += rng.range(2.0f, 2.7f)) {
        side = -side;
        const Vec3 node = stem(y);
        const float zr = rng.range(-1.0f, 1.0f);
        // Leaf: petiole out from the net, blade facing out and up; the lowest are yellowing.
        const Vec3 tip = node + Vec3{side * 2.6f, 1.2f, zr * 1.6f};
        tube(m, node, tip, 0.17f, 0.14f, PlantStem);
        const Vec3 u = normalize(Vec3{side * 0.8f, -rng.range(0.3f, 0.7f), zr * 0.5f + rng.range(-0.4f, 0.4f)});
        const Vec3 n{side * 0.55f, 0.85f, 0.0f};
        const bool old = y < 6.0f && rng.next() < 0.3f;
        leaf(m, tip, u, n, rng.range(5.6f, 7.0f) * std::min(1.0f, 0.55f + (H - y) * 0.05f), LeafKind::Pointed, 0.03f,
             0.07f, old ? PumpkinStem : PlantLeaf, old ? PumpkinStem : PlantStem);
        if (rng.next() < 0.5f)
            tendril(m, node, Vec3{-node.x, 0.6f, rng.range(-1.0f, 1.0f)}, 0.8f, 0.25f, 2.5f);
        const float roll = rng.next();
        if (roll < 0.25f && y > 3.0f) {
            const Vec3 f = node + Vec3{side * 0.9f, 0.3f, rng.range(-0.5f, 0.5f)};
            tube(m, node, f, 0.08f, 0.08f, PlantStem);
            small_flower(m, f, Vec3{side, 0.4f, 0.0f}, 0.35f, FlowerYellow, true);
        } else if (roll < 0.72f && y > 6.0f && y < H - 5.0f && fruit < 6) {
            ++fruit;
            const Vec3 a = node + Vec3{side * 1.9f, -0.2f, rng.range(-0.8f, 0.8f)};
            tube(m, node, a, 0.16f, 0.16f, PlantStem);
            const bool young = rng.next() < 0.3f;
            cucumber(m, a, young ? rng.range(2.5f, 3.5f) : rng.range(6.0f, 8.0f), young ? 0.32f : rng.range(0.55f, 0.65f),
                     Vec3{side * rng.range(0.1f, 0.4f), 0.0f, rng.range(-0.4f, 0.4f)}, young);
        }
    }
    m.bake();
    return m;
}

// A panel of trellis netting 2.5 m long along +z: white strings every 15 cm, up to 1.85 m,
// and the steel top wire.
MicroModel make_net() {
    MicroModel m({-0.5f, 0.0f, 0.0f}, {0.5f, 60.5f, 80.0f});
    m.paint({-0.25f, 0.0f, 0.0f}, {0.25f, 60.5f, 80.0f}, [](Vec3 p) -> uint8_t {
        if (std::fabs(p.y - 59.0f) < 0.16f && std::fabs(p.x) < 0.16f) return Metal;
        if (std::fabs(p.x) > 0.1f || p.y < 3.0f || p.y > 59.0f) return kSkip;
        const float fz = p.z / 4.8f - std::floor(p.z / 4.8f), fy = (p.y - 3.0f) / 4.8f - std::floor((p.y - 3.0f) / 4.8f);
        return fz < 0.026f || fy < 0.026f ? uint8_t(TrellisNet) : kSkip;
    });
    m.bake();
    return m;
}

MicroModel make_post() {
    MicroModel m({-1.5f, 0.0f, -1.5f}, {1.5f, 62.0f, 1.5f});
    m.paint({-1.3f, 0.0f, -1.3f}, {1.3f, 61.5f, 1.3f}, [](Vec3 p) -> uint8_t {
        const float top = 60.5f + 0.6f * (1.0f - std::max(std::fabs(p.x), std::fabs(p.z)) / 1.3f); // pointed cap
        return p.y <= top ? uint8_t(BinSteel) : kSkip;
    });
    m.bake();
    return m;
}

// Rows of a field: x positions of the rows (they run along z).
std::vector<float> field_rows(const CropFieldDef& f) {
    std::vector<float> out;
    const float first = f.crop == Crop::Cucumber ? 6.0f : 4.0f;
    const float step = f.crop == Crop::Cucumber ? 12.8f : 8.0f; // 1.6 m and 1 m
    for (float x = float(f.x0) + first; x < float(f.x1) - 3.0f; x += step) out.push_back(x);
    return out;
}

} // namespace

void prepare_crop_ground(World& w) {
    for (const CropFieldDef& f : kCropFields) {
        const uint8_t soil = f.crop == Crop::Strawberry ? Straw : Dirt;
        w.fill_box(f.x0, 0, f.z0, f.x1 - 1, 0, f.z1 - 1, soil);
        w.fill_box(f.x0, 1, f.z0, f.x1 - 1, 20, f.z1 - 1, Empty);
        for (const float x : field_rows(f)) {
            const int xi = int(x);
            if (f.crop == Crop::Strawberry) w.fill_box(xi - 1, 0, f.z0 + 2, xi, 0, f.z1 - 3, Dirt);
            if (f.crop == Crop::Cucumber) {
                w.fill_box(xi - 2, 0, f.z0 + 2, xi + 2, 0, f.z1 - 3, BlackTrim);
                for (int z = f.z0 + 4; z <= f.z1 - 4; z += 20) w.fill_box(xi, 1, z, xi, 15, z, Blocker);
            }
        }
    }
}

void CropFields::add(int model, float x, float z, float yaw, float y) {
    inst_.push_back({uint16_t(model), x, y, z, std::cos(yaw), std::sin(yaw)});
}

CropFields::CropFields() {
    Rng rng(7);
    auto add_model = [&](MicroModel&& mm) {
        models_.push_back(std::move(mm));
        return int(models_.size()) - 1;
    };
    std::vector<int> pumpkins, leaves, vines, tendrils, flowers, berries, cukes;
    for (int i = 0; i < 6; ++i) {
        const float R = rng.range(5.5f, 7.6f);
        pumpkins.push_back(add_model(make_pumpkin(R, R * rng.range(0.72f, 0.9f), 10 + int(rng.next() * 5.0f), rng)));
    }
    for (int i = 0; i < 6; ++i) leaves.push_back(add_model(make_pumpkin_leaf(rng)));
    for (int i = 0; i < 3; ++i) vines.push_back(add_model(make_vine(rng)));
    for (int i = 0; i < 2; ++i) tendrils.push_back(add_model(make_tendril_piece(rng)));
    for (int i = 0; i < 2; ++i) flowers.push_back(add_model(make_pumpkin_flower(rng)));
    for (int i = 0; i < 8; ++i) berries.push_back(add_model(make_strawberry(rng, i % 2 == 0)));
    for (int i = 0; i < 6; ++i) cukes.push_back(add_model(make_cucumber(rng)));
    const int net = add_model(make_net()), post = add_model(make_post());
    for (const MicroModel& mm : models_) {
        const Vec3 lo = mm.lo(), hi = mm.hi();
        const float rx = std::max(std::fabs(lo.x), std::fabs(hi.x)), rz = std::max(std::fabs(lo.z), std::fabs(hi.z));
        radius_.push_back(std::sqrt(rx * rx + rz * rz) * kScale);
        top_.push_back(hi.y * kScale);
    }
    auto pick = [&](const std::vector<int>& v) { return v[size_t(rng.next() * float(v.size())) % v.size()]; };

    for (const CropFieldDef& f : kCropFields) {
        if (f.crop == Crop::Strawberry) {
            for (const float x : field_rows(f))
                for (float z = float(f.z0) + 3.0f; z < float(f.z1) - 3.0f; z += 2.1f) {
                    add(pick(berries), x + rng.range(-0.3f, 0.3f), z + rng.range(-0.3f, 0.3f), rng.range(0.0f, 6.3f));
                    ++counts_.plants;
                }
        } else if (f.crop == Crop::Cucumber) {
            for (const float x : field_rows(f)) {
                float z = float(f.z0) + 4.0f;
                for (; z + 20.0f <= float(f.z1) - 4.0f; z += 20.0f) {
                    add(post, x + 0.5f, z + 0.5f, 0.0f);
                    add(net, x + 0.5f, z + 0.5f, 0.0f);
                    for (int i = 0; i < 6; ++i) {
                        add(pick(cukes), x + 0.5f, z + 2.0f + 3.2f * float(i), rng.next() < 0.5f ? 0.0f : kPi);
                        ++counts_.plants;
                    }
                }
                add(post, x + 0.5f, z + 0.5f, 0.0f);
            }
        } else {
            // Pumpkins: a plant every 1.8 m, each with 2-4 vines wandering over the soil.
            for (float px = float(f.x0) + 8.0f; px < float(f.x1) - 6.0f; px += 14.4f)
                for (float pz = float(f.z0) + 8.0f; pz < float(f.z1) - 6.0f; pz += 14.4f) {
                    const float cx = px + rng.range(-2.0f, 2.0f), cz = pz + rng.range(-2.0f, 2.0f);
                    ++counts_.plants;
                    for (int k = 0; k < 3; ++k) add(pick(leaves), cx, cz, rng.range(0.0f, 6.3f));
                    const int nv = 2 + int(rng.next() * 3.0f);
                    int fruit = 0;
                    const int want = 1 + int(rng.next() * 2.5f);
                    for (int v = 0; v < nv; ++v) {
                        float heading = float(v) * 2.0f * kPi / float(nv) + rng.range(-0.5f, 0.5f);
                        float x = cx, z = cz;
                        const int segs = 8 + int(rng.next() * 7.0f);
                        for (int s = 0; s < segs; ++s) {
                            add(pick(vines), x, z, heading);
                            x += std::sin(heading) * 2.0f;
                            z += std::cos(heading) * 2.0f;
                            // Stay in the field: turn back from its edges.
                            if (x < float(f.x0) + 3.0f || x > float(f.x1) - 3.0f || z < float(f.z0) + 3.0f ||
                                z > float(f.z1) - 3.0f)
                                heading += kPi * 0.6f;
                            if (rng.next() < 0.8f) add(pick(leaves), x, z, rng.range(0.0f, 6.3f));
                            if (rng.next() < 0.25f) add(pick(tendrils), x, z, heading + rng.range(-1.5f, 1.5f));
                            if (s > 4 && rng.next() < 0.1f) add(pick(flowers), x, z, rng.range(0.0f, 6.3f));
                            if (s >= 3 && s < segs - 1 && fruit < want && rng.next() < 0.3f) {
                                add(pick(pumpkins), x, z, heading + (rng.next() < 0.5f ? 0.0f : kPi));
                                ++fruit;
                                ++counts_.pumpkins;
                            }
                            heading += rng.range(-0.35f, 0.35f);
                        }
                    }
                }
        }
    }
    build_grid();
}

void CropFields::build_grid() {
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (const Inst& i : inst_) {
        const float r = radius_[i.model];
        x0 = std::min(x0, i.x - r);
        z0 = std::min(z0, i.z - r);
        x1 = std::max(x1, i.x + r);
        z1 = std::max(z1, i.z + r);
        ytop_ = std::max(ytop_, i.y + top_[i.model]);
    }
    gx0_ = int(std::floor(x0));
    gz0_ = int(std::floor(z0));
    gnx_ = int(std::ceil((x1 - float(gx0_)) / float(kCell))) + 1;
    gnz_ = int(std::ceil((z1 - float(gz0_)) / float(kCell))) + 1;
    const size_t cells = size_t(gnx_) * size_t(gnz_);
    std::vector<uint32_t> count(cells + 1, 0);
    cell_top_.assign(cells, 0.0f);
    auto for_cells = [&](const Inst& i, auto&& fn) {
        const float r = radius_[i.model];
        const int ax = int(std::floor((i.x - r - float(gx0_)) / float(kCell)));
        const int bx = int(std::floor((i.x + r - float(gx0_)) / float(kCell)));
        const int az = int(std::floor((i.z - r - float(gz0_)) / float(kCell)));
        const int bz = int(std::floor((i.z + r - float(gz0_)) / float(kCell)));
        for (int cz = std::max(0, az); cz <= std::min(gnz_ - 1, bz); ++cz)
            for (int cx = std::max(0, ax); cx <= std::min(gnx_ - 1, bx); ++cx) fn(size_t(cz) * size_t(gnx_) + size_t(cx));
    };
    for (const Inst& i : inst_)
        for_cells(i, [&](size_t c) {
            ++count[c + 1];
            cell_top_[c] = std::max(cell_top_[c], i.y + top_[i.model]);
        });
    for (size_t c = 0; c < cells; ++c) count[c + 1] += count[c];
    cell_start_ = count;
    cell_items_.assign(count[cells], 0);
    std::vector<uint32_t> fill(count.begin(), count.end() - 1);
    for (uint32_t k = 0; k < inst_.size(); ++k) for_cells(inst_[k], [&](size_t c) { cell_items_[fill[c]++] = k; });
}

bool CropFields::trace(const Ray& ray, float max_t, Hit& hit) const {
    // Clip the ray to the box over all the fields.
    const float bmin[3] = {float(gx0_), 1.0f, float(gz0_)};
    const float bmax[3] = {float(gx0_ + gnx_ * kCell), ytop_, float(gz0_ + gnz_ * kCell)};
    float t0 = 0.0f, t1 = max_t;
    for (int a = 0; a < 3; ++a) {
        const float o = ray.origin[a], d = ray.dir[a];
        if (std::fabs(d) < 1e-9f) {
            if (o < bmin[a] || o > bmax[a]) return false;
            continue;
        }
        float ta = (bmin[a] - o) / d, tb = (bmax[a] - o) / d;
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }

    // Walk the cells on the ground plane.
    const Vec3 start = ray.origin + ray.dir * t0;
    int cx = std::clamp(int(std::floor((start.x - float(gx0_)) / float(kCell))), 0, gnx_ - 1);
    int cz = std::clamp(int(std::floor((start.z - float(gz0_)) / float(kCell))), 0, gnz_ - 1);
    const int sx = ray.dir.x > 0.0f ? 1 : -1, sz = ray.dir.z > 0.0f ? 1 : -1;
    const float inf = 1e30f;
    const float dx = std::fabs(ray.dir.x) > 1e-9f ? float(kCell) / std::fabs(ray.dir.x) : inf;
    const float dz = std::fabs(ray.dir.z) > 1e-9f ? float(kCell) / std::fabs(ray.dir.z) : inf;
    float tx = std::fabs(ray.dir.x) > 1e-9f
                   ? (float(gx0_ + (cx + (sx > 0 ? 1 : 0)) * kCell) - ray.origin.x) / ray.dir.x
                   : inf;
    float tz = std::fabs(ray.dir.z) > 1e-9f
                   ? (float(gz0_ + (cz + (sz > 0 ? 1 : 0)) * kCell) - ray.origin.z) / ray.dir.z
                   : inf;

    float best = t1;
    bool found = false;
    MicroModel::TraceHit th, best_hit;
    Vec3 best_n;
    float t_in = t0;
    const float inv = 1.0f / kScale;
    while (true) {
        const float t_out = std::min({tx, tz, t1});
        const size_t c = size_t(cz) * size_t(gnx_) + size_t(cx);
        const float y_low = std::min(ray.origin.y + ray.dir.y * t_in, ray.origin.y + ray.dir.y * t_out);
        if (y_low <= cell_top_[c]) {
            for (uint32_t k = cell_start_[c]; k < cell_start_[c + 1]; ++k) {
                const Inst& in = inst_[cell_items_[k]];
                // To the model's space: side = (c, 0, -s), forward = (s, 0, c).
                const Vec3 rel = ray.origin - Vec3{in.x, in.y, in.z};
                const Vec3 o{(rel.x * in.c - rel.z * in.s) * inv, rel.y * inv, (rel.x * in.s + rel.z * in.c) * inv};
                const Vec3 d{ray.dir.x * in.c - ray.dir.z * in.s, ray.dir.y, ray.dir.x * in.s + ray.dir.z * in.c};
                if (models_[in.model].trace(o, d, best * inv, th, ray.pass) && th.t * kScale < best) {
                    best = th.t * kScale;
                    best_hit = th;
                    best_n = Vec3{th.normal.x * in.c + th.normal.z * in.s, th.normal.y, -th.normal.x * in.s + th.normal.z * in.c};
                    found = true;
                }
            }
        }
        if (found && best <= t_out) break;
        if (t_out >= t1) break;
        if (tx < tz) {
            cx += sx;
            if (cx < 0 || cx >= gnx_) break;
            t_in = tx;
            tx += dx;
        } else {
            cz += sz;
            if (cz < 0 || cz >= gnz_) break;
            t_in = tz;
            tz += dz;
        }
    }
    hit.crossed_glass = false;
    if (!found) return false;
    hit.hit = true;
    hit.t = best;
    hit.material = best_hit.material;
    hit.normal = best_n;
    hit.x = best_hit.mx;
    hit.y = best_hit.my;
    hit.z = best_hit.mz;
    return true;
}
