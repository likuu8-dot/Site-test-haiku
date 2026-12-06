#include "farm.h"

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace {

// Filled sphere, centre (cx, cy, cz) in brick units.
void sphere(World& w, float cx, float cy, float cz, float r, uint8_t m) {
    const int ri = int(std::ceil(r));
    for (int z = int(cz) - ri; z <= int(cz) + ri; ++z)
        for (int y = int(cy) - ri; y <= int(cy) + ri; ++y)
            for (int x = int(cx) - ri; x <= int(cx) + ri; ++x) {
                const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, dz = z + 0.5f - cz;
                if (dx * dx + dy * dy + dz * dz <= r * r) w.set(x, y, z, m);
            }
}

// Filled vertical cylinder from y0 to y1 (inclusive).
void cylinder(World& w, float cx, float cz, float r, int y0, int y1, uint8_t m) {
    const int ri = int(std::ceil(r));
    for (int y = y0; y <= y1; ++y)
        for (int z = int(cz) - ri; z <= int(cz) + ri; ++z)
            for (int x = int(cx) - ri; x <= int(cx) + ri; ++x) {
                const float dx = x + 0.5f - cx, dz = z + 0.5f - cz;
                if (dx * dx + dz * dz <= r * r) w.set(x, y, z, m);
            }
}

// Gable roof with its ridge along x: each layer is one brick smaller on both z sides.
void gable_roof_ridge_x(World& w, int x0, int x1, int z0, int z1, int y0, uint8_t m) {
    for (int k = 0; z0 + k <= z1 - k; ++k)
        w.fill_box(x0, y0 + k, z0 + k, x1, y0 + k, z1 - k, m);
}

// Round oak: straight trunk and a round crown.
void oak(World& w, int x, int z, int h, float crown) {
    w.fill_box(x - 1, 1, z - 1, x + 1, h, z + 1, Wood);
    sphere(w, x + 0.5f, h + crown * 0.5f, z + 0.5f, crown, Leaves);
}

// Pine: a thin trunk and layers of leaves that get smaller towards the top.
void pine(World& w, int x, int z, int h) {
    w.fill_box(x - 1, 1, z - 1, x, h + 4, z, Wood);
    const int bottom = h - 14, top = h + 16;
    for (int y = bottom; y <= top; ++y) {
        const float t = float(y - bottom) / float(top - bottom);
        const float r = 9.5f * (1.0f - t) + 1.0f;
        for (int dz = -11; dz <= 11; ++dz)
            for (int dx = -11; dx <= 11; ++dx) {
                const float fx = dx + 0.5f, fz = dz + 0.5f;
                if (fx * fx + fz * fz <= r * r) w.set(x + dx, y, z + dz, PineLeaves);
            }
    }
}

// Birch: white trunk and a small, light crown.
void birch(World& w, int x, int z, int h) {
    w.fill_box(x - 1, 1, z - 1, x, h, z, Plank);
    sphere(w, x + 0.5f, h + 3.0f, z + 0.5f, 6.5f, Leaves);
    sphere(w, x - 2.5f, h + 1.0f, z + 1.5f, 4.0f, Leaves);
    sphere(w, x + 3.5f, h + 1.0f, z - 1.5f, 4.0f, Leaves);
}

// Rectangles reserved for buildings, the yard, the field and the pond. Trees avoid them.
struct Zone {
    int x0, z0, x1, z1;
};
const Zone kReserved[] = {
    {50, 50, 150, 150},   // barn and silo
    {230, 50, 300, 110},  // cottage
    {210, 190, 370, 350}, // wheat field
    {15, 195, 130, 310},  // pasture
    {15, 300, 115, 383},  // pond
    {175, 10, 202, 260},  // dirt path
    {35, 140, 170, 180},  // hay and yard
    {140, 185, 200, 265}, // tractor yard
};

bool reserved(int x, int z, int margin) {
    for (const Zone& r : kReserved)
        if (x >= r.x0 - margin && x <= r.x1 + margin && z >= r.z0 - margin && z <= r.z1 + margin)
            return true;
    return false;
}

} // namespace

World make_farm_world() {
    World w(384, 80, 384);

    // Ground.
    w.fill_box(0, 0, 0, 383, 0, 383, Grass);

    // Dirt path from the south gate up to the barn yard.
    w.fill_box(186, 0, 20, 197, 0, 250, Dirt);

    // Pond with a sand rim.
    const float pcx = 60.0f, pcz = 345.0f;
    for (int z = 300; z < 384; ++z)
        for (int x = 20; x < 110; ++x) {
            const float dx = x + 0.5f - pcx, dz = z + 0.5f - pcz;
            const float d2 = dx * dx + dz * dz;
            if (d2 <= 28.0f * 28.0f) w.set(x, 0, z, Water);
            else if (d2 <= 31.0f * 31.0f) w.set(x, 0, z, Sand);
        }

    // Ploughed field with rows of wheat.
    for (int z = 200; z < 340; ++z)
        for (int x = 220; x < 360; ++x) {
            w.set(x, 0, z, Dirt);
            const int row = (z - 200) % 6;
            if ((row == 3 || row == 4) && x % 2 == 0)
                w.fill_box(x, 1, z, x, 6, z, Wheat);
        }

    // Barn: solid red walls with a wooden door, white trim and a gable roof.
    w.fill_box(60, 1, 60, 139, 28, 139, BarnRed);
    w.fill_box(90, 1, 60, 110, 20, 60, Wood);       // door
    w.fill_box(90, 21, 60, 110, 21, 60, Plank);     // trim above the door
    w.fill_box(60, 14, 90, 60, 20, 100, Glass);     // side window
    w.fill_box(60, 29, 60, 139, 29, 60, Plank);     // trim line under the roof
    gable_roof_ridge_x(w, 60, 139, 60, 139, 29, Roof);

    // Silo next to the barn.
    cylinder(w, 150.0f, 100.0f, 9.0f, 1, 60, Metal);
    cylinder(w, 150.0f, 100.0f, 10.0f, 61, 62, Roof);

    // Cottage with windows, a door and a chimney.
    w.fill_box(240, 1, 60, 290, 20, 100, Sand);
    gable_roof_ridge_x(w, 240, 290, 60, 100, 21, Roof);
    w.fill_box(260, 1, 60, 266, 12, 60, Wood);      // door
    w.fill_box(245, 9, 60, 252, 15, 60, Glass);     // front windows
    w.fill_box(275, 9, 60, 282, 15, 60, Glass);
    w.fill_box(240, 9, 70, 240, 15, 80, Glass);     // side window
    w.fill_box(280, 21, 70, 285, 44, 75, Stone);    // chimney

    // Pasture fence: posts every 8 bricks, two rails.
    const int fx0 = 20, fx1 = 120, fz0 = 200, fz1 = 300;
    for (int x = fx0; x <= fx1; x += 8) {
        w.fill_box(x, 1, fz0, x + 1, 14, fz0 + 1, Wood);
        w.fill_box(x, 1, fz1, x + 1, 14, fz1 + 1, Wood);
    }
    for (int z = fz0; z <= fz1; z += 8) {
        w.fill_box(fx0, 1, z, fx0 + 1, 14, z + 1, Wood);
        w.fill_box(fx1, 1, z, fx1 + 1, 14, z + 1, Wood);
    }
    w.fill_box(fx0, 9, fz0, fx1, 9, fz0, Wood);
    w.fill_box(fx0, 13, fz0, fx1, 13, fz0, Wood);
    w.fill_box(fx0, 9, fz1, fx1, 9, fz1, Wood);
    w.fill_box(fx0, 13, fz1, fx1, 13, fz1, Wood);
    w.fill_box(fx0, 9, fz0, fx0, 9, fz1, Wood);
    w.fill_box(fx0, 13, fz0, fx0, 13, fz1, Wood);
    w.fill_box(fx1, 9, fz0, fx1, 9, fz1, Wood);
    w.fill_box(fx1, 13, fz0, fx1, 13, fz1, Wood);

    // Hay bales in the yard.
    w.fill_box(146, 1, 150, 157, 8, 157, Hay);
    w.fill_box(146, 1, 162, 157, 8, 169, Hay);
    w.fill_box(40, 1, 150, 51, 8, 157, Hay);

    // Deterministic random numbers for the scattered details.
    uint32_t seed = 987654u;
    auto rnd = [&seed](uint32_t mod) {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 8) % mod;
    };

    // Trees. Most stand along the edges, which forms a forest on the horizon.
    // Interior trees go wherever the reserved zones and the other trees allow.
    std::vector<std::pair<int, int>> planted;
    int edge_trees = 0, interior_trees = 0;
    for (int attempt = 0; attempt < 20000 && edge_trees + interior_trees < 110; ++attempt) {
        const int x = 15 + int(rnd(354));
        const int z = 15 + int(rnd(354));
        const bool edge = x < 70 || x > 313 || z < 70 || z > 313;
        if (edge && edge_trees >= 70) continue;
        if (!edge && interior_trees >= 40) continue;
        if (reserved(x, z, 8)) continue;
        bool too_close = false;
        for (const auto& p : planted)
            if ((p.first - x) * (p.first - x) + (p.second - z) * (p.second - z) < 16 * 16) {
                too_close = true;
                break;
            }
        if (too_close) continue;

        planted.emplace_back(x, z);
        if (edge) ++edge_trees;
        else ++interior_trees;

        const uint32_t kind = rnd(10);
        if (kind < 4) oak(w, x, z, 18 + int(rnd(8)), 9.0f + float(rnd(4)));
        else if (kind < 8) pine(w, x, z, 20 + int(rnd(10)));
        else birch(w, x, z, 22 + int(rnd(6)));
    }

    // Round bushes and grey boulders, between the trees.
    for (int i = 0; i < 90; ++i) {
        const int x = 15 + int(rnd(354));
        const int z = 15 + int(rnd(354));
        if (reserved(x, z, 2)) continue;
        if (rnd(3) == 0) sphere(w, x + 0.5f, 2.0f, z + 0.5f, 2.5f + float(rnd(2)), Stone);
        else sphere(w, x + 0.5f, 3.5f, z + 0.5f, 3.0f + float(rnd(2)), Leaves);
    }

    // Tall grass tufts, a lot of them, scattered over the open grass.
    for (int i = 0; i < 16000; ++i) {
        const int x = int(rnd(384));
        const int z = int(rnd(384));
        if (w.get(x, 0, z) != Grass || w.get(x, 1, z) != Empty) continue;
        w.set(x, 1, z, TallGrass);
        if (rnd(2) == 0) w.set(x, 2, z, TallGrass);
    }
    // Reeds along the pond.
    for (int i = 0; i < 300; ++i) {
        const int x = 20 + int(rnd(90));
        const int z = 300 + int(rnd(84));
        if (w.get(x, 0, z) == Sand && w.get(x, 1, z) == Empty) {
            w.fill_box(x, 1, z, x, 4 + int(rnd(4)), z, TallGrass);
        }
    }

    // Wildflowers scattered over the grass.
    for (int i = 0; i < 900; ++i) {
        const int x = int(rnd(384));
        const int z = int(rnd(384));
        if (w.get(x, 0, z) != Grass || w.get(x, 1, z) != Empty) continue;
        const uint8_t colours[3] = {FlowerPink, FlowerYellow, FlowerWhite};
        w.set(x, 1, z, colours[i % 3]);
    }

    return w;
}
