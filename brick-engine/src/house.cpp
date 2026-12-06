#include "house.h"

#include <algorithm>
#include <cmath>

#include "shapes.h"

using namespace shapes;

namespace {

// Sizes in bricks at 1:5 (1 m = 8 bricks).
constexpr float kW = 64.0f;        // 8 m across
constexpr float kL = 160.0f;       // 20 m long
constexpr float kWall = 3.0f;      // 37 cm walls
constexpr float kIn0 = kWall, kInX1 = kW - kWall, kInZ1 = kL - kWall; // inside faces
constexpr float kFirst = 24.5f;    // first floor level (ground floor rooms 2.7 m high)
constexpr float kSlab0 = 22.0f;    // underside of the first floor
constexpr float kEaves = 34.0f;    // the roof starts here, at the walls
constexpr float kRoofT = 3.4f;     // roof thickness, measured vertically
constexpr float kOverhang = 2.0f;

// Underside of the roof (45 degrees, ridge in the middle). Also the top of the walls.
float roof_under(float x) { return kEaves + (kW * 0.5f - std::fabs(x - kW * 0.5f)); }

bool inside_plan(Vec3 p) { return p.x > kIn0 && p.x < kInX1 && p.z > kIn0 && p.z < kInZ1; }

// ---- Building --------------------------------------------------------------------------

void outer_walls(MicroModel& m) {
    // Four walls with tight boxes: flint below the first floor, charred cedar above.
    const auto wall = [](Vec3 p) -> uint8_t {
        if (p.y > roof_under(p.x) + 0.6f) return kSkip;
        return p.y < kFirst ? uint8_t(Flint) : uint8_t(CharredWood);
    };
    const float top = kEaves + kW * 0.5f + 1.0f;
    m.paint({0.0f, 0.0f, 0.0f}, {kWall, top, kL}, wall);
    m.paint({kInX1, 0.0f, 0.0f}, {kW, top, kL}, wall);
    m.paint({0.0f, 0.0f, 0.0f}, {kW, top, kWall}, wall);
    m.paint({0.0f, 0.0f, kInZ1}, {kW, top, kL}, wall);

    // White plaster on the inside face of the walls.
    const auto lining = [](Vec3 p) -> uint8_t {
        if (p.y > roof_under(p.x) + 0.3f || p.y < 0.9f) return kSkip;
        const bool near_inside = p.x > kIn0 - 0.4f && p.x < kInX1 + 0.4f && p.z > kIn0 - 0.4f && p.z < kInZ1 + 0.4f;
        return near_inside && !inside_plan(p) ? uint8_t(Plaster) : kSkip;
    };
    m.paint({kIn0 - 0.5f, 0.0f, 0.0f}, {kIn0, top, kL}, lining);
    m.paint({kInX1, 0.0f, 0.0f}, {kInX1 + 0.5f, top, kL}, lining);
    m.paint({0.0f, 0.0f, kIn0 - 0.5f}, {kW, top, kIn0}, lining);
    m.paint({0.0f, 0.0f, kInZ1}, {kW, top, kInZ1 + 0.5f}, lining);
}

void floors(MicroModel& m) {
    box(m, {kIn0, 0.0f, kIn0}, {kInX1, 1.0f, kInZ1}, Oak);
    // First floor: plaster ceiling below, oak boards on top, an opening for the stairs.
    m.paint({kIn0, kSlab0, kIn0}, {kInX1, kFirst, kInZ1}, [](Vec3 p) -> uint8_t {
        if (p.x > 48.0f && p.z > 70.0f && p.z < 106.0f) return kSkip;
        return p.y < kFirst - 0.6f ? uint8_t(Plaster) : uint8_t(Oak);
    });
}

void roof(MicroModel& m) {
    // Painted in thin slices across the house, so each slice has a tight box.
    for (float x0 = -kOverhang; x0 < kW + kOverhang; x0 += 1.0f) {
        const float x1 = x0 + 1.0f;
        const float y_lo = std::min(roof_under(x0), roof_under(x1)) - 0.1f;
        const float y_hi = std::max(roof_under(x0), roof_under(x1)) + kRoofT + 0.1f;
        m.paint({x0, y_lo, -kOverhang}, {x1, y_hi, kL + kOverhang}, [](Vec3 p) -> uint8_t {
            const float u = roof_under(p.x);
            if (p.y < u || p.y > u + kRoofT) return kSkip;
            if (p.y > u + kRoofT - 0.45f) return RoofMetal;               // standing-seam skin
            if (inside_plan(p)) return p.y < u + 0.4f ? uint8_t(Plaster) : uint8_t(RoofMetal);
            return CharredWood;                                            // eaves and verges
        });
    }
    // Four rooflights over the living room.
    for (const float z0 : {106.0f, 128.0f})
        for (const float x0 : {12.0f, 44.0f}) {
            const float x1 = x0 + 8.0f, z1 = z0 + 10.0f;
            m.paint({x0, kEaves, z0}, {x1, kEaves + kW * 0.5f + kRoofT, z1}, [=](Vec3 p) -> uint8_t {
                if (p.x < x0 || p.x > x1 || p.z < z0 || p.z > z1) return kSkip;
                const float u = roof_under(p.x);
                if (p.y < u || p.y > u + kRoofT + 0.3f) return kSkip;
                if (p.x < x0 + 0.5f || p.x > x1 - 0.5f || p.z < z0 + 0.5f || p.z > z1 - 0.5f) return BlackTrim;
                if (std::fabs(p.y - (u + kRoofT - 0.3f)) < 0.2f) return ClearGlass;
                return Empty;
            });
        }
}

// A window in a side wall (the wall runs along z, between x0 and x1): a black frame, glass
// in the middle of the wall, and open reveals on both sides.
void window_x(MicroModel& m, float x0, float x1, float z0, float z1, float y0, float y1) {
    const float mid = 0.5f * (x0 + x1);
    m.paint({x0, y0, z0}, {x1, y1, z1}, [=](Vec3 p) -> uint8_t {
        if (!in_box(p, {x0, y0, z0}, {x1, y1, z1})) return kSkip;
        const float d = std::fabs(p.x - mid);
        const bool edge = p.y < y0 + 0.6f || p.y > y1 - 0.6f || p.z < z0 + 0.6f || p.z > z1 - 0.6f;
        if (edge && d < 0.7f) return BlackTrim;
        if (d < 0.2f) return ClearGlass;
        return Empty;
    });
}

// The same for the gable walls (the wall runs along x, between z0 and z1).
void window_z(MicroModel& m, float z0, float z1, float x0, float x1, float y0, float y1) {
    const float mid = 0.5f * (z0 + z1);
    m.paint({x0, y0, z0}, {x1, y1, z1}, [=](Vec3 p) -> uint8_t {
        if (!in_box(p, {x0, y0, z0}, {x1, y1, z1})) return kSkip;
        const float d = std::fabs(p.z - mid);
        const bool edge = p.y < y0 + 0.6f || p.y > y1 - 0.6f || p.x < x0 + 0.6f || p.x > x1 - 0.6f;
        if (edge && d < 0.7f) return BlackTrim;
        if (d < 0.2f) return ClearGlass;
        return Empty;
    });
}

void openings(MicroModel& m) {
    const float W0 = 0.0f, W1 = kWall, E0 = kInX1, E1 = kW;
    // Ground floor: bedrooms, bathroom, hall, master bedroom.
    window_x(m, W0, W1, 12.0f, 26.0f, 6.0f, 19.0f);
    window_x(m, W0, W1, 45.0f, 53.0f, 12.0f, 19.0f);
    window_x(m, W0, W1, 122.0f, 142.0f, 4.0f, 19.0f);
    window_x(m, E0, E1, 12.0f, 26.0f, 6.0f, 19.0f);
    window_x(m, E0, E1, 46.0f, 54.0f, 8.0f, 19.0f);
    window_x(m, E0, E1, 80.0f, 92.0f, 6.0f, 19.0f);
    window_x(m, E0, E1, 122.0f, 142.0f, 4.0f, 19.0f);
    // First floor: kitchen, dining, living room.
    window_x(m, W0, W1, 14.0f, 28.0f, 26.0f, 33.0f);
    window_x(m, W0, W1, 52.0f, 92.0f, 26.0f, 33.0f);
    window_x(m, W0, W1, 108.0f, 120.0f, 26.0f, 33.0f);
    window_x(m, W0, W1, 138.0f, 150.0f, 26.0f, 33.0f);
    window_x(m, E0, E1, 14.0f, 28.0f, 26.0f, 33.0f);
    window_x(m, E0, E1, 52.0f, 69.0f, 26.0f, 33.0f);
    window_x(m, E0, E1, 128.0f, 150.0f, 26.0f, 33.0f);
    // A window high in the north gable, over the kitchen.
    window_z(m, 0.0f, kWall, 26.0f, 38.0f, 40.0f, 52.0f);

    // Entrance on the west side: an oak door with a black handle, and a glass side light.
    // The door leaf itself is a separate model that turns on its hinges (make_house_door).
    box(m, {W0, 1.0f, 96.0f}, {W1, 18.6f, 104.0f}, Empty);
    box(m, {0.2f, 1.0f, 95.6f}, {1.7f, 18.6f, 96.0f}, Oak);     // frame: jambs and head
    box(m, {0.2f, 1.0f, 104.0f}, {1.7f, 18.6f, 104.4f}, Oak);
    box(m, {0.2f, 18.4f, 96.0f}, {1.7f, 18.8f, 104.0f}, Oak);
    window_x(m, W0, W1, 104.2f, 107.4f, 1.0f, 18.6f);

    // South gable: a sliding glass door below, the whole gable glazed above.
    window_z(m, kInZ1, kL, 14.0f, 50.0f, 1.0f, 19.0f);
    box(m, {31.7f, 1.0f, kInZ1 + 0.8f}, {32.3f, 19.0f, kL - 0.8f}, BlackTrim);
    m.paint({kIn0, kFirst, kInZ1}, {kInX1, kEaves + kW * 0.5f + 0.6f, kL}, [](Vec3 p) -> uint8_t {
        const float u = roof_under(p.x);
        if (p.y > u + 0.6f || p.y < kFirst) return kSkip;
        const float d = std::fabs(p.z - (kL - 1.5f));
        const float bay = fract((p.x - kIn0) / 9.666f);
        const bool frame = p.x < kIn0 + 0.6f || p.x > kInX1 - 0.6f || p.y < kFirst + 0.6f ||
                           p.y > u - 0.4f || std::fabs(p.y - kEaves) < 0.3f || bay < 0.06f;
        if (frame && d < 0.7f) return BlackTrim;
        if (d < 0.2f) return ClearGlass;
        return Empty;
    });
}

void trusses(MicroModel& m) {
    // Douglas fir rafters with collar ties, exposed under the roof, about every 1.2 m. The ties
    // are 2.45 m above the first floor, so there is headroom under them everywhere one can stand.
    const float tie_y = kFirst + 19.6f;
    const float tie_x0 = tie_y - kEaves + 0.9f, tie_x1 = kW - tie_x0; // where the tie meets the rafters
    for (float z = 10.0f; z < kL - 4.0f; z += 9.6f) {
        capsule(m, {kIn0, roof_under(kIn0) - 0.6f, z}, {kW * 0.5f, roof_under(kW * 0.5f) - 0.6f, z}, 0.55f, Oak);
        capsule(m, {kInX1, roof_under(kInX1) - 0.6f, z}, {kW * 0.5f, roof_under(kW * 0.5f) - 0.6f, z}, 0.55f, Oak);
        box(m, {tie_x0, tie_y - 0.5f, z - 0.45f}, {tie_x1, tie_y + 0.5f, z + 0.45f}, Oak);
    }
    box(m, {kIn0, kEaves - 0.8f, kIn0}, {kIn0 + 1.2f, kEaves + 0.6f, kInZ1}, Oak);   // wall plates
    box(m, {kInX1 - 1.2f, kEaves - 0.8f, kIn0}, {kInX1, kEaves + 0.6f, kInZ1}, Oak);
    box(m, {kW * 0.5f - 0.8f, roof_under(kW * 0.5f) - 2.0f, kIn0}, {kW * 0.5f + 0.8f, roof_under(kW * 0.5f), kInZ1}, Oak);
}

// ---- Rooms on the ground floor ----------------------------------------------------------

void partitions(MicroModel& m) {
    const float h = kSlab0, door = 17.6f;
    box(m, {kIn0, 1.0f, 38.0f}, {kInX1, h, 39.6f}, Plaster);   // bedrooms | corridor
    box(m, {31.0f, 1.0f, kIn0}, {32.6f, h, 38.0f}, Plaster);   // bedroom | bedroom
    box(m, {kIn0, 1.0f, 68.0f}, {kInX1, h, 69.6f}, Plaster);   // corridor | hall
    box(m, {22.0f, 1.0f, 39.6f}, {23.6f, h, 68.0f}, Plaster);  // bathroom | corridor
    box(m, {kIn0, 1.0f, 112.0f}, {kInX1, h, 113.6f}, Plaster); // hall | master bedroom
    // Doorways.
    box(m, {24.0f, 1.0f, 38.0f}, {30.5f, door, 39.6f}, Empty);
    box(m, {34.0f, 1.0f, 38.0f}, {40.5f, door, 39.6f}, Empty);
    box(m, {30.0f, 1.0f, 68.0f}, {42.0f, door, 69.6f}, Empty);
    box(m, {22.0f, 1.0f, 56.0f}, {23.6f, door, 62.5f}, Empty);
    box(m, {14.0f, 1.0f, 112.0f}, {21.0f, door, 113.6f}, Empty);
}

// Table lamp standing at (x, y, z): ceramic base, fabric shade, bulb. Returns the light.
HouseLamp table_lamp(MicroModel& m, float x, float y, float z, float scale = 1.0f) {
    cylinder_y(m, x, z, 0.55f * scale, y, y + 2.0f * scale, Ceramic);
    const float r = 1.3f * scale, y0 = y + 1.8f * scale, y1 = y + 3.6f * scale;
    m.paint({x - r, y0, z - r}, {x + r, y1, z + r}, [=](Vec3 p) -> uint8_t {
        const float d = std::hypot(p.x - x, p.z - z);
        return (p.y >= y0 && p.y <= y1 && d <= r && d >= r - 0.15f) ? uint8_t(LampShade) : kSkip;
    });
    sphere(m, {x, y + 2.5f * scale, z}, 0.35f * scale, LampGlow);
    return {{x, y + 2.5f * scale, z}, Vec3{1.0f, 0.72f, 0.42f} * 140.0f};
}

// Bed with its head at z0: oak frame and headboard, mattress, duvet with a throw, pillows.
void bed(MicroModel& m, float x0, float x1, float z0, float z1) {
    box(m, {x0 - 0.4f, 1.0f, z0}, {x1 + 0.4f, 3.6f, z1}, Oak);
    box(m, {x0 - 0.4f, 1.0f, z0}, {x1 + 0.4f, 9.0f, z0 + 0.9f}, Oak);
    rounded_box(m, {x0, 3.6f, z0 + 1.0f}, {x1, 5.7f, z1 - 0.2f}, 0.5f, FabricLight);
    rounded_box(m, {x0 - 0.2f, 5.0f, z0 + 7.0f}, {x1 + 0.2f, 5.9f, z1}, 0.3f, FabricLight);    // duvet
    rounded_box(m, {x0 - 0.3f, 5.1f, z1 - 4.5f}, {x1 + 0.3f, 6.1f, z1 - 1.5f}, 0.3f, FabricAccent); // throw
    const float w = x1 - x0;
    if (w > 10.0f) {
        rounded_box(m, {x0 + 0.8f, 5.6f, z0 + 1.4f}, {x0 + w * 0.5f - 0.4f, 7.0f, z0 + 4.4f}, 0.5f, FabricLight);
        rounded_box(m, {x0 + w * 0.5f + 0.4f, 5.6f, z0 + 1.4f}, {x1 - 0.8f, 7.0f, z0 + 4.4f}, 0.5f, FabricLight);
    } else {
        rounded_box(m, {x0 + 0.8f, 5.6f, z0 + 1.4f}, {x1 - 0.8f, 7.0f, z0 + 4.4f}, 0.5f, FabricLight);
    }
}

void rug(MicroModel& m, float x0, float x1, float z0, float z1, float y) {
    box(m, {x0, y, z0}, {x1, y + 0.15f, z1}, Rug);
}

// A chair at (x, z) on a floor at height y, facing f = (fx, fz) (one of the four axes).
void chair(MicroModel& m, float x, float y, float z, float fx, float fz) {
    const float s = 1.8f;
    box(m, {x - s, y + 3.1f, z - s}, {x + s, y + 3.6f, z + s}, Oak);
    for (const float dx : {-1.4f, 1.4f})
        for (const float dz : {-1.4f, 1.4f})
            capsule(m, {x + dx, y, z + dz}, {x + dx, y + 3.1f, z + dz}, 0.17f, BlackTrim);
    // Backrest on the side away from the table.
    const float bx = x - fx * 1.6f, bz = z - fz * 1.6f;
    const float hx = fx != 0.0f ? 0.25f : s, hz = fz != 0.0f ? 0.25f : s;
    box(m, {bx - hx, y + 5.0f, bz - hz}, {bx + hx, y + 7.0f, bz + hz}, Oak);
    capsule(m, {bx - (hx > 1.0f ? 1.4f : 0.0f), y + 3.6f, bz - (hz > 1.0f ? 1.4f : 0.0f)},
            {bx - (hx > 1.0f ? 1.4f : 0.0f), y + 5.0f, bz - (hz > 1.0f ? 1.4f : 0.0f)}, 0.17f, BlackTrim);
    capsule(m, {bx + (hx > 1.0f ? 1.4f : 0.0f), y + 3.6f, bz + (hz > 1.0f ? 1.4f : 0.0f)},
            {bx + (hx > 1.0f ? 1.4f : 0.0f), y + 5.0f, bz + (hz > 1.0f ? 1.4f : 0.0f)}, 0.17f, BlackTrim);
}

// Doors and drawers: oak or painted fronts with thin dark gaps every `width` along an axis.
void cabinet(MicroModel& m, Vec3 a, Vec3 b, uint8_t mat, bool along_z, float width) {
    m.paint(a, b, [=](Vec3 p) -> uint8_t {
        if (!in_box(p, a, b)) return kSkip;
        const float u = along_z ? p.z - a.z : p.x - a.x;
        return fract(u / width) < 0.035f ? uint8_t(BlackTrim) : mat;
    });
}

void ground_floor(MicroModel& m, std::vector<HouseLamp>& lamps) {
    // Bedroom 1 (north-west): double bed, bedside tables, lamp, rug.
    rug(m, 7.0f, 27.0f, 14.0f, 31.0f, 1.0f);
    bed(m, 10.0f, 22.8f, kIn0, 19.0f);
    box(m, {6.0f, 1.0f, kIn0}, {9.2f, 5.0f, 6.5f}, Oak);
    box(m, {23.6f, 1.0f, kIn0}, {26.8f, 5.0f, 6.5f}, Oak);
    lamps.push_back(table_lamp(m, 7.6f, 5.0f, 4.8f));

    // Bedroom 2 (north-east): single bed, desk with a chair and a lamp.
    bed(m, 51.0f, 58.2f, kIn0, 19.0f);
    box(m, {35.0f, 5.6f, kIn0}, {47.0f, 6.0f, 7.5f}, Oak);
    box(m, {35.0f, 1.0f, kIn0}, {35.6f, 5.6f, 7.5f}, Oak);
    box(m, {46.4f, 1.0f, kIn0}, {47.0f, 5.6f, 7.5f}, Oak);
    chair(m, 41.0f, 1.0f, 10.5f, 0.0f, -1.0f);
    lamps.push_back(table_lamp(m, 44.5f, 6.0f, 5.0f, 0.9f));
    rug(m, 36.0f, 58.0f, 20.0f, 34.0f, 1.0f);

    // Bathroom: tiled floor, bath, vanity with a basin and mirror, toilet.
    box(m, {kIn0, 1.0f, 39.6f}, {22.0f, 1.12f, 68.0f}, Worktop);
    m.paint({3.5f, 1.0f, 41.0f}, {10.0f, 5.5f, 55.0f}, [](Vec3 p) -> uint8_t {
        if (!in_rounded_box(p, {3.5f, 1.0f, 41.0f}, {10.0f, 5.5f, 55.0f}, 0.6f)) return kSkip;
        return in_rounded_box(p, {4.1f, 2.0f, 41.6f}, {9.4f, 6.0f, 54.4f}, 0.8f) ? uint8_t(Empty) : uint8_t(Ceramic);
    });
    cabinet(m, {kIn0, 1.0f, 57.5f}, {7.5f, 6.8f, 64.5f}, Oak, true, 3.5f);
    rounded_box(m, {3.2f, 6.8f, 58.0f}, {7.3f, 7.4f, 64.0f}, 0.25f, Ceramic);
    box(m, {kIn0, 9.0f, 58.5f}, {3.15f, 15.0f, 63.5f}, Metal);
    rounded_box(m, {3.0f, 1.0f, 64.6f}, {7.0f, 4.6f, 67.4f}, 0.8f, Ceramic);
    box(m, {3.0f, 4.6f, 64.6f}, {4.0f, 8.0f, 67.4f}, Ceramic);

    // Corridor with built-in cupboards.
    cabinet(m, {56.5f, 1.0f, 41.0f}, {kInX1, 20.5f, 66.5f}, Oak, true, 4.25f);

    // Hall: console table under a mirror, rug, a globe pendant.
    box(m, {kIn0, 7.0f, 78.0f}, {7.0f, 7.5f, 92.0f}, Oak);
    for (const float z : {78.5f, 91.5f}) box(m, {kIn0, 1.0f, z - 0.3f}, {6.6f, 7.0f, z + 0.3f}, Oak);
    rounded_box(m, {kIn0, 9.5f, 80.0f}, {3.2f, 17.0f, 90.0f}, 0.4f, Metal);
    sphere(m, {10.0f, 9.2f, 85.0f}, 1.1f, Ceramic);
    rug(m, 10.0f, 40.0f, 78.0f, 100.0f, 1.0f);
    capsule(m, {25.0f, kSlab0, 90.0f}, {25.0f, 19.4f, 90.0f}, 0.08f, Metal);
    sphere(m, {25.0f, 18.2f, 90.0f}, 1.3f, LampShade);
    lamps.push_back({{25.0f, 16.5f, 90.0f}, Vec3{1.0f, 0.75f, 0.45f} * 160.0f});

    // Master bedroom (south): king-size bed, bedside lamps, wardrobe, armchair by the glass.
    rug(m, 18.0f, 46.0f, 124.0f, 145.0f, 1.0f);
    bed(m, 24.6f, 39.0f, 113.6f, 129.6f);
    box(m, {20.0f, 1.0f, 113.6f}, {23.6f, 5.0f, 117.6f}, Oak);
    box(m, {40.0f, 1.0f, 113.6f}, {43.6f, 5.0f, 117.6f}, Oak);
    lamps.push_back(table_lamp(m, 21.8f, 5.0f, 115.6f));
    lamps.push_back(table_lamp(m, 41.8f, 5.0f, 115.6f));
    cabinet(m, {kIn0, 1.0f, 131.0f}, {8.5f, 19.5f, 152.0f}, Oak, true, 5.25f);
    rounded_box(m, {46.0f, 1.0f, 146.0f}, {53.0f, 4.4f, 153.0f}, 0.6f, FabricAccent);
    rounded_box(m, {46.0f, 1.0f, 151.4f}, {53.0f, 8.0f, 153.0f}, 0.6f, FabricAccent);
}

// ---- Open-plan first floor --------------------------------------------------------------

void stairs(MicroModel& m) {
    // Straight oak stair along the east wall, 16 open treads (rise 18 cm, going 25 cm). It starts
    // in the hall near the master bedroom and climbs north to the first floor.
    const int n = 16;
    const float rise = (kFirst - 1.0f) / float(n);
    for (int i = 0; i < n; ++i) {
        const float top = 1.0f + rise * float(i + 1), z = 100.0f - 2.0f * float(i);
        box(m, {49.0f, top - 0.45f, z}, {kInX1, top, z + 2.3f}, Oak);
    }
    capsule(m, {48.8f, 0.6f, 102.3f}, {48.8f, kFirst - 0.4f, 70.0f}, 0.6f, Oak);    // stringer
    capsule(m, {48.8f, 9.0f, 102.3f}, {48.8f, kFirst + 8.0f, 70.0f}, 0.25f, Oak);   // handrail
    for (int i = 0; i < n; i += 3) {
        const float z = 101.2f - 2.0f * float(i);
        capsule(m, {48.8f, 1.0f + rise * float(i + 1), z}, {48.8f, 9.0f + rise * float(i + 1), z}, 0.15f, Oak);
    }
    // Glass balustrade round the opening upstairs, with an oak handrail; the stair arrives at
    // its north end.
    box(m, {47.6f, kFirst, 70.0f}, {47.9f, kFirst + 8.0f, 106.0f}, ClearGlass);
    box(m, {47.3f, kFirst + 8.0f, 70.0f}, {48.2f, kFirst + 8.5f, 106.0f}, Oak);
    box(m, {47.6f, kFirst, 105.7f}, {kInX1, kFirst + 8.0f, 106.0f}, ClearGlass);
    box(m, {47.3f, kFirst + 8.0f, 105.4f}, {kInX1, kFirst + 8.5f, 106.3f}, Oak);
}

// Pendant: a long cord from the roof, a black dome shade and a bulb. Returns the light.
HouseLamp pendant(MicroModel& m, float x, float y, float z) {
    capsule(m, {x, roof_under(x) - 0.3f, z}, {x, y + 1.6f, z}, 0.08f, Metal);
    m.paint({x - 1.8f, y, z - 1.8f}, {x + 1.8f, y + 1.9f, z + 1.8f}, [=](Vec3 p) -> uint8_t {
        const float d = std::sqrt((p.x - x) * (p.x - x) + (p.y - y) * (p.y - y) + (p.z - z) * (p.z - z));
        return (p.y >= y && d <= 1.8f && d >= 1.55f) ? uint8_t(BlackTrim) : kSkip;
    });
    sphere(m, {x, y + 0.1f, z}, 0.45f, LampGlow);
    return {{x, y - 0.9f, z}, Vec3{1.0f, 0.74f, 0.44f} * 120.0f};
}

void kitchen(MicroModel& m, std::vector<HouseLamp>& lamps) {
    const float f = kFirst;
    // Base units along the north wall, with a toe kick, door gaps and handles.
    m.paint({8.0f, f, kIn0}, {56.0f, f + 7.2f, 8.2f}, [=](Vec3 p) -> uint8_t {
        if (p.y < f + 0.8f && p.z > 7.4f) return Empty;
        return (p.z > 7.9f && fract((p.x - 8.0f) / 4.8f) < 0.04f) ? uint8_t(BlackTrim) : uint8_t(KitchenUnit);
    });
    for (float x = 10.4f; x < 56.0f; x += 4.8f) box(m, {x - 0.8f, f + 6.2f, 8.2f}, {x + 0.8f, f + 6.45f, 8.5f}, Metal);
    box(m, {7.8f, f + 7.2f, kIn0}, {56.2f, f + 7.8f, 8.6f}, Worktop);
    // Sink with a tap, and a black glass hob.
    box(m, {26.0f, f + 5.9f, 4.0f}, {32.0f, f + 7.8f, 7.4f}, Metal);
    box(m, {26.25f, f + 6.15f, 4.25f}, {31.75f, f + 7.8f, 7.15f}, Empty);
    capsule(m, {29.0f, f + 7.8f, 3.6f}, {29.0f, f + 10.5f, 3.6f}, 0.2f, Metal);
    capsule(m, {29.0f, f + 10.5f, 3.6f}, {29.0f, f + 10.5f, 5.6f}, 0.2f, Metal);
    box(m, {40.0f, f + 7.8f, 3.6f}, {46.0f, f + 7.92f, 7.6f}, BlackTrim);
    // Tall units on the west side, open shelves with jars on the north wall.
    cabinet(m, {kIn0, f, 8.0f}, {8.0f, f + 12.0f, 30.0f}, KitchenUnit, true, 5.5f);
    for (const float y : {f + 13.5f, f + 17.0f}) {
        box(m, {12.0f, y, kIn0}, {24.0f, y + 0.4f, 5.6f}, Oak);
        for (float x = 13.0f; x < 23.5f; x += 2.2f) cylinder_y(m, x, 4.4f, 0.7f, y + 0.4f, y + 2.2f, Ceramic);
    }
    // Island with an overhanging worktop and three stools.
    cabinet(m, {20.0f, f, 18.0f}, {44.0f, f + 7.2f, 26.0f}, KitchenUnit, false, 4.8f);
    box(m, {19.4f, f + 7.2f, 17.4f}, {44.6f, f + 7.8f, 29.0f}, Worktop);
    for (const float x : {24.0f, 32.0f, 40.0f}) {
        cylinder_y(m, x, 31.5f, 1.4f, f + 4.4f, f + 5.0f, Oak);
        for (const float dx : {-0.9f, 0.9f})
            for (const float dz : {-0.9f, 0.9f})
                capsule(m, {x + dx * 1.2f, f, 31.5f + dz * 1.2f}, {x + dx * 0.7f, f + 4.4f, 31.5f + dz * 0.7f}, 0.15f, BlackTrim);
    }
    pendant(m, 24.0f, f + 15.5f, 22.0f);
    lamps.push_back(pendant(m, 32.0f, f + 15.5f, 22.0f));
    pendant(m, 40.0f, f + 15.5f, 22.0f);
}

void dining(MicroModel& m, std::vector<HouseLamp>& lamps) {
    const float f = kFirst;
    // Oak table, 2.4 x 1.0 m, for eight.
    box(m, {28.0f, f + 5.2f, 62.0f}, {36.0f, f + 5.8f, 81.0f}, Oak);
    for (const float x : {28.8f, 35.2f})
        for (const float z : {62.8f, 80.2f}) box(m, {x - 0.35f, f, z - 0.35f}, {x + 0.35f, f + 5.2f, z + 0.35f}, Oak);
    for (const float z : {65.0f, 71.5f, 78.0f}) {
        chair(m, 25.0f, f, z, 1.0f, 0.0f);
        chair(m, 39.0f, f, z, -1.0f, 0.0f);
    }
    chair(m, 32.0f, f, 59.0f, 0.0f, 1.0f);
    chair(m, 32.0f, f, 84.0f, 0.0f, -1.0f);
    // Three opal glass globes over the table.
    for (const float z : {65.5f, 71.5f, 77.5f}) {
        capsule(m, {32.0f, roof_under(32.0f) - 0.3f, z}, {32.0f, f + 14.3f, z}, 0.08f, Metal);
        sphere(m, {32.0f, f + 13.0f, z}, 1.3f, LampShade);
    }
    lamps.push_back({{32.0f, f + 11.0f, 71.5f}, Vec3{1.0f, 0.76f, 0.48f} * 260.0f});
    // Sideboard with a vase of branches.
    cabinet(m, {kIn0, f, 58.0f}, {7.5f, f + 6.0f, 86.0f}, Oak, true, 7.0f);
    cylinder_y(m, 5.2f, 64.0f, 0.9f, f + 6.0f, f + 9.0f, Ceramic);
    sphere(m, {5.2f, f + 11.0f, 64.0f}, 2.0f, Leaves);
}

void living(MicroModel& m, std::vector<HouseLamp>& lamps) {
    const float f = kFirst;
    rug(m, 14.0f, 44.0f, 116.0f, 146.0f, f);

    // Wood stove on a stone hearth against the west wall, its flue up through the roof, logs.
    box(m, {kIn0, f, 123.0f}, {12.0f, f + 0.4f, 136.0f}, Worktop);
    rounded_box(m, {3.4f, f + 0.4f, 126.0f}, {8.4f, f + 6.4f, 133.0f}, 0.3f, BlackTrim);
    box(m, {8.3f, f + 1.6f, 127.5f}, {8.5f, f + 4.6f, 131.5f}, FireGlow);
    const float flue_top = roof_under(5.9f) + kRoofT + 4.0f;
    cylinder_y(m, 5.9f, 129.5f, 0.65f, f + 6.4f, flue_top, BlackTrim);
    cylinder_y(m, 5.9f, 129.5f, 1.1f, flue_top, flue_top + 0.4f, BlackTrim);   // rain cap
    cylinder_y(m, 5.9f, 129.5f, 0.2f, flue_top - 0.6f, flue_top, Empty);
    for (int i = 0; i < 5; ++i)
        cylinder_z(m, 4.6f + 1.1f * float(i % 3), f + 0.9f + 1.0f * float(i / 3), 0.5f, 137.0f, 141.5f, Wood);

    // L-shaped sofa facing the stove, with cushions; a side table with a lamp.
    rounded_box(m, {30.0f, f + 0.4f, 118.0f}, {37.4f, f + 3.4f, 142.0f}, 0.5f, Fabric);   // seat
    rounded_box(m, {23.0f, f + 0.4f, 135.0f}, {30.4f, f + 3.4f, 142.0f}, 0.5f, Fabric);   // chaise
    rounded_box(m, {37.0f, f + 0.4f, 118.0f}, {39.6f, f + 6.8f, 142.0f}, 0.6f, Fabric);   // back
    rounded_box(m, {30.0f, f + 0.4f, 117.4f}, {39.6f, f + 4.8f, 119.8f}, 0.6f, Fabric);   // arm
    rounded_box(m, {23.0f, f + 0.4f, 140.4f}, {39.6f, f + 4.8f, 142.8f}, 0.6f, Fabric);   // arm and back
    rounded_box(m, {35.8f, f + 3.2f, 121.0f}, {37.4f, f + 5.8f, 124.0f}, 0.5f, FabricAccent);
    rounded_box(m, {35.8f, f + 3.2f, 134.5f}, {37.4f, f + 5.8f, 137.5f}, 0.5f, FabricAccent);
    for (const float x : {30.5f, 39.0f})
        for (const float z : {118.0f, 142.0f}) box(m, {x - 0.3f, f, z - 0.3f}, {x + 0.3f, f + 0.4f, z + 0.3f}, BlackTrim);
    box(m, {30.5f, f, 113.5f}, {34.5f, f + 4.4f, 116.5f}, Oak);
    lamps.push_back(table_lamp(m, 32.5f, f + 4.4f, 115.0f));

    // Coffee table with books and a bowl.
    box(m, {18.0f, f + 2.6f, 124.0f}, {26.0f, f + 3.1f, 136.0f}, Oak);
    for (const float x : {18.6f, 25.4f})
        for (const float z : {124.6f, 135.4f}) box(m, {x - 0.3f, f, z - 0.3f}, {x + 0.3f, f + 2.6f, z + 0.3f}, Oak);
    box(m, {19.0f, f + 3.1f, 126.0f}, {22.0f, f + 3.9f, 130.0f}, Books);
    m.paint({22.5f, f + 3.1f, 131.0f}, {25.5f, f + 4.4f, 134.0f}, [=](Vec3 p) -> uint8_t {
        const float d = std::sqrt((p.x - 24.0f) * (p.x - 24.0f) + (p.y - (f + 4.4f)) * (p.y - (f + 4.4f)) + (p.z - 132.5f) * (p.z - 132.5f));
        return (d <= 1.5f && d >= 1.3f && p.y <= f + 4.4f) ? uint8_t(Ceramic) : kSkip;
    });

    // Armchair by the glazed gable, and a floor lamp next to it.
    rounded_box(m, {12.0f, f, 144.0f}, {19.0f, f + 3.4f, 151.0f}, 0.6f, FabricAccent);
    rounded_box(m, {12.0f, f, 149.4f}, {19.0f, f + 7.0f, 151.6f}, 0.6f, FabricAccent);
    rounded_box(m, {11.4f, f, 144.0f}, {12.8f, f + 4.6f, 151.6f}, 0.5f, FabricAccent);
    rounded_box(m, {18.2f, f, 144.0f}, {19.6f, f + 4.6f, 151.6f}, 0.5f, FabricAccent);
    cylinder_y(m, 22.0f, 151.0f, 1.0f, f, f + 0.3f, BlackTrim);
    cylinder_y(m, 22.0f, 151.0f, 0.12f, f + 0.3f, f + 12.0f, Metal);
    m.paint({20.3f, f + 11.0f, 149.3f}, {23.7f, f + 13.6f, 152.7f}, [=](Vec3 p) -> uint8_t {
        const float d = std::hypot(p.x - 22.0f, p.z - 151.0f);
        return (d <= 1.7f && d >= 1.55f) ? uint8_t(LampShade) : kSkip;
    });
    sphere(m, {22.0f, f + 12.0f, 151.0f}, 0.4f, LampGlow);
    lamps.push_back({{22.0f, f + 12.0f, 151.0f}, Vec3{1.0f, 0.72f, 0.42f} * 170.0f});

    // Bookshelf on the east wall, full of books of different heights.
    const float bx0 = 57.0f, bz0 = 110.0f, bz1 = 126.0f, top = f + 9.0f;
    m.paint({bx0, f, bz0}, {kInX1, top, bz1}, [=](Vec3 p) -> uint8_t {
        if (p.z < bz0 + 0.4f || p.z > bz1 - 0.4f || p.y > top - 0.4f) return Oak;
        const float level = (p.y - f) / 2.6f;
        if (fract(level) < 0.14f) return Oak;
        const float shelf_y = f + std::floor(level) * 2.6f + 0.36f;
        const int spine = int(std::floor(p.z * 8.0f / 3.0f));
        const float h = 1.3f + 0.8f * fract(std::sin(float(spine) * 12.9898f + std::floor(level) * 78.233f) * 43758.5f);
        if (p.x > bx0 + 0.4f && p.y - shelf_y < h) return Books;
        return p.x > kInX1 - 0.3f ? uint8_t(Oak) : uint8_t(Empty);
    });

    // A big plant in a pot by the glass.
    cylinder_y(m, 55.0f, 150.0f, 1.4f, f, f + 3.0f, Ceramic);
    capsule(m, {55.0f, f + 3.0f, 150.0f}, {55.0f, f + 7.0f, 150.0f}, 0.2f, Wood);
    sphere(m, {55.0f, f + 7.5f, 150.0f}, 2.2f, Leaves);
    sphere(m, {54.0f, f + 9.6f, 151.0f}, 1.6f, Leaves);
    sphere(m, {56.3f, f + 8.8f, 148.8f}, 1.8f, Leaves);
}

} // namespace

House make_barn_house(Vec3 origin) {
    House h;
    h.origin = origin;
    h.model = MicroModel({-kOverhang - 0.5f, 0.0f, -kOverhang}, {kW + kOverhang + 0.5f, kEaves + kW * 0.5f + kRoofT + 8.0f, kL + kOverhang});
    MicroModel& m = h.model;
    outer_walls(m);
    floors(m);
    partitions(m);
    openings(m);
    roof(m);
    trusses(m);
    stairs(m);
    ground_floor(m, h.lamps);
    kitchen(m, h.lamps);
    dining(m, h.lamps);
    living(m, h.lamps);
    m.bake();
    return h;
}

MicroModel make_house_door() {
    // Oak door, 0.95 x 2.18 m and 9 cm thick, of vertical boards with a black lever handle on
    // both sides and a key plate. Model space: the hinge line is the y axis, the door runs
    // along +z (0 .. 7.6), its faces at x = -0.35 (outside) and x = +0.35 (inside).
    MicroModel m({-1.0f, 0.0f, -0.2f}, {1.0f, 17.6f, 7.8f});
    m.paint({-0.35f, 0.0f, 0.0f}, {0.35f, 17.4f, 7.6f}, [](Vec3 p) -> uint8_t {
        const float u = std::fmod(p.z, 1.52f);
        const bool groove = u < 0.08f && p.z > 0.2f && std::fabs(p.x) > 0.27f;
        return groove ? uint8_t(Empty) : uint8_t(Oak);
    });
    for (const float side : {-1.0f, 1.0f}) {
        const float x0 = side * 0.35f, x1 = side * 0.75f;
        box(m, {std::min(x0, x1), 7.6f, 6.5f}, {std::max(x0, x1), 9.8f, 6.9f}, BlackTrim);        // rose plate
        box(m, {std::min(x0, x1 + side * 0.1f), 8.7f, 5.2f}, {std::max(x0, x1 + side * 0.1f), 9.1f, 6.9f}, BlackTrim); // lever
        box(m, {std::min(x0, x0 + side * 0.15f), 6.6f, 6.55f}, {std::max(x0, x0 + side * 0.15f), 7.3f, 6.85f}, Metal); // key plate
    }
    m.bake();
    return m;
}

std::vector<HouseBed> house_beds(const House& house) {
    const Vec3 o = house.origin;
    return {{o.x + 10.0f, o.z + kIn0, o.x + 22.8f, o.z + 19.0f},
            {o.x + 51.0f, o.z + kIn0, o.x + 58.2f, o.z + 19.0f},
            {o.x + 24.6f, o.z + 113.6f, o.x + 39.0f, o.z + 129.6f}};
}

bool inside_house(const House& house, float x, float z) {
    return x >= house.origin.x && x < house.origin.x + kW && z >= house.origin.z && z < house.origin.z + kL;
}

void mark_house_footprint(World& world, const House& house) {
    const int x0 = int(std::floor(house.origin.x)), z0 = int(std::floor(house.origin.z));
    const int y0 = int(std::floor(house.origin.y));
    for (int y = y0; y < y0 + int(kEaves + kW * 0.5f + kRoofT); ++y)
        for (int z = z0; z < z0 + int(kL); ++z)
            for (int x = x0; x < x0 + int(kW); ++x) world.set(x, y, z, Blocker);
}

std::vector<SpotLight> house_lights(const House& house) {
    std::vector<SpotLight> out;
    for (const HouseLamp& l : house.lamps) {
        SpotLight s;
        s.position = house.origin + l.position;
        s.direction = Vec3{0.0f, -1.0f, 0.0f};
        s.intensity = l.intensity;
        s.cos_cone = -2.0f;   // shines all around
        s.range = 60.0f;
        s.pass = kPassGlass | kPassLamps;
        out.push_back(s);
    }
    return out;
}

bool HouseObject::trace(const Ray& ray, float max_t, Hit& hit) const {
    MicroModel::TraceHit th;
    const bool found = house_.model.trace(ray.origin - house_.origin, ray.dir, max_t, th, ray.pass);
    hit.crossed_glass = th.crossed_glass;
    if (!found) return false;
    hit.hit = true;
    hit.t = th.t;
    hit.material = th.material;
    hit.normal = th.normal;
    hit.x = th.mx;
    hit.y = th.my;
    hit.z = th.mz;
    return true;
}
