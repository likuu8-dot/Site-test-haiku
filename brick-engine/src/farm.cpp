#include "farm.h"

#include <cmath>
#include <cstdint>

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

    // Trees: a wooden trunk with a round crown.
    const int trees[][2] = {{30, 30}, {340, 60}, {370, 300}, {300, 370}, {200, 370}, {20, 370}};
    for (const auto& t : trees) {
        w.fill_box(t[0] - 1, 1, t[1] - 1, t[0] + 1, 28, t[1] + 1, Wood);
        sphere(w, t[0] + 0.5f, 38.0f, t[1] + 0.5f, 14.0f, Leaves);
    }

    // Round bushes.
    const int bushes[][2] = {{110, 330}, {300, 190}, {30, 120}, {260, 230}};
    for (const auto& b : bushes) sphere(w, b[0] + 0.5f, 4.0f, b[1] + 0.5f, 5.0f, Leaves);

    // Hay bales in the yard.
    w.fill_box(146, 1, 150, 157, 8, 157, Hay);
    w.fill_box(146, 1, 162, 157, 8, 169, Hay);
    w.fill_box(40, 1, 150, 51, 8, 157, Hay);

    // Wildflowers scattered over the grass (deterministic LCG).
    uint32_t seed = 987654u;
    for (int i = 0; i < 900; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const int x = int((seed >> 8) % 384u);
        seed = seed * 1664525u + 1013904223u;
        const int z = int((seed >> 8) % 384u);
        if (w.get(x, 0, z) != Grass || w.get(x, 1, z) != Empty) continue;
        const uint8_t colours[3] = {FlowerPink, FlowerYellow, FlowerWhite};
        w.set(x, 1, z, colours[i % 3]);
    }

    return w;
}
