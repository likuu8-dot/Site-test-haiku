#include "combine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "corn.h"
#include "object.h"
#include "shapes.h"
#include "silo.h"

using namespace shapes;

namespace {

constexpr float kPi = 3.14159265f;
// Model units are 6.25 cm (16 per metre); a world brick is 12.5 cm.
constexpr float kScale = 0.5f;
constexpr float kBaseY = 1.0f;   // world height of the ground the tyres stand on

// Wheels (model units).
constexpr float FR = 16.4f, FW = 12.8f, FX = 24.0f;                  // drive tyres 800/70R38
constexpr float RR = 13.0f, RW = 12.0f, RX = 22.0f, RZ = -62.4f;     // steering tyres 750/65R26
constexpr float kMaxSteer = 0.6f;                                    // 34 degrees
// Unloading auger: pivot at the left rear corner of the tank, 6.5 m tube.
const Vec3 kPivot{26.0f, 62.0f, -46.0f};
constexpr float kAugerLen = 104.0f;
// Grain tank inside.
constexpr float kTankX = 24.4f, kTankZ0 = -44.4f, kTankZ1 = -5.6f, kTankFloor = 50.0f, kTankTop = 70.0f;
// Header: its back is at z = kHeaderZ, it is 6.1 m wide.
constexpr float kHeaderZ = 40.0f, kHeaderHalf = 48.8f, kRow = 12.19f;
const Vec3 kHeaderAugerAt{0.0f, 11.0f, kHeaderZ + 7.0f};
constexpr float kBound = 150.0f; // radius around everything, model units

// ---- Wheels --------------------------------------------------------------------------------

// Wheel centred on its hub, axle along x, outer side towards +x. Tyre with lugs that meet in a
// V, yellow rim with a dished centre and holes, dark hub with wheel nuts.
MicroModel make_wheel(float R, float W, float rim_r, float pitch, int holes) {
    const float hw = W * 0.5f;
    MicroModel m({-hw - 0.2f, -R - 0.2f, -R - 0.2f}, {hw + 0.2f, R + 0.2f, R + 0.2f});
    const float hub_r = 0.34f * rim_r;
    m.paint(m.lo(), m.hi(), [=](Vec3 p) {
        const float ax = std::fabs(p.x), u = ax / hw;
        if (u > 1.0f) return kSkip;
        const float r = std::sqrt(p.y * p.y + p.z * p.z);
        const float u6 = u * u * u * u * u * u;
        const float carcass = (R - 0.9f) - 1.6f * u6;
        if (r >= rim_r - 0.15f && r <= carcass) return uint8_t(Tire);
        if (r > carcass && r <= R - 0.6f * u6 && u <= 0.97f && ax > 0.3f) {
            const float theta = std::atan2(p.z, p.y);
            const float s = theta * R / pitch + (p.x > 0.0f ? 0.5f : 0.0f) + ax * 0.3f;
            return fract(s) < 0.4f ? uint8_t(Tire) : kSkip;
        }
        if (r > rim_r) return kSkip;
        if (r >= rim_r - 0.5f && ax <= hw - 0.4f) return uint8_t(CombineYellow);
        if (r >= rim_r - 0.9f && ax >= hw - 1.0f && ax <= hw - 0.4f) return uint8_t(CombineYellow);
        if (r <= hub_r) {
            if (p.x >= -2.5f && p.x <= 0.5f * hw) return uint8_t(Chassis);
            if (p.x > 0.5f * hw && p.x <= 0.5f * hw + 0.8f) {
                if (r <= 0.38f * hub_r) return uint8_t(Metal);
                const float a = std::atan2(p.z, p.y);
                const float k = std::round(a / (2.0f * kPi / 10.0f)) * (2.0f * kPi / 10.0f);
                const float dy = p.y - std::cos(k) * 0.72f * hub_r, dz = p.z - std::sin(k) * 0.72f * hub_r;
                return dy * dy + dz * dz <= 0.15f ? uint8_t(Metal) : kSkip;
            }
            return kSkip;
        }
        if (p.x >= 0.1f * hw && p.x <= 0.3f * hw) {
            const float ring = 0.5f * (hub_r + rim_r), hole = 0.2f * (rim_r - hub_r);
            const float a = std::atan2(p.z, p.y);
            const float k = std::round(a / (2.0f * kPi / float(holes))) * (2.0f * kPi / float(holes));
            const float dy = p.y - std::cos(k) * ring, dz = p.z - std::sin(k) * ring;
            return dy * dy + dz * dz <= hole * hole ? kSkip : uint8_t(CombineYellow);
        }
        return kSkip;
    });
    m.bake();
    return m;
}

// ---- Body ----------------------------------------------------------------------------------

// Green panels with the seams of access doors and a yellow stripe along the sides.
uint8_t panel(Vec3 p, float half_x, float stripe_y) {
    if (std::fabs(p.x) > half_x - 0.5f) {
        if (std::fabs(p.y - stripe_y) < 0.9f) return CombineYellow;
        if (fract((p.z + 3.0f) / 22.0f) < 0.03f) return BlackTrim;
    }
    return CombineGreen;
}

void chassis_and_body(MicroModel& m) {
    box(m, {-14.0f, 10.0f, -82.0f}, {14.0f, 18.0f, 8.0f}, Chassis);                  // frame
    cylinder_x(m, FR, 0.0f, 4.0f, -FX + 4.0f, FX - 4.0f, Chassis);                   // drive axle
    for (const float s : {-1.0f, 1.0f})
        rounded_box(m, {s * 13.0f - 4.5f, FR - 6.0f, -6.0f}, {s * 13.0f + 4.5f, FR + 6.0f, 6.0f}, 1.5f, Chassis); // final drives
    cylinder_x(m, RR, RZ, 2.6f, -RX + 3.0f, RX - 3.0f, Chassis);                     // steering axle
    box(m, {-6.0f, RR, RZ - 3.0f}, {6.0f, 18.0f, RZ + 3.0f}, Chassis);

    // Separator and cleaning shoe between the wheels.
    m.paint({-16.0f, 14.0f, -88.0f}, {16.0f, 46.0f, 8.0f}, [](Vec3 p) -> uint8_t {
        if (!in_rounded_box(p, {-16.0f, 14.0f, -88.0f}, {16.0f, 46.0f, 8.0f}, 1.6f)) return kSkip;
        // Louvred vents low on the sides.
        if (std::fabs(p.x) > 15.4f && p.y > 20.0f && p.y < 28.0f && p.z > -40.0f && p.z < -14.0f && fract(p.y / 1.6f) < 0.35f)
            return BlackTrim;
        return panel(p, 16.0f, 40.0f);
    });
    // Upper body over the tyres: tank in front, engine at the back.
    m.paint({-25.0f, 40.0f, -106.0f}, {25.0f, 52.0f, -2.0f}, [](Vec3 p) -> uint8_t {
        if (!in_rounded_box(p, {-25.0f, 40.0f, -106.0f}, {25.0f, 52.0f, -2.0f}, 2.0f)) return kSkip;
        return panel(p, 25.0f, 46.5f);
    });
    // Engine compartment with grilles, the rotary air screen on the left, the exhaust stack.
    m.paint({-24.0f, 50.0f, -106.0f}, {24.0f, 64.0f, -48.0f}, [](Vec3 p) -> uint8_t {
        if (!in_rounded_box(p, {-24.0f, 50.0f, -106.0f}, {24.0f, 64.0f, -48.0f}, 3.0f)) return kSkip;
        if (std::fabs(p.x) > 23.4f && p.z < -80.0f && p.z > -102.0f && p.y > 52.0f && fract(p.z / 1.4f) < 0.4f)
            return BlackTrim; // side grille
        return CombineGreen;
    });
    m.paint({23.0f, 46.0f, -78.0f}, {26.0f, 64.0f, -60.0f}, [](Vec3 p) -> uint8_t {
        const float dy = p.y - 55.0f, dz = p.z - 69.0f + 138.0f;
        const float r = std::sqrt(dy * dy + dz * dz);
        if (r > 8.4f) return kSkip;
        if (r > 7.6f) return p.x < 25.0f ? uint8_t(CombineGreen) : kSkip;
        const float a = std::atan2(dz, dy);
        const bool spoke = std::fabs(std::sin(a * 3.0f)) < 0.12f;
        if (p.x < 24.6f) return BlackTrim;
        return (spoke || r < 1.2f) ? uint8_t(Metal) : kSkip;
    });
    cylinder_y(m, -15.0f, -62.0f, 1.3f, 62.0f, 76.0f, BlackTrim);
    cylinder_y(m, -15.0f, -62.0f, 1.6f, 76.0f, 77.0f, BlackTrim);
    // Rear: straw chopper and spreader, tail lights.
    rounded_box(m, {-18.0f, 18.0f, -116.0f}, {18.0f, 38.0f, -86.0f}, 2.0f, CombineGreen);
    rounded_box(m, {-17.0f, 12.0f, -118.0f}, {17.0f, 18.5f, -100.0f}, 1.0f, BlackTrim);
    for (const float s : {-1.0f, 1.0f}) {
        box(m, {s * 21.0f - 1.5f, 54.0f, -106.6f}, {s * 21.0f + 1.5f, 56.0f, -105.8f}, Rim);
        box(m, {s * 21.0f - 1.5f, 57.0f, -106.6f}, {s * 21.0f + 1.5f, 58.5f, -105.8f}, CombineYellow);
    }
    // Fenders over the drive tyres.
    for (const float s : {-1.0f, 1.0f})
        m.paint({s * FX - 7.0f, FR, -18.0f}, {s * FX + 7.0f, 2.0f * FR + 4.0f, 18.0f}, [=](Vec3 p) -> uint8_t {
            const float r = std::sqrt((p.y - FR) * (p.y - FR) + p.z * p.z);
            return (r > FR + 1.6f && r < FR + 2.6f && p.y > FR + 6.0f) ? uint8_t(CombineGreen) : kSkip;
        });
}

void grain_tank(MicroModel& m) {
    // Walls of the tank, open on top, and the extensions raised for a full load.
    m.paint({-26.0f, 50.0f, -46.0f}, {26.0f, 66.0f, -4.0f}, [](Vec3 p) -> uint8_t {
        const bool inside = std::fabs(p.x) < kTankX && p.z > kTankZ0 && p.z < kTankZ1 && p.y > kTankFloor;
        if (inside) return Empty;
        if (p.y > 64.5f) return CombineYellow;
        return panel(p, 26.0f, 57.0f);
    });
    // Extensions: plates that lean outwards on all four sides.
    m.paint({-30.0f, 66.0f, -50.0f}, {30.0f, 72.0f, 0.0f}, [](Vec3 p) -> uint8_t {
        const float k = (p.y - 66.0f) * 0.55f;
        const float x_in = 25.0f + k, z0 = -45.0f - k, z1 = -5.0f + k;
        const bool on_x = std::fabs(std::fabs(p.x) - x_in - 0.4f) < 0.5f && p.z > z0 && p.z < z1;
        const bool on_z = (std::fabs(p.z - z0 + 0.4f) < 0.5f || std::fabs(p.z - z1 - 0.4f) < 0.5f) && std::fabs(p.x) < x_in + 0.9f;
        return on_x || on_z ? uint8_t(CombineGreen) : kSkip;
    });
    // Cradle at the front left that holds the folded auger.
    box(m, {24.0f, 44.0f, 50.0f}, {27.0f, 60.0f, 52.0f}, Chassis);
    m.paint({22.0f, 58.0f, 48.0f}, {30.0f, 62.0f, 54.0f}, [](Vec3 p) -> uint8_t {
        const float dx = p.x - 26.0f, dy = p.y - 62.0f;
        const float r = std::sqrt(dx * dx + dy * dy);
        return r > 3.0f && r < 4.0f && p.y < 62.0f ? uint8_t(Chassis) : kSkip;
    });
    // Pivot housing of the auger.
    cylinder_y(m, kPivot.x, kPivot.z, 4.0f, 50.0f, kPivot.y - 2.0f, CombineGreen);
}

void cab(MicroModel& m) {
    const float x0 = -14.0f, x1 = 14.0f, z0 = -2.0f, z1 = 26.0f, y0 = 44.0f, y1 = 67.0f;
    // Floor and a short base, then glass all round between the posts.
    box(m, {x0, 40.0f, z0}, {x1, y0, z1}, CombineGreen);
    m.paint({x0, y0, z0}, {x1 + 0.6f, y1, z1 + 3.0f}, [=](Vec3 p) -> uint8_t {
        // The front leans forward towards the top.
        const float front = z1 + (p.y - y0) * 0.12f;
        if (p.z > front) return kSkip;
        const bool post = (std::fabs(p.x - x0) < 1.0f || std::fabs(p.x - x1) < 1.0f) &&
                          (std::fabs(p.z - z0) < 1.0f || std::fabs(p.z - front) < 1.0f);
        if (post) return BlackTrim;
        if (p.y < y0 + 4.0f && (p.z > front - 1.0f || std::fabs(p.x) > x1 - 0.6f)) return BlackTrim; // lower frame
        const bool skin = p.z > front - 0.5f || std::fabs(p.x) > x1 - 0.5f || p.z < z0 + 0.5f;
        return skin ? uint8_t(ClearGlass) : kSkip;
    });
    // Roof, with work lights in its front edge and an amber beacon.
    rounded_box(m, {x0 - 2.5f, y1, z0 - 2.0f}, {x1 + 2.5f, y1 + 4.0f, z1 + 6.5f}, 1.5f, CombineGreen);
    box(m, {x0 - 2.5f, y1 + 1.4f, z1 + 5.6f}, {x1 + 2.5f, y1 + 2.2f, z1 + 6.6f}, CombineYellow);
    for (int i = 0; i < 6; ++i) {
        const float x = -11.0f + 4.4f * float(i);
        box(m, {x - 1.2f, y1 + 0.3f, z1 + 6.0f}, {x + 1.2f, y1 + 1.3f, z1 + 6.8f}, Headlight);
    }
    sphere(m, {-12.0f, y1 + 5.0f, z0 + 2.0f}, 1.2f, CombineYellow);
    // Mirrors on arms.
    for (const float s : {-1.0f, 1.0f}) {
        capsule(m, {s * x1, y1 - 3.0f, z1 + 1.0f}, {s * (x1 + 7.0f), y1 - 3.0f, z1 + 2.0f}, 0.35f, BlackTrim);
        box(m, {s * (x1 + 6.4f) - 1.0f, y1 - 9.0f, z1 + 1.5f}, {s * (x1 + 6.4f) + 1.0f, y1 - 2.0f, z1 + 2.4f}, BlackTrim);
    }
    // Inside: seat, steering wheel, the armrest console with its screen, and the driver.
    rounded_box(m, {-4.5f, y0, 4.0f}, {4.5f, y0 + 7.5f, 11.0f}, 1.2f, BlackTrim);          // seat
    rounded_box(m, {-4.5f, y0 + 7.0f, 3.0f}, {4.5f, y0 + 17.0f, 5.5f}, 1.2f, BlackTrim);   // backrest
    box(m, {-11.0f, y0, 3.0f}, {-6.0f, y0 + 9.0f, 16.0f}, BlackTrim);                       // console (right)
    box(m, {-12.0f, y0 + 9.0f, 15.0f}, {-7.0f, y0 + 14.0f, 15.6f}, Glass);                   // screen
    capsule(m, {0.0f, y0, 20.0f}, {0.0f, y0 + 10.0f, 18.0f}, 0.8f, BlackTrim);              // steering column
    m.paint({-4.0f, y0 + 9.0f, 15.0f}, {4.0f, y0 + 13.0f, 20.0f}, [=](Vec3 p) -> uint8_t {
        const float cy = y0 + 11.0f, cz = 17.5f;
        const float dy = p.y - cy, dz = p.z - cz;
        const float along = dy * 0.5f + dz * 0.87f;    // the wheel is tilted
        const float across = std::sqrt(std::max(0.0f, dy * dy + dz * dz - along * along));
        const float rr = std::sqrt(p.x * p.x + across * across);
        return std::fabs(along) < 0.5f && std::fabs(rr - 3.0f) < 0.5f ? uint8_t(BlackTrim) : kSkip;
    });
    // The driver: legs to the pedals, body, arms to the wheel and the joystick, head with a cap.
    const float hip = y0 + 8.0f;
    for (const float s : {-1.0f, 1.0f}) {
        capsule(m, {s * 2.0f, hip, 8.0f}, {s * 2.2f, hip + 0.5f, 15.0f}, 1.4f, Denim);       // thighs
        capsule(m, {s * 2.2f, hip + 0.5f, 15.0f}, {s * 2.2f, y0 + 1.5f, 18.0f}, 1.2f, Denim); // shins
        box(m, {s * 2.2f - 1.0f, y0, 17.0f}, {s * 2.2f + 1.0f, y0 + 1.5f, 20.5f}, BlackTrim); // boots
    }
    rounded_box(m, {-3.6f, hip, 5.5f}, {3.6f, hip + 10.0f, 10.0f}, 1.6f, Shirt);              // torso
    capsule(m, {3.6f, hip + 9.0f, 8.0f}, {3.0f, hip + 4.5f, 13.0f}, 0.9f, Shirt);              // left arm
    capsule(m, {3.0f, hip + 4.5f, 13.0f}, {2.6f, hip + 4.0f, 17.0f}, 0.8f, Skin);
    capsule(m, {-3.6f, hip + 9.0f, 8.0f}, {-6.5f, hip + 4.0f, 11.5f}, 0.9f, Shirt);            // right arm
    capsule(m, {-6.5f, hip + 4.0f, 11.5f}, {-8.0f, hip + 3.5f, 13.5f}, 0.8f, Skin);
    capsule(m, {0.0f, hip + 10.0f, 7.8f}, {0.0f, hip + 11.5f, 7.8f}, 0.9f, Skin);              // neck
    sphere(m, {0.0f, hip + 13.6f, 8.2f}, 2.0f, Skin);                                          // head
    m.paint({-2.3f, hip + 13.8f, 5.8f}, {2.3f, hip + 16.2f, 12.0f}, [=](Vec3 p) -> uint8_t {  // cap and peak
        const Vec3 c{0.0f, hip + 13.6f, 8.2f};
        const Vec3 d = p - c;
        if (dot(d, d) <= 2.25f * 2.25f && p.y > hip + 14.3f) return CombineGreen;
        return (p.z > 9.6f && p.y > hip + 14.2f && p.y < hip + 14.7f && std::fabs(p.x) < 1.7f) ? uint8_t(CombineGreen) : kSkip;
    });

    // Platform at the front left of the cab, with a handrail, and the ladder down to the ground.
    box(m, {14.0f, 41.0f, 16.0f}, {27.0f, 42.0f, 34.0f}, Metal);
    for (const float z : {16.5f, 25.0f, 33.5f}) capsule(m, {26.5f, 42.0f, z}, {26.5f, 57.0f, z}, 0.45f, CombineYellow);
    capsule(m, {26.5f, 57.0f, 16.5f}, {26.5f, 57.0f, 33.5f}, 0.45f, CombineYellow);
    capsule(m, {14.5f, 57.0f, 33.5f}, {26.5f, 57.0f, 33.5f}, 0.45f, CombineYellow);
    for (const float x : {27.0f, 34.0f}) capsule(m, {x, 41.5f, 30.0f}, {x, 6.0f, 36.0f}, 0.5f, BlackTrim);
    for (int i = 0; i < 7; ++i) {
        const float t = float(i) / 6.0f;
        const float y = 41.0f - 35.0f * t, z = 30.0f + 6.0f * t;
        box(m, {27.0f, y - 0.5f, z - 1.6f}, {34.0f, y, z + 1.6f}, Metal);
    }
}

void feeder_house(MicroModel& m) {
    // The inclined feeder house from the body to the header, with its lift cylinders.
    const auto yb = [](float z) { return 22.0f - (z - 4.0f) * 0.35f; };
    m.paint({-11.0f, 8.0f, 4.0f}, {11.0f, 42.0f, kHeaderZ}, [=](Vec3 p) -> uint8_t {
        const float b = yb(p.z), t = b + 17.0f;
        if (p.y < b || p.y > t) return kSkip;
        if (std::fabs(p.x) > 10.4f && fract(p.z / 9.0f) < 0.06f) return BlackTrim;
        return CombineGreen;
    });
    for (const float s : {-1.0f, 1.0f}) {
        capsule(m, {s * 8.0f, 14.0f, 2.0f}, {s * 8.0f, 14.5f, 28.0f}, 1.1f, Chassis);
        capsule(m, {s * 8.0f, 14.5f, 20.0f}, {s * 8.0f, 14.8f, 30.0f}, 0.6f, Metal);
    }
}

// Corn header: nine pointed snouts between eight rows, the row units with their gathering
// chains and stalk rolls, the trough of the cross auger and the back sheet.
void header(MicroModel& m) {
    const float zb = kHeaderZ, H = kHeaderHalf;
    // Back sheet with a rounded top and a yellow stripe; frame tube underneath.
    m.paint({-H, 5.0f, zb - 1.0f}, {H, 34.0f, zb + 2.0f}, [=](Vec3 p) -> uint8_t {
        if (p.z > zb + 1.5f) return kSkip;
        if (p.y > 30.0f) {
            const float dy = p.y - 30.0f, dz = p.z - zb;
            if (dy * dy + dz * dz > 9.0f) return kSkip;
        }
        if (std::fabs(p.y - 26.5f) < 0.8f) return CombineYellow;
        return CombineGreen;
    });
    box(m, {-H, 3.5f, zb + 1.0f}, {H, 6.5f, zb + 5.0f}, Chassis);
    // Trough: a half pipe round the cross auger.
    m.paint({-H, 5.0f, zb + 1.0f}, {H, 13.0f, zb + 13.0f}, [=](Vec3 p) -> uint8_t {
        const float dy = p.y - kHeaderAugerAt.y, dz = p.z - kHeaderAugerAt.z;
        const float r = std::sqrt(dy * dy + dz * dz);
        return (r > 5.0f && r < 5.8f && dy < 1.0f) ? uint8_t(CombineGreen) : kSkip;
    });
    // Row units: a deck with a slot for the stalks, stalk rolls below, chains on both sides.
    for (int k = 0; k < 8; ++k) {
        const float xc = -H + kRow * (float(k) + 0.5f);
        m.paint({xc - kRow * 0.5f, 3.0f, zb + 12.0f}, {xc + kRow * 0.5f, 7.0f, zb + 34.0f}, [=](Vec3 p) -> uint8_t {
            const float dx = std::fabs(p.x - xc);
            if (p.y > 5.4f && p.y < 6.2f) {
                if (dx < 0.8f) return kSkip;                      // the slot
                return dx < 2.2f && fract(p.z / 2.6f) < 0.35f ? uint8_t(BlackTrim) : uint8_t(Metal); // chain lugs
            }
            if (p.y < 5.0f && std::fabs(dx - 1.0f) < 0.8f) return Chassis; // stalk rolls
            return kSkip;
        });
    }
    // Snouts: pointed, sloping to the ground at the tip.
    for (int k = 0; k <= 8; ++k) {
        const float xs = -H + kRow * float(k);
        const bool end = k == 0 || k == 8;
        const float wb = end ? 5.0f : 4.6f;
        const float z0 = zb + 6.0f, z1 = zb + 40.0f;
        m.paint({xs - wb - 0.5f, 1.5f, z0}, {xs + wb + 0.5f, end ? 30.0f : 21.0f, z1}, [=](Vec3 p) -> uint8_t {
            const float s = (p.z - z0) / (z1 - z0);
            const float top = 3.0f + 15.5f * std::pow(1.0f - s, 1.1f) + (end ? 6.0f * (1.0f - s) * (1.0f - s) : 0.0f);
            const float bot = 2.0f + 3.0f * (1.0f - s);
            if (p.y < bot || p.y > top) return kSkip;
            const float w = (wb * (1.0f - std::pow(s, 1.6f)) + 0.4f) * std::sqrt(std::max(0.0f, (top - p.y) / (top - bot)));
            if (std::fabs(p.x - xs) > w + 0.3f) return kSkip;
            return s > 0.93f ? uint8_t(Chassis) : uint8_t(CombineGreen);
        });
    }
    // End shields: tall side sheets at both ends.
    for (const float s : {-1.0f, 1.0f})
        box(m, {s * H - 0.6f, 5.0f, zb}, {s * H + 0.6f, 24.0f, zb + 16.0f}, CombineGreen);
    // Hitch to the feeder house.
    box(m, {-11.5f, 6.0f, zb - 1.5f}, {11.5f, 29.0f, zb}, Chassis);
}

MicroModel make_body() {
    MicroModel m({-54.0f, 0.0f, -122.0f}, {54.0f, 82.0f, 84.0f});
    chassis_and_body(m);
    grain_tank(m);
    cab(m);
    feeder_house(m);
    header(m);
    m.bake();
    return m;
}

MicroModel make_header_auger() {
    // Tube with flights that push the crop from both ends to the middle.
    const float L = kHeaderHalf - 1.0f;
    MicroModel m({-L, -4.6f, -4.6f}, {L, 4.6f, 4.6f});
    m.paint(m.lo(), m.hi(), [=](Vec3 p) -> uint8_t {
        const float r = std::sqrt(p.y * p.y + p.z * p.z);
        if (r <= 1.6f) return CombineGreen;
        if (r > 4.4f || std::fabs(p.x) < 6.0f) return std::fabs(p.x) < 6.0f && r < 4.0f && std::fabs(std::sin(std::atan2(p.z, p.y) * 2.0f)) < 0.2f ? uint8_t(Metal) : kSkip;
        const float a = std::atan2(p.z, p.y);
        const float phase = a - (p.x > 0.0f ? 1.0f : -1.0f) * p.x * (2.0f * kPi / 9.0f);
        const float w = std::fabs(std::remainder(phase, 2.0f * kPi));
        return w * r < 0.55f ? uint8_t(Metal) : kSkip;
    });
    m.bake();
    return m;
}

MicroModel make_unload_auger() {
    // From the pivot: a short riser, then the tube, an elbow and the spout pointing down.
    MicroModel m({-5.0f, -18.0f, -5.0f}, {5.0f, 8.0f, kAugerLen + 8.0f});
    capsule(m, {0.0f, -4.0f, 0.0f}, {0.0f, 2.0f, 2.0f}, 3.2f, CombineGreen);
    m.paint({-3.2f, -1.0f, 0.0f}, {3.2f, 6.0f, kAugerLen}, [](Vec3 p) -> uint8_t {
        const float y = p.y - (2.0f + p.z * 0.02f);   // it rises a little towards the end
        const float r = std::sqrt(p.x * p.x + y * y);
        if (r > 2.9f) return kSkip;
        if (fract(p.z / 26.0f) < 0.04f && r > 2.3f) return CombineYellow; // joints
        return CombineGreen;
    });
    const Vec3 end{0.0f, 2.0f + kAugerLen * 0.02f, kAugerLen};
    capsule(m, end, end + Vec3{0.0f, -6.0f, 4.0f}, 2.8f, CombineGreen);
    capsule(m, end + Vec3{0.0f, -6.0f, 4.0f}, end + Vec3{0.0f, -12.0f, 4.0f}, 2.3f, BlackTrim);
    m.bake();
    return m;
}

MicroModel make_stream() {
    // Grain falling from the spout: a loose column of kernels, wider towards the bottom.
    MicroModel m({-4.0f, -80.0f, -4.0f}, {4.0f, 0.0f, 4.0f});
    m.paint(m.lo(), m.hi(), [](Vec3 p) -> uint8_t {
        const float r = std::sqrt(p.x * p.x + p.z * p.z);
        const float spread = 1.6f + (-p.y) * 0.02f;
        if (r > spread) return kSkip;
        const uint32_t h = uint32_t(int(std::floor(p.x * 8.0f)) * 73856093) ^ uint32_t(int(std::floor(p.y * 8.0f)) * 19349663) ^
                           uint32_t(int(std::floor(p.z * 8.0f)) * 83492791);
        const float density = r < spread * 0.6f ? 0.55f : 0.2f;
        return float((h * 2654435761u) >> 16 & 0xffffu) / 65535.0f < density ? uint8_t(CornGrain) : kSkip;
    });
    m.bake();
    return m;
}

// ---- Placing the parts ---------------------------------------------------------------------

struct Part {
    const MicroModel* model;
    Vec3 offset;   // combine-local (model units) position of the part's origin
    float yaw;     // turn about the vertical axis
    float spin;    // turn about the part's x axis (wheels, auger)
    bool mirror;   // right side wheels: the model's outer side faces -x
};

Vec3 rot_y(Vec3 v, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {v.x * c + v.z * s, v.y, -v.x * s + v.z * c};
}
Vec3 rot_x(Vec3 v, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {v.x, v.y * c - v.z * s, v.y * s + v.z * c};
}
Vec3 to_part(const Part& p, Vec3 v) {
    v = rot_x(rot_y(v, -p.yaw), -p.spin);
    if (p.mirror) v.x = -v.x;
    return v;
}
Vec3 from_part(const Part& p, Vec3 v) {
    if (p.mirror) v.x = -v.x;
    return rot_y(rot_x(v, p.spin), p.yaw);
}

std::vector<Part> parts(const CombineModel& cm, const Combine& c) {
    const float fs = c.roll / FR, rs = c.roll / RR;
    std::vector<Part> out = {
        {&cm.body, {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f, false},
        {&cm.front_wheel, {FX, FR, 0.0f}, 0.0f, fs, false},
        {&cm.front_wheel, {-FX, FR, 0.0f}, 0.0f, fs, true},
        {&cm.rear_wheel, {RX, RR, RZ}, c.steer, rs, false},
        {&cm.rear_wheel, {-RX, RR, RZ}, c.steer, rs, true},
        {&cm.header_auger, kHeaderAugerAt, 0.0f, c.spin, false},
        {&cm.unload_auger, kPivot, c.auger * kPi * 0.5f, 0.0f, false},
    };
    if (c.unloading) {
        const Vec3 tip = rot_y(Vec3{0.0f, 2.0f + kAugerLen * 0.02f - 12.0f, kAugerLen + 4.0f}, c.auger * kPi * 0.5f);
        out.push_back({&cm.stream, kPivot + tip, 0.0f, 0.0f, false});
    }
    return out;
}

bool is_solid(uint8_t m) {
    return m != Empty && m != FlowerPink && m != FlowerYellow && m != FlowerWhite && m != TallGrass && m != Stubble && m != Swath && m != Corn &&
           m != Wheat;
}

bool collides(const World& w, const CombineModel& cm, const CombinePose& pose) {
    const Frame f(pose.yaw);
    for (const Vec3& c : cm.collision_points) {
        const Vec3 q = Vec3{pose.x, kBaseY, pose.z} + f.to_world(c);
        if (is_solid(w.get(int(std::floor(q.x)), int(std::floor(q.y)), int(std::floor(q.z))))) return true;
    }
    return false;
}

} // namespace

CombineModel make_combine_model() {
    CombineModel cm;
    cm.body = make_body();
    cm.front_wheel = make_wheel(FR, FW, 9.8f, 2.6f, 10);
    cm.rear_wheel = make_wheel(RR, RW, 6.6f, 2.3f, 8);
    cm.header_auger = make_header_auger();
    cm.unload_auger = make_unload_auger();
    cm.stream = make_stream();
    // Collision: one point per world brick that the combine fills, up to 3 m high.
    Combine rest;
    std::vector<Vec3> pts;
    for (const Part& p : parts(cm, rest)) {
        if (p.model == &cm.header_auger || p.model == &cm.unload_auger) continue;
        for (const Vec3& c : p.model->occupied_brick_centres()) {
            const Vec3 local = (p.offset + from_part(p, c)) * kScale;
            if (local.y > 24.0f || local.y < 1.0f) continue;
            pts.push_back(Vec3{std::floor(local.x) + 0.5f, std::floor(local.y) + 0.5f, std::floor(local.z) + 0.5f});
        }
    }
    std::sort(pts.begin(), pts.end(), [](Vec3 a, Vec3 b) {
        return a.x != b.x ? a.x < b.x : a.y != b.y ? a.y < b.y : a.z < b.z;
    });
    pts.erase(std::unique(pts.begin(), pts.end(), [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }), pts.end());
    cm.collision_points = pts;
    return cm;
}

bool CombineObject::trace(const Ray& ray, float max_t, Hit& hit) const {
    const Frame f(c_.pose.yaw);
    const Vec3 origin{c_.pose.x, kBaseY, c_.pose.z};
    const Vec3 centre = origin + f.to_world(Vec3{0.0f, 30.0f, -20.0f} * kScale);
    const Vec3 oc = ray.origin - centre;
    const float radius = kBound * kScale;
    const float b = dot(oc, ray.dir), cc = dot(oc, oc) - radius * radius;
    const float disc = b * b - cc;
    if (disc < 0.0f) return false;
    const float sq = std::sqrt(disc);
    if (-b + sq < 0.0f || -b - sq > max_t) return false;

    const float inv = 1.0f / kScale;
    const Vec3 lo = f.to_local(ray.origin - origin) * inv;
    const Vec3 ld = f.to_local(ray.dir);
    float best = max_t * inv;
    bool found = false;
    bool crossed = false;
    MicroModel::TraceHit th, best_hit;
    Vec3 best_normal;
    for (const Part& p : parts(model_, c_)) {
        const Vec3 mo = to_part(p, lo - p.offset), md = to_part(p, ld);
        if (p.model->trace(mo, md, best, th, ray.pass) && th.t < best) {
            best = th.t;
            best_hit = th;
            best_normal = from_part(p, th.normal);
            found = true;
        }
        crossed = crossed || th.crossed_glass;
    }

    // The grain in the tank: a box whose top rises as the tank fills.
    if (c_.grain_m3 > 0.01f) {
        const float level = kTankFloor + (kTankTop - kTankFloor - 1.0f) * std::min(1.0f, c_.grain_m3 / kTankM3);
        const Vec3 bmin{-kTankX, kTankFloor, kTankZ0}, bmax{kTankX, level, kTankZ1};
        float t0 = 0.0f, t1 = best;
        int axis = -1;
        bool ok = true;
        for (int a = 0; a < 3 && ok; ++a) {
            if (std::fabs(ld[a]) < 1e-8f) {
                if (lo[a] < bmin[a] || lo[a] > bmax[a]) ok = false;
                continue;
            }
            float ta = (bmin[a] - lo[a]) / ld[a], tb = (bmax[a] - lo[a]) / ld[a];
            if (ta > tb) std::swap(ta, tb);
            if (ta > t0) {
                t0 = ta;
                axis = a;
            }
            t1 = std::min(t1, tb);
            if (t0 > t1) ok = false;
        }
        if (ok && axis >= 0 && t0 < best) {
            best = t0;
            best_normal = Vec3{};
            best_normal[axis] = ld[axis] > 0.0f ? -1.0f : 1.0f;
            const Vec3 p = lo + ld * t0;
            best_hit.material = CornGrain;
            best_hit.mx = int(std::floor(p.x * 8.0f));
            best_hit.my = int(std::floor(p.y * 8.0f));
            best_hit.mz = int(std::floor(p.z * 8.0f));
            found = true;
        }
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

Vec3 auger_spout(const Combine& c) {
    const Vec3 tip = kPivot + rot_y(Vec3{0.0f, 2.0f + kAugerLen * 0.02f - 12.0f, kAugerLen + 4.0f}, c.auger * kPi * 0.5f);
    const Frame f(c.pose.yaw);
    return Vec3{c.pose.x, kBaseY, c.pose.z} + f.to_world(tip * kScale);
}

bool step_combine(Combine& c, const World& w, CornField& corn, const CombineModel& cm, const CombineControls& in, float dt) {
    bool changed = false;
    if (in.toggle_run) {
        c.running = !c.running;
        changed = true;
    }
    if (in.toggle_unload) {
        c.auger_out = !c.auger_out;
        changed = true;
    }

    // Unloading auger: swings out in about 5 s, and back.
    const float target = c.auger_out ? 1.0f : 0.0f;
    if (c.auger != target) {
        c.auger = c.auger < target ? std::min(target, c.auger + dt / 5.0f) : std::max(target, c.auger - dt / 5.0f);
        changed = true;
    }

    // Grain only goes out when the auger is fully out and its spout is over the pit.
    c.message.clear();
    const Vec3 spout = auger_spout(c);
    const bool over_pit = std::fabs(spout.x - kPitPos.x) < kPitHalf + 1.0f && std::fabs(spout.z - kPitPos.z) < kPitHalf + 1.0f;
    const bool was_unloading = c.unloading;
    c.unloading = c.auger_out && c.auger >= 1.0f && c.grain_m3 > 0.0f && over_pit;
    if (c.unloading) {
        // About 0.4 m3/s, so a full tank empties in 35 s (a real one takes about 105 s).
        const float out = std::min(c.grain_m3, 0.4f * dt);
        c.grain_m3 -= out;
        c.stored_m3 = std::min(2.0f * kBinCapacityM3, c.stored_m3 + out);
        changed = true;
        c.message = "se descarca in siloz";
    } else if (c.auger_out && c.auger >= 1.0f && c.grain_m3 > 0.0f) {
        const float dx = spout.x - kPitPos.x, dz = spout.z - kPitPos.z;
        char buf[96];
        std::snprintf(buf, sizeof buf, "burlanul e la %.1f m de groapa", std::sqrt(dx * dx + dz * dz) / kBricksPerMeter);
        c.message = buf;
    }
    changed = changed || was_unloading != c.unloading;

    // Driving. Top speed 25 km/h on the road, 8 km/h while harvesting; slow reverse.
    auto toward_zero = [](float v, float a) { return v > 0.0f ? std::max(0.0f, v - a) : std::min(0.0f, v + a); };
    const float vmax = c.running ? 17.8f : 55.0f;
    float v = c.speed;
    if (in.throttle > 0.0f) v += 10.0f * dt * in.throttle;
    else if (in.throttle < 0.0f) v += (v > 0.0f ? -30.0f : -8.0f) * dt * (-in.throttle);
    else v = toward_zero(v, 5.0f * dt);
    if (in.brake) v = toward_zero(v, 40.0f * dt);
    if (c.auger_out || c.auger > 0.0f) v = std::clamp(v, -6.0f, 8.0f); // creep with the auger out
    v = std::clamp(v, -16.0f, vmax);

    // Rear wheels steer: they turn the other way, the combine pivots near its front axle.
    const float steer_target = -in.steer * kMaxSteer;
    const float new_steer = c.steer + std::clamp(steer_target - c.steer, -1.2f * dt, 1.2f * dt);
    if (new_steer != c.steer) {
        c.steer = new_steer;
        changed = true;
    }
    if (c.running) {
        c.spin += dt * 9.0f;
        changed = true;
    }
    if (v == 0.0f) {
        c.speed = 0.0f;
        return changed;
    }

    const float wheelbase = -RZ * kScale;
    const float yaw = c.pose.yaw + v * dt * std::tan(c.steer) / wheelbase;
    CombinePose next{c.pose.x + std::sin(yaw) * v * dt, c.pose.z + std::cos(yaw) * v * dt, yaw};
    const float margin = 60.0f;
    const bool out = next.x < margin || next.z < margin || next.x > float(w.nx()) - margin || next.z > float(w.nz()) - margin;
    if (out || collides(w, cm, next)) {
        c.speed = -v * 0.2f;
        c.message = "drum blocat";
        return true;
    }
    c.pose = next;
    c.speed = v;
    c.roll += v * dt / kScale;

    // Harvest: the corn under the front of the header is cut, if there is room in the tank.
    if (c.running && v > 0.0f) {
        if (c.grain_m3 >= kTankM3) {
            c.message = "buncarul e plin: du combina la siloz";
        } else {
            const Frame f(c.pose.yaw);
            const Vec3 at = Vec3{c.pose.x, 0.0f, c.pose.z} + f.to_world(Vec3{0.0f, 0.0f, (kHeaderZ + 30.0f) * kScale});
            const float m2 = corn.harvest(at.x, at.z, c.pose.yaw, kHeaderHalf * kScale, 6.0f * kScale);
            c.harvested_m2 += m2;
            // About 11 t/ha of grain at 0.72 t/m3 is 1.5 litres per m2. The field here is small
            // (0.36 ha), so the game counts 6 times that, to fill the tank in about 1500 m2.
            c.grain_m3 = std::min(kTankM3, c.grain_m3 + m2 * 0.00153f * 6.0f);
        }
    }
    return true;
}

std::vector<SpotLight> combine_lights(const Combine& c) {
    const Frame f(c.pose.yaw);
    std::vector<SpotLight> out;
    for (const float x : {-8.0f, 8.0f}) {
        SpotLight l;
        l.position = Vec3{c.pose.x, kBaseY, c.pose.z} + f.to_world(Vec3{x, 68.0f, 34.0f} * kScale);
        l.direction = normalize(f.fwd + Vec3{0.0f, -0.35f, 0.0f});
        l.intensity = Vec3{1600.0f, 1500.0f, 1300.0f};
        l.cos_cone = 0.6f;
        out.push_back(l);
    }
    return out;
}
