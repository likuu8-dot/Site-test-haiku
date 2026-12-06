#include "silo.h"

#include <algorithm>
#include <cmath>
#include <functional>

#include "shapes.h"

using namespace shapes;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kDeg = kPi / 180.0f;

// Bin sizes in bricks (8 = 1 m).
constexpr float R = 36.5f;                     // 9.1 m across
constexpr float kPad = 1.5f;                   // concrete foundation above the ground
constexpr float kRing = 8.96f;                 // ring height 1.12 m (44 in)
constexpr int kRings = 9;
constexpr float kEave = kPad + kRing * float(kRings);
constexpr float kOverhang = 0.8f;
constexpr float kSlope = 0.5774f;              // tan 30 degrees
constexpr float kCollarR = 3.4f;
constexpr float kPeak = kEave - 0.3f + (R + kOverhang - kCollarR) * kSlope;

float roof_y(float d) { return kEave - 0.3f + (R + kOverhang - d) * kSlope; }

// Paints in the space around a direction from the bin axis: f gets the distance from the axis
// (r), the distance across that direction (s) and the height (y).
void radial(MicroModel& m, float az, float r0, float r1, float s_half, float y0, float y1,
            const std::function<uint8_t(float r, float s, float y)>& f) {
    const float c = std::cos(az), sn = std::sin(az);
    Vec3 lo{1e9f, y0, 1e9f}, hi{-1e9f, y1, -1e9f};
    for (const float r : {r0, r1})
        for (const float s : {-s_half, s_half}) {
            const float x = c * r - sn * s, z = sn * r + c * s;
            lo.x = std::min(lo.x, x);
            lo.z = std::min(lo.z, z);
            hi.x = std::max(hi.x, x);
            hi.z = std::max(hi.z, z);
        }
    m.paint(lo, hi, [=](Vec3 p) -> uint8_t {
        const float r = p.x * c + p.z * sn, s = -p.x * sn + p.z * c;
        if (r < r0 || r > r1 || std::fabs(s) > s_half) return kSkip;
        return f(r, s, p.y);
    });
}

Vec3 polar(float az, float r, float y) { return {std::cos(az) * r, y, std::sin(az) * r}; }

void bin_shell(MicroModel& m) {
    // Concrete foundation and the bolted base angle.
    cylinder_y(m, 0.0f, 0.0f, R + 3.5f, 0.0f, kPad, Concrete);
    // Wall in 72 segments, so each paints a small box. The rings lap over each other.
    for (int k = 0; k < 72; ++k) {
        const float az = (float(k) + 0.5f) * 5.0f * kDeg;
        radial(m, az, R - 0.5f, R + 0.6f, 2.0f, kPad, kEave + 0.5f, [](float r, float, float y) -> uint8_t {
            const float in_ring = std::fmod(y - kPad, kRing);
            const float outer = in_ring < 0.35f ? R + 0.15f : R;
            if (y < kPad + 0.7f) return r <= R + 0.45f && r >= R - 0.25f ? uint8_t(Metal) : kSkip; // base angle
            return (r >= R - 0.25f && r <= outer) ? uint8_t(BinSteel) : kSkip;
        });
    }
    // Vertical stiffeners (hat channels) on the outside, 24 of them.
    for (int k = 0; k < 24; ++k) {
        const float az = float(k) * 15.0f * kDeg + 2.5f * kDeg;
        radial(m, az, R - 0.1f, R + 0.55f, 0.5f, kPad, kEave, [](float r, float s, float) -> uint8_t {
            if (std::fabs(s) > 0.42f) return kSkip;
            return (r > R + 0.35f || std::fabs(s) > 0.25f) ? uint8_t(BinSteel) : kSkip;
        });
    }
}

void bin_roof(MicroModel& m) {
    // Cone at 30 degrees, in pieces of 10 degrees and 6 bricks, with a raised rib at each
    // panel joint.
    for (int k = 0; k < 36; ++k)
        for (float r0 = kCollarR - 0.5f; r0 < R + kOverhang; r0 += 6.0f) {
            const float az = (float(k) + 0.5f) * 10.0f * kDeg;
            const float r1 = std::min(r0 + 6.0f, R + kOverhang);
            Vec3 lo{1e9f, roof_y(r1) - 0.1f, 1e9f}, hi{-1e9f, roof_y(r0) + 0.7f, -1e9f};
            for (const float rr : {r0, r1})
                for (const float a : {az - 5.5f * kDeg, az + 5.5f * kDeg}) {
                    lo.x = std::min(lo.x, std::cos(a) * rr);
                    lo.z = std::min(lo.z, std::sin(a) * rr);
                    hi.x = std::max(hi.x, std::cos(a) * rr);
                    hi.z = std::max(hi.z, std::sin(a) * rr);
                }
            m.paint(lo, hi, [=](Vec3 p) -> uint8_t {
                const float d = std::hypot(p.x, p.z);
                if (d < kCollarR - 0.3f || d > R + kOverhang || d < r0 || d > r1) return kSkip;
                const float yr = roof_y(d);
                const float ang = std::atan2(p.z, p.x) / (10.0f * kDeg);
                const float tdist = std::fabs(ang - std::round(ang)) * 10.0f * kDeg * d;
                const bool rib = tdist < 0.35f;
                const float top = yr + 0.3f + (rib ? 0.3f : 0.0f);
                if (p.y < yr || p.y > top) return kSkip;
                return d > R + kOverhang - 0.3f ? uint8_t(Metal) : uint8_t(BinSteel); // eave edge
            });
        }
    // Peak collar and the fill cap on top of it.
    cylinder_y(m, 0.0f, 0.0f, kCollarR, kPeak - 0.6f, kPeak + 1.4f, BinSteel);
    m.paint({-4.2f, kPeak + 1.4f, -4.2f}, {4.2f, kPeak + 3.2f, 4.2f}, [](Vec3 p) -> uint8_t {
        const float d = std::hypot(p.x, p.z);
        return (d <= 4.0f && p.y <= kPeak + 1.6f + (4.0f - d) * 0.35f) ? uint8_t(BinSteel) : kSkip;
    });
    // Roof vents, a hooded stack each.
    for (const float a : {50.0f, 140.0f, 230.0f}) {
        const Vec3 c = polar(a * kDeg, 22.0f, 0.0f);
        const float y0 = roof_y(22.0f);
        cylinder_y(m, c.x, c.z, 1.5f, y0, y0 + 2.2f, BinSteel);
        m.paint({c.x - 2.6f, y0 + 2.2f, c.z - 2.6f}, {c.x + 2.6f, y0 + 3.6f, c.z + 2.6f}, [=](Vec3 p) -> uint8_t {
            const float d = std::hypot(p.x - c.x, p.z - c.z);
            return (d <= 2.5f && p.y <= y0 + 2.4f + (2.5f - d) * 0.45f) ? uint8_t(BinSteel) : kSkip;
        });
    }
}

void bin_ladder(MicroModel& m) {
    const float az = -40.0f * kDeg;
    const Vec3 u{std::cos(az), 0.0f, std::sin(az)}, t{-std::sin(az), 0.0f, std::cos(az)};
    const float off = R + 2.2f, y0 = 19.0f, y1 = kEave + 4.0f;
    // Wall ladder: two rails, rungs every 30 cm, brackets to the wall.
    for (const float s : {-1.8f, 1.8f}) {
        capsule(m, u * off + t * s + Vec3{0.0f, y0, 0.0f}, u * off + t * s + Vec3{0.0f, y1, 0.0f}, 0.2f, Metal);
        for (float y = y0 + 2.0f; y < kEave; y += 16.0f)
            capsule(m, u * off + t * s + Vec3{0.0f, y, 0.0f}, u * (R + 0.3f) + t * s + Vec3{0.0f, y, 0.0f}, 0.15f, Metal);
    }
    for (float y = y0 + 1.2f; y < y1 - 0.5f; y += 2.4f)
        capsule(m, u * off - t * 1.8f + Vec3{0.0f, y, 0.0f}, u * off + t * 1.8f + Vec3{0.0f, y, 0.0f}, 0.14f, Metal);
    // Safety cage: hoops every 1.2 m and five vertical bars.
    const float cr = 3.4f, cage0 = 28.0f;
    const auto hoop_point = [&](float phi, float y) {
        return u * off + t * (cr * std::cos(phi)) + u * (cr * std::sin(phi)) + Vec3{0.0f, y, 0.0f};
    };
    for (float y = cage0; y <= y1; y += 9.6f)
        for (int i = 0; i < 12; ++i) {
            const float p0 = kPi * float(i) / 12.0f, p1 = kPi * float(i + 1) / 12.0f;
            capsule(m, hoop_point(p0, y), hoop_point(p1, y), 0.15f, Metal);
        }
    for (int i = 1; i <= 5; ++i) {
        const float phi = kPi * float(i) / 6.0f;
        capsule(m, hoop_point(phi, cage0), hoop_point(phi, y1), 0.12f, Metal);
    }
    // Roof steps from the eave to the peak, with a handrail on posts.
    for (float d = R; d > kCollarR + 2.0f; d -= 2.2f) {
        const float y = roof_y(d) + 0.45f;
        capsule(m, u * d - t * 1.5f + Vec3{0.0f, y, 0.0f}, u * d + t * 1.5f + Vec3{0.0f, y, 0.0f}, 0.15f, Metal);
    }
    for (const float s : {-1.6f, 1.6f}) {
        capsule(m, u * R + t * s + Vec3{0.0f, roof_y(R) + 0.45f, 0.0f},
                u * (kCollarR + 2.0f) + t * s + Vec3{0.0f, roof_y(kCollarR + 2.0f) + 0.45f, 0.0f}, 0.13f, Metal);
    }
    for (float d = R - 1.0f; d > kCollarR + 2.0f; d -= 8.0f)
        capsule(m, u * d + t * 2.0f + Vec3{0.0f, roof_y(d) + 0.3f, 0.0f}, u * d + t * 2.0f + Vec3{0.0f, roof_y(d) + 8.5f, 0.0f},
                0.13f, Metal);
    capsule(m, u * (R - 1.0f) + t * 2.0f + Vec3{0.0f, roof_y(R - 1.0f) + 8.5f, 0.0f},
            u * (kCollarR + 3.0f) + t * 2.0f + Vec3{0.0f, roof_y(kCollarR + 3.0f) + 8.5f, 0.0f}, 0.14f, Metal);
}

void bin_details(MicroModel& m) {
    // Inspection door in the second ring: a smooth panel in a frame, with a handle.
    radial(m, 20.0f * kDeg, R - 0.3f, R + 0.7f, 3.4f, 3.0f, 15.0f, [](float r, float s, float y) -> uint8_t {
        const bool frame = std::fabs(s) > 2.9f || y < 3.5f || y > 14.5f;
        if (frame) return r <= R + 0.6f ? uint8_t(Metal) : kSkip;
        if (r <= R + 0.35f) return Metal;
        return (std::fabs(s - 2.0f) < 0.25f && std::fabs(y - 9.0f) < 1.2f) ? uint8_t(BlackTrim) : kSkip;
    });
    // Aeration fan on a transition duct at the base, with its motor and a guard.
    const float az = 75.0f * kDeg;
    radial(m, az, R - 0.2f, R + 3.0f, 3.0f, kPad, 8.0f, [](float r, float s, float y) -> uint8_t {
        return std::fabs(s) < 2.6f - (r - R) * 0.2f && y < 7.5f - (r - R) * 0.3f ? uint8_t(BinSteel) : kSkip;
    });
    radial(m, az, R + 3.0f, R + 10.5f, 3.2f, 1.0f, 8.0f, [](float r, float s, float y) -> uint8_t {
        const float q = s * s + (y - 4.6f) * (y - 4.6f);
        if (r < R + 7.0f) return q <= 3.0f * 3.0f ? uint8_t(BinSteel) : kSkip;
        if (r < R + 9.6f) return q <= 1.6f * 1.6f ? uint8_t(CombineGreen) : kSkip;
        return q <= 1.0f ? uint8_t(BlackTrim) : kSkip;
    });
    radial(m, az, R + 3.5f, R + 7.0f, 3.0f, 0.0f, 1.6f, [](float, float s, float) -> uint8_t {
        return std::fabs(s) < 2.6f ? uint8_t(Concrete) : kSkip;
    });
}

MicroModel make_bin() {
    MicroModel m({-R - 14.0f, 0.0f, -R - 14.0f}, {R + 14.0f, kPeak + 4.0f, R + 14.0f});
    bin_shell(m);
    bin_roof(m);
    bin_ladder(m);
    bin_details(m);
    m.bake();
    return m;
}

MicroModel make_leg() {
    const float head = 168.0f;
    const Vec3 bins[2] = {kBinPos[0] - kLegPos, kBinPos[1] - kLegPos};
    MicroModel m({-30.0f, 0.0f, -60.0f}, {36.0f, head + 10.0f, 60.0f});
    // Concrete pad with the drive-over pit: a grate over the hopper.
    const Vec3 pit = kPitPos - kLegPos;
    box(m, {-6.0f, 0.0f, -14.0f}, {pit.x + kPitHalf + 4.0f, 0.3f, 14.0f}, Concrete);
    m.paint({pit.x - kPitHalf, 0.0f, -kPitHalf}, {pit.x + kPitHalf, 0.4f, kPitHalf}, [=](Vec3 p) -> uint8_t {
        const bool edge = std::fabs(p.x - pit.x) > kPitHalf - 0.6f || std::fabs(p.z) > kPitHalf - 0.6f;
        if (edge) return Metal;
        const bool bar = fract(p.z / 0.6f) < 0.3f || fract(p.x / 4.0f) < 0.08f;
        return bar ? uint8_t(BlackTrim) : uint8_t(Tire);
    });
    // Drag conveyor from the pit to the boot of the elevator.
    box(m, {2.0f, 0.3f, -1.4f}, {pit.x - kPitHalf, 2.2f, 1.4f}, BinSteel);
    // Boot, the two legs (up and down) braced every 2 m, and the head with its drive.
    box(m, {-2.6f, 0.0f, -3.0f}, {2.6f, 5.5f, 3.0f}, BinSteel);
    box(m, {-1.0f, 5.5f, -2.0f}, {1.0f, head, -0.2f}, BinSteel);
    box(m, {-1.0f, 5.5f, 0.2f}, {1.0f, head, 2.0f}, BinSteel);
    for (float y = 12.0f; y < head; y += 16.0f) box(m, {-1.3f, y, -2.3f}, {1.3f, y + 0.6f, 2.3f}, Metal);
    box(m, {-2.8f, head, -3.4f}, {2.8f, head + 4.0f, 3.4f}, BinSteel);
    cylinder_x(m, head + 4.0f, 0.0f, 3.4f, -2.8f, 2.8f, BinSteel);
    cylinder_x(m, head + 2.5f, 0.0f, 1.4f, 2.8f, 7.0f, CombineGreen);     // gearbox and motor
    cylinder_x(m, head + 2.5f, 0.0f, 0.9f, 7.0f, 9.0f, BlackTrim);
    // Platform round the head with a handrail.
    const float py = head - 1.0f;
    box(m, {-5.0f, py, -5.5f}, {5.0f, py + 0.3f, 5.5f}, Metal);
    for (const float x : {-5.0f, 5.0f})
        for (const float z : {-5.5f, 0.0f, 5.5f}) capsule(m, {x, py, z}, {x, py + 8.5f, z}, 0.15f, Metal);
    for (const float x : {-5.0f, 5.0f}) capsule(m, {x, py + 8.5f, -5.5f}, {x, py + 8.5f, 5.5f}, 0.15f, Metal);
    for (const float z : {-5.5f, 5.5f}) capsule(m, {-5.0f, py + 8.5f, z}, {5.0f, py + 8.5f, z}, 0.15f, Metal);
    // Ladder up the elevator.
    for (const float z : {-1.8f, 1.8f}) capsule(m, {-1.8f, 4.0f, z}, {-1.8f, py, z}, 0.18f, Metal);
    for (float y = 5.0f; y < py; y += 2.4f) capsule(m, {-1.8f, y, -1.8f}, {-1.8f, y, 1.8f}, 0.13f, Metal);
    // Distributor below the head and a spout down to the cap of each bin.
    cylinder_y(m, 0.0f, 0.0f, 2.0f, head - 12.0f, head - 6.0f, BinSteel);
    for (const Vec3& b : bins) {
        const Vec3 top{b.x, kPeak + 2.6f, b.z};
        const Vec3 start{0.0f, head - 10.0f, 0.0f};
        capsule(m, start, top + normalize(start - top) * 1.0f, 0.6f, Metal);
    }
    // Guy cables.
    for (const Vec3& a : {Vec3{30.0f, 0.0f, -50.0f}, Vec3{30.0f, 0.0f, 50.0f}, Vec3{-20.0f, 0.0f, 0.0f}})
        capsule(m, {0.0f, head - 4.0f, 0.0f}, a, 0.12f, Metal);
    m.bake();
    return m;
}

} // namespace

SiloSite make_silo_site() { return SiloSite{make_bin(), make_leg()}; }

void mark_silo_footprint(World& w) {
    for (const Vec3& b : kBinPos)
        for (int z = int(b.z - R - 2.0f); z <= int(b.z + R + 2.0f); ++z)
            for (int x = int(b.x - R - 2.0f); x <= int(b.x + R + 2.0f); ++x) {
                const float dx = float(x) + 0.5f - b.x, dz = float(z) + 0.5f - b.z;
                if (dx * dx + dz * dz <= (R + 1.0f) * (R + 1.0f))
                    for (int y = 1; y < w.ny(); ++y) w.set(x, y, z, Blocker);
            }
    w.fill_box(int(kLegPos.x) - 3, 1, int(kLegPos.z) - 4, int(kLegPos.x) + 3, w.ny() - 1, int(kLegPos.z) + 4, Blocker);
}
