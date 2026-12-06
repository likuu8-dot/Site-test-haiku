#include "farm.h"

#include "crops.h"

#include "corn.h"
#include "wheat.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

uint32_t hash3(int x, int y, int z) {
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}
float hash01(int x, int y, int z) { return float(hash3(x, y, z) & 0xffffu) / 65535.0f; }

// Leafy volume: a ball of leaves, hollow inside (it cannot be seen), with gaps between clumps
// of leaves of about 25 cm, so light comes through in places.
void crown_ball(World& w, float cx, float cy, float cz, float r, uint8_t m, float density = 0.62f) {
    const int ri = int(std::ceil(r));
    const float shell = 4.0f;
    for (int y = int(cy) - ri; y <= int(cy) + ri; ++y)
        for (int z = int(cz) - ri; z <= int(cz) + ri; ++z)
            for (int x = int(cx) - ri; x <= int(cx) + ri; ++x) {
                const float dx = x + 0.5f - cx, dy = (y + 0.5f - cy) * 1.15f, dz = z + 0.5f - cz;
                const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
                const float edge = r * (0.88f + 0.24f * hash01(x >> 2, y >> 2, z >> 2));
                if (d > edge || d < edge - shell) continue;
                if (hash01(x >> 1, y >> 1, z >> 1) * 0.6f + hash01(x, y, z) * 0.4f > density) continue;
                if (w.get(x, y, z) == Empty) w.set(x, y, z, m);
            }
}

void cylinder(World& w, float cx, float cz, float r, int y0, int y1, uint8_t m) {
    const int ri = int(std::ceil(r));
    for (int y = y0; y <= y1; ++y)
        for (int z = int(cz) - ri; z <= int(cz) + ri; ++z)
            for (int x = int(cx) - ri; x <= int(cx) + ri; ++x) {
                const float dx = x + 0.5f - cx, dz = z + 0.5f - cz;
                if (dx * dx + dz * dz <= r * r) w.set(x, y, z, m);
            }
}

void rod(World& w, float x0, float y0, float z0, float x1, float y1, float z1, float r, uint8_t m) {
    const float len = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) + (z1 - z0) * (z1 - z0));
    const int n = std::max(1, int(len * 2.0f));
    const int ri = int(std::ceil(r));
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / float(n);
        const float cx = x0 + (x1 - x0) * t, cy = y0 + (y1 - y0) * t, cz = z0 + (z1 - z0) * t;
        for (int y = int(cy) - ri; y <= int(cy) + ri; ++y)
            for (int z = int(cz) - ri; z <= int(cz) + ri; ++z)
                for (int x = int(cx) - ri; x <= int(cx) + ri; ++x) {
                    const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, dz = z + 0.5f - cz;
                    if (dx * dx + dy * dy + dz * dz <= r * r + 0.3f) w.set(x, y, z, m);
                }
    }
}

// Oak, 9-13 m: a thick trunk that forks into branches, a wide crown of leaf clumps.
void oak(World& w, int x, int z, int trunk, float crown, uint32_t seed) {
    const float r = 2.4f + 0.04f * crown;
    cylinder(w, x + 0.5f, z + 0.5f, r + 0.8f, 1, 3, Wood); // root flare
    cylinder(w, x + 0.5f, z + 0.5f, r, 1, trunk, Wood);
    const float top = float(trunk) + crown * 0.9f;
    for (int i = 0; i < 5; ++i) {
        const float a = float(i) * 1.26f + float(seed % 7);
        const float bx = x + std::cos(a) * crown * 0.55f, bz = z + std::sin(a) * crown * 0.55f;
        const float by = float(trunk) + crown * (0.5f + 0.15f * float(i % 3));
        rod(w, x + 0.5f, float(trunk) - 2.0f, z + 0.5f, bx, by, bz, 1.3f, Wood);
        crown_ball(w, bx, by + 3.0f, bz, crown * 0.6f, Leaves);
    }
    crown_ball(w, x + 0.5f, top, z + 0.5f, crown * 0.75f, Leaves);
}

// Pine, 11-14 m: a straight trunk and whorls of branches that get shorter towards the top.
void pine(World& w, int x, int z, int h) {
    cylinder(w, x + 0.5f, z + 0.5f, 2.0f, 1, h, Wood);
    const int bottom = h / 4;
    for (int y = bottom; y <= h + 4; ++y) {
        const float t = float(y - bottom) / float(h + 4 - bottom);
        const float whorl = std::fmod(float(y), 7.0f) < 4.5f ? 1.0f : 0.72f;
        const float r = (22.0f * (1.0f - t) + 2.0f) * whorl;
        const int ri = int(std::ceil(r));
        for (int dz = -ri; dz <= ri; ++dz)
            for (int dx = -ri; dx <= ri; ++dx) {
                const float fx = dx + 0.5f, fz = dz + 0.5f;
                const float d = std::sqrt(fx * fx + fz * fz);
                const float edge = r * (0.85f + 0.3f * hash01((x + dx) >> 1, y >> 1, (z + dz) >> 1));
                if (d > edge || d < edge - 4.0f) continue;
                if (hash01(x + dx, y, z + dz) > 0.7f) continue;
                if (w.get(x + dx, y, z + dz) == Empty) w.set(x + dx, y, z + dz, PineLeaves);
            }
    }
}

// Birch, 9-11 m: a slim white trunk and a light, narrow crown.
void birch(World& w, int x, int z, int h) {
    cylinder(w, x + 0.5f, z + 0.5f, 1.3f, 1, h, Plank);
    for (int i = 0; i < 4; ++i) {
        const float a = float(i) * 1.57f + 0.4f;
        crown_ball(w, x + std::cos(a) * 6.0f, float(h) - 14.0f + 6.0f * float(i), z + std::sin(a) * 6.0f, 11.0f, Leaves, 0.55f);
    }
    crown_ball(w, x + 0.5f, float(h) + 2.0f, z + 0.5f, 10.0f, Leaves, 0.55f);
}

// Rectangles reserved for buildings, roads, fields and the pond. Trees avoid them.
struct Zone {
    int x0, z0, x1, z1;
};
const Zone kReserved[] = {
    {440, 0, 500, 300},    // road
    {300, 300, 500, 420},  // yard
    {300, 420, 536, 650},  // grain bins and their drive
    {140, 160, 300, 340},  // barn
    {540, 40, 650, 240},   // house
    {484, 145, 560, 175},  // path to the house
    {110, 430, 258, 610},  // wheat field
    {526, 410, 994, 942},  // corn field
    {100, 640, 310, 890},  // pasture
    {320, 710, 460, 850},  // pond
};

bool reserved(int x, int z, int margin) {
    for (const CropFieldDef& f : kCropFields)
        if (x >= f.x0 - margin && x <= f.x1 + margin && z >= f.z0 - margin && z <= f.z1 + margin) return true;
    for (const Zone& r : kReserved)
        if (x >= r.x0 - margin && x <= r.x1 + margin && z >= r.z0 - margin && z <= r.z1 + margin)
            return true;
    return false;
}

} // namespace

World make_farm_world() {
    World w(kWorldX, kWorldY, kWorldZ);
    w.fill_box(0, 0, 0, kWorldX - 1, 0, kWorldZ - 1, Grass);

    // Roads, yard and paths.
    w.fill_box(452, 0, 0, 484, 0, 300, Gravel);
    w.fill_box(300, 0, 300, 500, 0, 420, Gravel);
    w.fill_box(410, 0, 420, 535, 0, 640, Gravel);
    w.fill_box(484, 0, 152, 560, 0, 168, Dirt);
    w.fill_box(270, 0, 220, 300, 0, 280, Gravel); // apron in front of the barn door

    // Vegetable and fruit fields (crops.cpp).
    prepare_crop_ground(w);

    // Pond with a sand rim.
    const float pcx = 390.0f, pcz = 780.0f;
    for (int z = 700; z < 860; ++z)
        for (int x = 310; x < 470; ++x) {
            const float dx = x + 0.5f - pcx, dz = (z + 0.5f - pcz) * 1.2f;
            const float d2 = dx * dx + dz * dz;
            if (d2 <= 56.0f * 56.0f) w.set(x, 0, z, Water);
            else if (d2 <= 62.0f * 62.0f) w.set(x, 0, z, Sand);
        }

    // Ploughed soil of the wheat field. The plants are micro-voxels (wheat.cpp).
    w.fill_box(kFieldX0, 0, kFieldZ0, kFieldX1 - 1, 0, kFieldZ1 - 1, Dirt);

    // Barn: 15 x 20 m, red boarded walls 4.5 m high, a big sliding door to the yard, white trim
    // and a 35 degree gable roof with its ridge along the barn.
    const int bx0 = 150, bx1 = 269, bz0 = 170, bz1 = 329, wall = 36;
    w.fill_box(bx0, 1, bz0, bx1, wall, bz1, BarnRed);
    w.fill_box(bx0 + 1, 1, bz0 + 1, bx1 - 1, wall, bz1 - 1, Empty);           // hollow inside
    w.fill_box(bx0, 1, bz0, bx1, 2, bz1, Concrete);                            // plinth
    w.fill_box(bx0 + 1, 1, bz0 + 1, bx1 - 1, 2, bz1 - 1, Empty);
    w.fill_box(bx1, 1, 222, bx1, 32, 278, Wood);                               // sliding door
    w.fill_box(bx1, 33, 220, bx1, 33, 280, Plank);
    w.fill_box(bx1, 1, 249, bx1, 32, 250, Plank);                              // door seam
    for (int z = bz0 + 20; z < bz1 - 10; z += 40) w.fill_box(bx0, 22, z, bx0, 28, z + 10, Glass);
    for (int z = bz0; z <= bz1; z += 40) w.fill_box(bx0, wall - 1, z, bx1, wall, z + 1, Plank);
    const int half = (bx1 - bx0 + 1) / 2;
    for (int k = 0; k <= half + 2; ++k) {
        const int y = wall + 1 + k * 7 / 10;
        const int xa = bx0 - 3 + k, xb = bx1 + 3 - k;
        if (xa > xb) break;
        w.fill_box(xa, y, bz0 - 3, std::min(xa + 1, xb), y + 1, bz1 + 3, Roof);
        w.fill_box(std::max(xb - 1, xa), y, bz0 - 3, xb, y + 1, bz1 + 3, Roof);
        if (xa + 2 <= xb - 2) { // gable ends
            w.fill_box(xa + 2, y, bz0, xb - 2, y + 1, bz0, BarnRed);
            w.fill_box(xa + 2, y, bz1, xb - 2, y + 1, bz1, BarnRed);
        }
    }

    // Pasture fence: posts every 2 m, 1.3 m high, two rails.
    const int fx0 = 110, fx1 = 300, fz0 = 650, fz1 = 880;
    for (int x = fx0; x <= fx1; x += 16) {
        w.fill_box(x, 1, fz0, x + 1, 10, fz0 + 1, Wood);
        w.fill_box(x, 1, fz1, x + 1, 10, fz1 + 1, Wood);
    }
    for (int z = fz0; z <= fz1; z += 16) {
        w.fill_box(fx0, 1, z, fx0 + 1, 10, z + 1, Wood);
        w.fill_box(fx1, 1, z, fx1 + 1, 10, z + 1, Wood);
    }
    for (const int y : {5, 9}) {
        w.fill_box(fx0, y, fz0, fx1, y, fz0, Wood);
        w.fill_box(fx0, y, fz1, fx1, y, fz1, Wood);
        w.fill_box(fx0, y, fz0, fx0, y, fz1, Wood);
        w.fill_box(fx1, y, fz0, fx1, y, fz1, Wood);
    }

    // Round bales of hay by the barn: 1.5 m across, 1.2 m wide.
    for (int i = 0; i < 4; ++i) {
        const float cz = 186.0f + 14.0f * float(i);
        for (int x = 280; x < 290; ++x)
            for (int y = 1; y <= 12; ++y)
                for (int z = int(cz) - 6; z <= int(cz) + 6; ++z) {
                    const float dy = y + 0.5f - 7.0f, dz = z + 0.5f - cz;
                    if (dy * dy + dz * dz <= 36.0f) w.set(x, y, z, Hay);
                }
    }

    // Deterministic random numbers for the scattered details.
    uint32_t seed = 987654u;
    auto rnd = [&seed](uint32_t mod) {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) % mod;
    };

    // Trees: a forest belt around the farm, and some trees inside it.
    std::vector<std::pair<int, int>> planted;
    int edge_trees = 0, inner_trees = 0;
    for (int attempt = 0; attempt < 40000 && edge_trees + inner_trees < 110; ++attempt) {
        const int x = 30 + int(rnd(kWorldX - 60));
        const int z = 30 + int(rnd(kWorldZ - 60));
        const bool edge = x < 100 || x > kWorldX - 70 || z < 60 || z > kWorldZ - 60;
        if (edge && edge_trees >= 90) continue;
        if (!edge && inner_trees >= 20) continue;
        if (reserved(x, z, 26)) continue;
        bool too_close = false;
        for (const auto& p : planted)
            if ((p.first - x) * (p.first - x) + (p.second - z) * (p.second - z) < 44 * 44) {
                too_close = true;
                break;
            }
        if (too_close) continue;
        planted.emplace_back(x, z);
        if (edge) ++edge_trees;
        else ++inner_trees;

        const uint32_t kind = rnd(10);
        if (kind < 4) oak(w, x, z, 26 + int(rnd(12)), 26.0f + float(rnd(8)), seed);
        else if (kind < 8) pine(w, x, z, 88 + int(rnd(24)));
        else birch(w, x, z, 70 + int(rnd(16)));
    }

    // Bushes (0.6-0.9 m) and boulders.
    for (int i = 0; i < 260; ++i) {
        const int x = 20 + int(rnd(kWorldX - 40));
        const int z = 20 + int(rnd(kWorldZ - 40));
        if (reserved(x, z, 6)) continue;
        if (rnd(4) == 0) {
            const int r = 3 + int(rnd(3));
            for (int y = 1; y <= r + 1; ++y)
                for (int dz = -r; dz <= r; ++dz)
                    for (int dx = -r; dx <= r; ++dx)
                        if (dx * dx + dz * dz + (y - 1) * (y - 1) * 2 <= r * r) w.set(x + dx, y, z + dz, Stone);
        } else {
            crown_ball(w, x + 0.5f, 4.0f, z + 0.5f, 5.0f + float(rnd(3)), Leaves, 0.8f);
        }
    }

    // Tall grass (12-37 cm) scattered over the open grass, and reeds round the pond.
    // It grows in patches: where it is long, most bricks hold blades.
    for (int i = 0; i < 400000; ++i) {
        const int x = int(rnd(kWorldX));
        const int z = int(rnd(kWorldZ));
        if (w.get(x, 0, z) != Grass || w.get(x, 1, z) != Empty) continue;
        const float patch = 0.6f * hash01(x >> 4, 1, z >> 4) + 0.4f * hash01(x >> 3, 2, z >> 3);
        if (patch < 0.5f) continue;
        w.fill_box(x, 1, z, x, patch > 0.75f && rnd(2) == 0 ? 2 : 1, z, TallGrass);
    }
    for (int i = 0; i < 1500; ++i) {
        const int x = 320 + int(rnd(140));
        const int z = 710 + int(rnd(140));
        if (w.get(x, 0, z) == Sand && w.get(x, 1, z) == Empty) w.fill_box(x, 1, z, x, 8 + int(rnd(8)), z, TallGrass);
    }

    // Wildflowers.
    for (int i = 0; i < 8000; ++i) {
        const int x = int(rnd(kWorldX));
        const int z = int(rnd(kWorldZ));
        if (w.get(x, 0, z) != Grass || w.get(x, 1, z) != Empty) continue;
        const uint8_t colours[3] = {FlowerPink, FlowerYellow, FlowerWhite};
        w.set(x, 1, z, colours[i % 3]);
    }

    // A hay meadow by the yard, west of the house: thick grass 25-50 cm high with some
    // wildflowers, left long for mowing with the scythe.
    for (int z = kHayZ0; z < kHayZ1; ++z)
        for (int x = kHayX0; x < kHayX1; ++x) {
            if (w.get(x, 0, z) != Grass) continue;
            const uint8_t a = w.get(x, 1, z);
            if (a != Empty && a != TallGrass && a != FlowerPink && a != FlowerYellow && a != FlowerWhite) continue;
            if (w.get(x, 2, z) != Empty && w.get(x, 2, z) != TallGrass) continue;
            const uint32_t r = uint32_t(rnd(1000));
            if (r < 40) {
                const uint8_t colours[3] = {FlowerPink, FlowerYellow, FlowerWhite};
                w.set(x, 1, z, colours[r % 3]);
                continue;
            }
            w.set(x, 1, z, TallGrass);
            if (r < 800) w.set(x, 2, z, TallGrass);
            if (r < 300 && w.get(x, 3, z) == Empty) w.set(x, 3, z, TallGrass);
        }

    // The volumes of the two fields: wheat (with room to bend in the wind) and corn.
    mark_wheat_volume(w);
    w.fill_box(kCornX0, 0, kCornZ0, kCornX1 - 1, 0, kCornZ1 - 1, Dirt);
    for (int y = 1; y < kCornTop; ++y)
        for (int z = kCornZ0; z < kCornZ1; ++z)
            for (int x = kCornX0; x < kCornX1; ++x) w.set(x, y, z, Corn);
    return w;
}
